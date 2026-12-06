#include "unity/shell/PanelView.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <ctime>
#include <linux/input-event-codes.h>

namespace unity
{
namespace shell
{

PanelView::PanelView(WaylandWindowManager& wm, BamfClient& bamf, uw_compositor_t* comp)
  : wm_(wm)
  , bamf_(bamf)
  , buf_(comp, UW_LAYER_UNITY_SHELL)
  , popup_buf_(comp, UW_LAYER_UNITY_SHELL)
  , menu_fade_anim_(100) // unityshell.xml.in menus_fadein = 100
{
  menu_fade_anim_.updated.connect([this](float const& a) {
    menu_alpha_ = a;
    Render();
  });

  wm_.SetPanelHeight(kPanelHeight);
  wm_.window_focus_changed.connect([this](Window) { ClosePopup(); Render(); });
  wm_.window_maximized.connect([this](Window) { Render(); });
  wm_.window_restored.connect([this](Window) { Render(); });
  bamf_.changed.connect([this]() { Render(); });

  clock_timer_id_ = g_timeout_add_seconds(
    15,
    +[](gpointer ud) -> gboolean {
      auto* self = static_cast<PanelView*>(ud);
      if (self->locked_)
        return G_SOURCE_CONTINUE;
      std::time_t now_t = std::time(nullptr);
      std::tm tm_cur{};
      localtime_r(&now_t, &tm_cur);
      std::string cur = i18n::FormatTopBarDateTime(tm_cur);
      if (cur != self->last_clock_label_)
        self->Render();
      return G_SOURCE_CONTINUE;
    },
    this);
}

PanelView::~PanelView()
{
  if (clock_timer_id_ != 0)
  {
    g_source_remove(clock_timer_id_);
    clock_timer_id_ = 0;
  }
}

void PanelView::AttachServices(settings::AppMenuRegistrar* appmenu,
                               settings::IndicatorClient* indicators)
{
  appmenu_ = appmenu;
  indicators_ = indicators;
  if (appmenu_)
    appmenu_->menu_updated.connect([this](std::uint32_t) { Render(); });
  if (indicators_)
    indicators_->changed.connect([this]() { Render(); });
}

void PanelView::Relayout(nux::Geometry const& screen_geo)
{
  screen_geo_ = screen_geo;
  ClosePopup();
  Render();
}

void PanelView::SetLocked(bool locked)
{
  locked_ = locked;
  if (locked_)
    ClosePopup();
  buf_.SetEnabled(!locked_);
}

void PanelView::SetDashOrHudTitle(std::string const& overlay_title)
{
  overlay_title_ = overlay_title;
  if (!overlay_title_.empty())
    ClosePopup();
  Render();
}

void PanelView::SetAltHeld(bool alt_held)
{
  if (alt_held_ == alt_held)
    return;
  alt_held_ = alt_held;
  menu_fade_anim_.Stop();
  menu_fade_anim_.SetStartValue(menu_alpha_)
                 .SetFinishValue((alt_held_ || pointer_inside_ || always_show_menus_) ? 1.0f : 0.0f)
                 .SetDuration((alt_held_ || pointer_inside_) ? 100 : 120)
                 .Start();
}

void PanelView::SetOpacity(float opacity)
{
  panel_opacity_ = std::clamp(opacity, 0.0f, 1.0f);
  Render();
}

void PanelView::SetAlwaysShowMenus(bool always_show)
{
  always_show_menus_ = always_show;
  menu_alpha_ = (always_show_menus_ || alt_held_ || pointer_inside_) ? 1.0f : 0.0f;
  Render();
}

void PanelView::Refresh()
{
  Render();
}

void PanelView::ClosePopup()
{
  dragging_volume_slider_ = false;
  if (popup_kind_ == PopupKind::NONE)
    return;
  popup_kind_ = PopupKind::NONE;
  popup_appmenu_id_ = 0;
  popup_indicator_id_.clear();
  popup_rows_.clear();
  wifi_row_rects_.clear();
  popup_hovered_ = -1;
  popup_buf_.SetEnabled(false);
}

bool PanelView::OpenIndicatorById(std::string const& id)
{
  if (indicator_boxes_.empty())
    Render();
  for (auto const& ent : indicator_boxes_)
  {
    if (ent.id == id)
    {
      OpenIndicatorPopup(ent);
      return true;
    }
  }
  return false;
}

void PanelView::OpenAppMenuPopup(MenuHitBox const& top_item, std::uint32_t wid)
{
  if (!appmenu_)
    return;
  auto const* root = appmenu_->GetMenuTree(wid);
  if (!root)
    return;

  settings::DbusMenuItemNode const* target = nullptr;
  for (auto const& c : root->children)
  {
    if (c.id == top_item.item_id)
    {
      target = &c;
      break;
    }
  }
  if (!target || target->children.empty())
    return;

  appmenu_->NotifyAboutToShow(wid, target->id);

  popup_kind_ = PopupKind::APPMENU;
  popup_wid_ = wid;
  popup_appmenu_id_ = top_item.item_id;
  popup_hovered_ = -1;
  popup_rows_.clear();

  int pw = 220;
  int row_y = 6;
  int px = std::clamp(top_item.rect.x, 0, std::max(0, screen_geo_.width - pw - 4));
  int py = kPanelHeight;

  for (auto const& ch : target->children)
  {
    if (!ch.visible)
      continue;
    PopupRowHitBox r;
    r.dbusmenu_id = ch.id;
    r.label = ch.label;
    r.separator = (ch.type == "separator" || ch.label.empty());
    r.enabled = ch.enabled;
    int rh = r.separator ? 9 : 26;
    r.rect = nux::Geometry(px + 4, py + row_y, pw - 8, rh);
    popup_rows_.push_back(std::move(r));
    row_y += rh;
  }

  popup_geo_ = nux::Geometry(px, py, pw, row_y + 6);
  RenderPopup();
}

void PanelView::OpenIndicatorPopup(settings::IndicatorEntry const& entry)
{
  popup_kind_ = PopupKind::INDICATOR;
  popup_indicator_id_ = entry.id;
  popup_hovered_ = -1;
  popup_rows_.clear();
  wifi_row_rects_.clear();
  dragging_volume_slider_ = false;

  int pw = 250;
  int py = kPanelHeight;
  int ph = 140;

  if (entry.id == "sound")
  {
    pw = 284;
    ph = 140;
    int px = std::clamp(entry.hit_rect.x + entry.hit_rect.width - pw, 0,
                        std::max(0, screen_geo_.width - pw - 4));
    popup_geo_ = nux::Geometry(px, py, pw, ph);
    sound_mute_rect_   = nux::Geometry(px + 12, py + 12, 26, 26);
    sound_slider_rect_ = nux::Geometry(px + 44, py + 12, pw - 96, 26);
    sound_prev_rect_   = nux::Geometry(px + pw - 96, py + 58, 24, 24);
    sound_play_rect_   = nux::Geometry(px + pw - 66, py + 58, 24, 24);
    sound_next_rect_   = nux::Geometry(px + pw - 36, py + 58, 24, 24);
    popup_rows_.push_back({"settings", 0, i18n::Tr("Sound Settings..."), false, true,
                           nux::Geometry(px + 4, py + 104, pw - 8, 28)});
    RenderPopup();
    return;
  }

  if (entry.id == "network")
  {
    pw = 284;
    settings::NetworkState net = indicators_ ? indicators_->Network() : settings::ProbeNetworkState();
    int wifi_count = std::min(6, static_cast<int>(net.networks.size()));
    int body_rows = wifi_count > 0 ? wifi_count : 1;
    ph = 56 + body_rows * 28 + 68;
    int px = std::clamp(entry.hit_rect.x + entry.hit_rect.width - pw, 0,
                        std::max(0, screen_geo_.width - pw - 4));
    popup_geo_ = nux::Geometry(px, py, pw, ph);
    net_wifi_toggle_rect_ = nux::Geometry(px + pw - 56, py + 14, 42, 20);
    int ry = py + 54;
    for (int i = 0; i < wifi_count; ++i)
    {
      wifi_row_rects_.push_back({net.networks[i].ssid, nux::Geometry(px + 4, ry, pw - 8, 26)});
      ry += 28;
    }
    if (wifi_count == 0)
      ry += 28;
    ry += 10;
    popup_rows_.push_back({"settings", 0, i18n::Tr("Connection Information"), false, true,
                           nux::Geometry(px + 4, ry, pw - 8, 26)});
    popup_rows_.push_back({"vpn", 0, i18n::Tr("Edit Connections..."), false, true,
                           nux::Geometry(px + 4, ry + 26, pw - 8, 26)});
    RenderPopup();
    return;
  }

  if (entry.id == "datetime")
  {
    std::time_t now = std::time(nullptr);
    std::tm tm_now{};
    localtime_r(&now, &tm_now);
    cal_year_ = tm_now.tm_year + 1900;
    cal_month_ = tm_now.tm_mon;

    pw = 274;
    ph = 294;
    int px = std::clamp(entry.hit_rect.x + entry.hit_rect.width - pw, 0,
                        std::max(0, screen_geo_.width - pw - 4));
    popup_geo_ = nux::Geometry(px, py, pw, ph);
    cal_prev_rect_ = nux::Geometry(px + 14, py + 36, 26, 22);
    cal_next_rect_ = nux::Geometry(px + pw - 40, py + 36, 26, 22);
    popup_rows_.push_back({"settings", 0, i18n::Tr("Time & Date Settings..."), false, true,
                           nux::Geometry(px + 4, py + ph - 34, pw - 8, 28)});
    RenderPopup();
    return;
  }

  if (entry.menu_items.empty())
  {
    ClosePopup();
    return;
  }

  int row_y = 6;
  int px = std::clamp(entry.hit_rect.x + entry.hit_rect.width - pw, 0,
                      std::max(0, screen_geo_.width - pw - 4));
  for (auto const& mi : entry.menu_items)
  {
    PopupRowHitBox r;
    r.action_id = mi.id;
    r.label = mi.label;
    r.separator = mi.separator;
    r.enabled = mi.enabled;
    int rh = r.separator ? 9 : 26;
    r.rect = nux::Geometry(px + 4, py + row_y, pw - 8, rh);
    popup_rows_.push_back(std::move(r));
    row_y += rh;
  }

  popup_geo_ = nux::Geometry(px, py, pw, row_y + 6);
  RenderPopup();
}

void PanelView::UpdateVolumeFromPointer(int lx)
{
  if (!indicators_ || sound_slider_rect_.width <= 0)
    return;
  double rel = static_cast<double>(lx - sound_slider_rect_.x) /
               static_cast<double>(sound_slider_rect_.width);
  int pct = std::clamp(static_cast<int>(rel * 100.0 + 0.5), 0, 100);
  indicators_->SetVolumePercent(pct);
  RenderPopup();
  Render();
}

void PanelView::RenderSoundPopup(cairo_t* cr)
{
  int px = popup_geo_.x;
  int py = popup_geo_.y;
  int w = popup_geo_.width;

  settings::AudioState audio = indicators_ ? indicators_->Audio() : settings::ProbeAudioState();
  nux::Color white(0.95f, 0.95f, 0.95f, 1.0f);

  // Mute toggle button + icon
  draw::DrawSymbolicIcon(cr, audio.DynamicIcon(),
                         sound_mute_rect_.x - px + 4,
                         sound_mute_rect_.y - py + 4, 18, white);

  // Orange horizontal volume slider bar
  int sx = sound_slider_rect_.x - px;
  int sy = sound_slider_rect_.y - py + 11;
  int sw = sound_slider_rect_.width;
  draw::RoundedRect(cr, sx, sy, sw, 4.0, 2.0);
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.20);
  cairo_fill(cr);

  int fill_w = std::clamp((sw * std::clamp(audio.volume_percent, 0, 100)) / 100, 0, sw);
  if (fill_w > 0 && !audio.muted)
  {
    draw::RoundedRect(cr, sx, sy, fill_w, 4.0, 2.0);
    cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 1.0);
    cairo_fill(cr);
  }
  double knob_x = sx + (audio.muted ? 0 : fill_w);
  cairo_arc(cr, knob_x, sy + 2.0, 6.5, 0.0, 6.2831853);
  cairo_set_source_rgba(cr, 0.97, 0.97, 0.97, 1.0);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 0.95);
  cairo_set_line_width(cr, 1.5);
  cairo_stroke(cr);

  std::string pct_lbl = audio.muted ? i18n::Tr("Muted") : (std::to_string(std::clamp(audio.volume_percent, 0, 100)) + "%");
  draw::DrawText(cr, pct_lbl, w - 58, 16, 48, 18, "Ubuntu 9", white, PANGO_ALIGN_RIGHT, false);

  // Separator + Media Player controls
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
  cairo_rectangle(cr, 10, 48, w - 20, 1);
  cairo_fill(cr);

  std::string media_lbl = audio.player_title.empty() ? i18n::Tr("Media Player") : audio.player_title;
  draw::DrawText(cr, media_lbl, 14, 60, w - 118, 20, "Ubuntu Bold 10", white, PANGO_ALIGN_LEFT, true);

  draw::DrawSymbolicIcon(cr, "media-skip-backward-symbolic",
                         sound_prev_rect_.x - px + 4, sound_prev_rect_.y - py + 4, 16, white);
  draw::DrawSymbolicIcon(cr, audio.playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic",
                         sound_play_rect_.x - px + 4, sound_play_rect_.y - py + 4, 16, white);
  draw::DrawSymbolicIcon(cr, "media-skip-forward-symbolic",
                         sound_next_rect_.x - px + 4, sound_next_rect_.y - py + 4, 16, white);

  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
  cairo_rectangle(cr, 10, 96, w - 20, 1);
  cairo_fill(cr);
}

void PanelView::RenderNetworkPopup(cairo_t* cr)
{
  int px = popup_geo_.x;
  int py = popup_geo_.y;
  int w = popup_geo_.width;

  settings::NetworkState net = indicators_ ? indicators_->Network() : settings::ProbeNetworkState();
  nux::Color white(0.95f, 0.95f, 0.95f, 1.0f);

  draw::DrawText(cr, i18n::Tr("Wi-Fi"), 14, 14, 160, 22, "Ubuntu Bold 10", white, PANGO_ALIGN_LEFT, false);

  // Pill switch
  int tx = net_wifi_toggle_rect_.x - px;
  int ty = net_wifi_toggle_rect_.y - py;
  int tw = net_wifi_toggle_rect_.width;
  int th = net_wifi_toggle_rect_.height;
  draw::RoundedRect(cr, tx, ty, tw, th, th / 2.0);
  if (net.wifi_enabled)
    cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 0.95);
  else
    cairo_set_source_rgba(cr, 0.35, 0.35, 0.35, 0.9);
  cairo_fill(cr);
  double kx = net.wifi_enabled ? (tx + tw - th / 2.0) : (tx + th / 2.0);
  cairo_arc(cr, kx, ty + th / 2.0, th / 2.0 - 2.5, 0.0, 6.2831853);
  cairo_set_source_rgba(cr, 0.98, 0.98, 0.98, 1.0);
  cairo_fill(cr);

  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
  cairo_rectangle(cr, 10, 44, w - 20, 1);
  cairo_fill(cr);

  if (wifi_row_rects_.empty())
  {
    std::string fallback = net.active_iface.empty()
      ? (net.wifi_enabled ? i18n::Tr("No Wi-Fi networks found") : i18n::Tr("Wi-Fi Disabled"))
      : (std::string(i18n::Tr("Connected: ")) + net.active_iface);
    draw::DrawText(cr, fallback, 14, 56, w - 28, 22,
                   "Ubuntu 10", nux::Color(0.80f, 0.80f, 0.80f, 0.85f),
                   PANGO_ALIGN_LEFT, true);
  }
  else
  {
    int count = std::min(static_cast<int>(wifi_row_rects_.size()), static_cast<int>(net.networks.size()));
    for (int i = 0; i < count; ++i)
    {
      auto const& wn = net.networks[i];
      int rx = wifi_row_rects_[i].rect.x - px;
      int ry = wifi_row_rects_[i].rect.y - py;
      int rw = wifi_row_rects_[i].rect.width;

      std::string prefix = wn.in_use ? "* " : "  ";
      std::string suffix = std::to_string(wn.signal) + "%" + (wn.secured ? " [Lock]" : "");
      draw::DrawText(cr, prefix + wn.ssid, rx + 8, ry + 4, rw - 90, 20, "Ubuntu 10", white, PANGO_ALIGN_LEFT, true);
      draw::DrawText(cr, suffix, rx + rw - 82, ry + 5, 74, 18,
                     "Ubuntu 9", nux::Color(0.80f, 0.80f, 0.80f, 0.85f), PANGO_ALIGN_RIGHT, false);
    }
  }

  int sep_y = popup_geo_.height - 62;
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
  cairo_rectangle(cr, 10, sep_y, w - 20, 1);
  cairo_fill(cr);
}

void PanelView::RenderCalendarPopup(cairo_t* cr)
{
  int px = popup_geo_.x;
  int py = popup_geo_.y;
  int w = popup_geo_.width;

  std::time_t now = std::time(nullptr);
  std::tm tm_now{};
  localtime_r(&now, &tm_now);

  std::string full_date = i18n::FormatCalendarFullDate(tm_now);
  draw::DrawText(cr, full_date, 14, 10, w - 28, 22,
                 "Ubuntu Bold 10", nux::Color(0.95f, 0.95f, 0.95f, 1.0f),
                 PANGO_ALIGN_LEFT, true);

  std::tm first_day{};
  first_day.tm_year = cal_year_ - 1900;
  first_day.tm_mon = cal_month_;
  first_day.tm_mday = 1;
  std::mktime(&first_day);

  std::string month_title = i18n::FormatCalendarMonthYear(first_day);

  draw::DrawText(cr, "<", cal_prev_rect_.x - px, cal_prev_rect_.y - py + 1,
                 cal_prev_rect_.width, cal_prev_rect_.height, "Ubuntu Bold 11",
                 nux::Color(0.95f, 0.95f, 0.95f, 0.9f), PANGO_ALIGN_CENTER, false);
  draw::DrawText(cr, month_title, 44, 38, w - 88, 22, "Ubuntu Bold 10",
                 nux::color::White, PANGO_ALIGN_CENTER, false);
  draw::DrawText(cr, ">", cal_next_rect_.x - px, cal_next_rect_.y - py + 1,
                 cal_next_rect_.width, cal_next_rect_.height, "Ubuntu Bold 11",
                 nux::Color(0.95f, 0.95f, 0.95f, 0.9f), PANGO_ALIGN_CENTER, false);

  static char const* const kDaysEn[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
  static char const* const kDaysTr[] = {"Pt", "Sa", "Ça", "Pe", "Cu", "Ct", "Pz"};
  char const* const* kDays = i18n::IsTurkish() ? kDaysTr : kDaysEn;
  int const col_w = 34;
  int const start_x = 18;
  for (int c = 0; c < 7; ++c)
  {
    draw::DrawText(cr, kDays[c], start_x + c * col_w, 66, col_w, 18,
                   "Ubuntu Bold 9", nux::Color(0.75f, 0.74f, 0.72f, 0.9f),
                   PANGO_ALIGN_CENTER, false);
  }

  // Days in displayed month & Monday-based first column (0=Mon .. 6=Sun)
  std::tm next_m = first_day;
  next_m.tm_mon += 1;
  next_m.tm_mday = 0;
  std::mktime(&next_m);
  int days_in_month = next_m.tm_mday;
  int lead = (first_day.tm_wday + 6) % 7;

  bool is_cur_month = (cal_year_ == tm_now.tm_year + 1900 && cal_month_ == tm_now.tm_mon);

  for (int d = 1; d <= days_in_month; ++d)
  {
    int cell = lead + (d - 1);
    int row = cell / 7;
    int col = cell % 7;
    int cx = start_x + col * col_w;
    int cy = 88 + row * 24;

    bool is_today = is_cur_month && (d == tm_now.tm_mday);
    if (is_today)
    {
      cairo_arc(cr, cx + col_w / 2.0, cy + 10.0, 10.5, 0.0, 6.2831853);
      cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 1.0);
      cairo_fill(cr);
    }

    draw::DrawText(cr, std::to_string(d), cx, cy + 2, col_w, 20,
                   is_today ? "Ubuntu Bold 9" : "Ubuntu 9",
                   is_today ? nux::color::White : nux::Color(0.92f, 0.92f, 0.92f, 0.95f),
                   PANGO_ALIGN_CENTER, false);
  }

  int sep_y = popup_geo_.height - 62;
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
  cairo_rectangle(cr, 10, sep_y, w - 20, 1);
  cairo_fill(cr);

  char tz_str[64]{};
  std::strftime(tz_str, sizeof(tz_str), "%H:%M %Z", &tm_now);
  draw::DrawText(cr, std::string(i18n::Tr("Local Time: ")) + tz_str, 14, sep_y + 6, w - 28, 18,
                 "Ubuntu 9", nux::Color(0.80f, 0.80f, 0.80f, 0.85f),
                 PANGO_ALIGN_LEFT, true);
}

void PanelView::RenderPopup()
{
  if (popup_kind_ == PopupKind::NONE || popup_geo_.width <= 0 || popup_geo_.height <= 0)
    return;

  cairo_t* cr = popup_buf_.BeginDraw(popup_geo_.width, popup_geo_.height);
  if (!cr)
    return;

  draw::RoundedRect(cr, 0.5, 0.5, popup_geo_.width - 1.0, popup_geo_.height - 1.0, 5.0);
  draw::SetColor(cr, nux::Color(0.11f, 0.10f, 0.12f, 0.95f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.18f));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  if (popup_kind_ == PopupKind::INDICATOR)
  {
    if (popup_indicator_id_ == "sound")
      RenderSoundPopup(cr);
    else if (popup_indicator_id_ == "network")
      RenderNetworkPopup(cr);
    else if (popup_indicator_id_ == "datetime")
      RenderCalendarPopup(cr);
  }

  for (std::size_t i = 0; i < popup_rows_.size(); ++i)
  {
    auto const& row = popup_rows_[i];
    int rx = row.rect.x - popup_geo_.x;
    int ry = row.rect.y - popup_geo_.y;

    if (row.separator)
    {
      draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.14f));
      cairo_rectangle(cr, rx + 6, ry + 4, row.rect.width - 12, 1);
      cairo_fill(cr);
      continue;
    }

    if (row.enabled && static_cast<int>(i) == popup_hovered_)
    {
      draw::RoundedRect(cr, rx, ry, row.rect.width, row.rect.height, 3.0);
      draw::SetColor(cr, nux::Color(0.867f, 0.282f, 0.078f, 0.90f));
      cairo_fill(cr);
    }

    nux::Color tc = row.enabled ? nux::color::White : nux::Color(1.0f, 1.0f, 1.0f, 0.45f);
    draw::DrawText(cr, row.label, rx + 10, ry + 4, row.rect.width - 20, row.rect.height - 4,
                   "Ubuntu 10", tc, PANGO_ALIGN_LEFT);
  }

  popup_buf_.EndDrawAndUpload(popup_geo_.x, popup_geo_.y, 1.0f);
  popup_buf_.RaiseToTop();
}

bool PanelView::HandlePointerMotion(double lx, double ly)
{
  if (locked_)
    return false;

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  if (dragging_volume_slider_ && popup_kind_ == PopupKind::INDICATOR && popup_indicator_id_ == "sound")
  {
    UpdateVolumeFromPointer(pt.x);
    return true;
  }

  if (popup_kind_ != PopupKind::NONE && popup_geo_.IsInside(pt))
  {
    int hov = -1;
    for (std::size_t i = 0; i < popup_rows_.size(); ++i)
    {
      if (!popup_rows_[i].separator && popup_rows_[i].enabled && popup_rows_[i].rect.IsInside(pt))
      {
        hov = static_cast<int>(i);
        break;
      }
    }
    if (hov != popup_hovered_)
    {
      popup_hovered_ = hov;
      RenderPopup();
    }
    return true;
  }

  bool inside = (ly >= 0.0 && ly < kPanelHeight && lx >= 0.0 && lx < screen_geo_.width);
  if (inside && popup_kind_ != PopupKind::NONE)
  {
    if (popup_kind_ == PopupKind::APPMENU)
    {
      for (auto const& mb : appmenu_boxes_)
      {
        if (mb.rect.IsInside(pt) && mb.item_id != popup_appmenu_id_)
        {
          OpenAppMenuPopup(mb, popup_wid_);
          return true;
        }
      }
    }
    else if (popup_kind_ == PopupKind::INDICATOR && !dragging_volume_slider_)
    {
      for (auto const& ind : indicator_boxes_)
      {
        if (ind.hit_rect.IsInside(pt) && ind.id != popup_indicator_id_)
        {
          OpenIndicatorPopup(ind);
          return true;
        }
      }
    }
  }

  if (inside != pointer_inside_)
  {
    pointer_inside_ = inside;
    menu_fade_anim_.Stop();
    menu_fade_anim_.SetStartValue(menu_alpha_)
                   .SetFinishValue((pointer_inside_ || alt_held_ || always_show_menus_) ? 1.0f : 0.0f)
                   .SetDuration(pointer_inside_ ? 100 : 120)
                   .Start();
  }

  int hov = -1;
  if (inside)
  {
    if (close_btn_geo_.IsInside(pt)) hov = 0;
    else if (min_btn_geo_.IsInside(pt)) hov = 1;
    else if (max_btn_geo_.IsInside(pt)) hov = 2;
    else if (!indicator_boxes_.empty() && indicator_boxes_.back().hit_rect.IsInside(pt)) hov = 3;
  }
  if (hov != hovered_btn_)
  {
    hovered_btn_ = hov;
    Render();
  }
  return inside;
}

bool PanelView::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (locked_)
    return false;

  if (!pressed)
  {
    if (dragging_volume_slider_)
    {
      dragging_volume_slider_ = false;
      return true;
    }
    return false;
  }

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));

  PopupKind prev_kind = PopupKind::NONE;
  std::string prev_ind_id;
  std::int32_t prev_appmenu_id = 0;
  if (popup_kind_ != PopupKind::NONE)
  {
    if (popup_geo_.IsInside(pt))
    {
      if (button == BTN_LEFT)
      {
        if (popup_kind_ == PopupKind::INDICATOR && popup_indicator_id_ == "sound" && indicators_)
        {
          if (sound_mute_rect_.IsInside(pt))
          {
            indicators_->ToggleMute();
            RenderPopup();
            Render();
            return true;
          }
          if (sound_slider_rect_.IsInside(pt))
          {
            dragging_volume_slider_ = true;
            UpdateVolumeFromPointer(pt.x);
            return true;
          }
          if (sound_prev_rect_.IsInside(pt))
          {
            indicators_->MediaControl("prev");
            RenderPopup();
            return true;
          }
          if (sound_play_rect_.IsInside(pt))
          {
            indicators_->MediaControl("play-pause");
            RenderPopup();
            return true;
          }
          if (sound_next_rect_.IsInside(pt))
          {
            indicators_->MediaControl("next");
            RenderPopup();
            return true;
          }
        }
        else if (popup_kind_ == PopupKind::INDICATOR && popup_indicator_id_ == "network" && indicators_)
        {
          if (net_wifi_toggle_rect_.IsInside(pt))
          {
            indicators_->SetWifi(!indicators_->Network().wifi_enabled);
            RenderPopup();
            Render();
            return true;
          }
          for (auto const& wr : wifi_row_rects_)
          {
            if (wr.rect.IsInside(pt))
            {
              indicators_->ConnectToWifi(wr.ssid);
              RenderPopup();
              Render();
              return true;
            }
          }
        }
        else if (popup_kind_ == PopupKind::INDICATOR && popup_indicator_id_ == "datetime")
        {
          if (cal_prev_rect_.IsInside(pt))
          {
            if (--cal_month_ < 0) { cal_month_ = 11; --cal_year_; }
            RenderPopup();
            return true;
          }
          if (cal_next_rect_.IsInside(pt))
          {
            if (++cal_month_ > 11) { cal_month_ = 0; ++cal_year_; }
            RenderPopup();
            return true;
          }
        }

        for (auto const& row : popup_rows_)
        {
          if (!row.separator && row.enabled && row.rect.IsInside(pt))
          {
            if (popup_kind_ == PopupKind::APPMENU && appmenu_)
            {
              appmenu_->ActivateItem(popup_wid_, row.dbusmenu_id);
              menu_action_triggered.emit(row.label);
            }
            else if (popup_kind_ == PopupKind::INDICATOR && indicators_)
            {
              indicators_->TriggerAction(popup_indicator_id_, row.action_id);
              menu_action_triggered.emit(popup_indicator_id_ + ":" + row.action_id);
            }
            ClosePopup();
            return true;
          }
        }
      }
      return true;
    }
    prev_kind = popup_kind_;
    prev_ind_id = popup_indicator_id_;
    prev_appmenu_id = popup_appmenu_id_;
    ClosePopup();
  }

  if (button != BTN_LEFT || ly < 0.0 || ly >= kPanelHeight)
    return false;

  Window active = wm_.GetActiveWindow();

  if (active != 0 && wm_.IsWindowMaximized(active))
  {
    if (close_btn_geo_.IsInside(pt)) { wm_.Close(active); return true; }
    if (min_btn_geo_.IsInside(pt)) { wm_.Minimize(active); return true; }
    if (max_btn_geo_.IsInside(pt)) { wm_.Restore(active); return true; }
  }

  for (auto const& mb : appmenu_boxes_)
  {
    if (mb.rect.IsInside(pt))
    {
      if (prev_kind == PopupKind::APPMENU && prev_appmenu_id == mb.item_id)
        return true;
      OpenAppMenuPopup(mb, static_cast<std::uint32_t>(active));
      return true;
    }
  }

  for (auto const& ind : indicator_boxes_)
  {
    if (ind.hit_rect.IsInside(pt))
    {
      if (prev_kind == PopupKind::INDICATOR && prev_ind_id == ind.id)
        return true;
      OpenIndicatorPopup(ind);
      return true;
    }
  }

  return true;
}

bool PanelView::HandlePointerAxis(double lx, double ly, std::uint32_t orientation,
                                  double delta, std::int32_t delta_discrete)
{
  if (locked_)
    return false;

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  bool on_panel = (ly >= 0.0 && ly < kPanelHeight && lx >= 0.0 && lx < screen_geo_.width);
  bool on_popup = (popup_kind_ != PopupKind::NONE && popup_geo_.IsInside(pt));
  if (!on_panel && !on_popup)
    return false;

  // Vertical scroll (orientation == 0) over sound indicator or sound popup adjusts volume
  if (orientation == 0 && indicators_)
  {
    bool over_sound = (popup_kind_ == PopupKind::INDICATOR && popup_indicator_id_ == "sound" && on_popup);
    if (!over_sound && on_panel)
    {
      for (auto const& ind : indicator_boxes_)
      {
        if (ind.id == "sound" && ind.hit_rect.IsInside(pt))
        {
          over_sound = true;
          break;
        }
      }
    }
    if (over_sound)
    {
      int step = 0;
      if (delta_discrete != 0)
        step = -delta_discrete * 5;
      else if (delta != 0.0)
        step = (delta < 0.0) ? 5 : -5;
      if (step != 0)
      {
        int cur = indicators_->Audio().volume_percent;
        indicators_->SetVolumePercent(std::clamp(cur + step, 0, 100));
        if (popup_kind_ == PopupKind::INDICATOR && popup_indicator_id_ == "sound")
          RenderPopup();
        Render();
      }
      return true;
    }
  }

  return true;
}

void PanelView::Render()
{
  if (locked_)
    return;

  int w = std::max(320, screen_geo_.width);
  cairo_t* cr = buf_.BeginDraw(w, kPanelHeight);

  // Exact PanelView.cpp background tone with GSettings panel-opacity
  cairo_pattern_t* grad = cairo_pattern_create_linear(0, 0, 0, kPanelHeight);
  cairo_pattern_add_color_stop_rgba(grad, 0.0, 0.27, 0.26, 0.25, panel_opacity_);
  cairo_pattern_add_color_stop_rgba(grad, 1.0, 0.19, 0.18, 0.17, panel_opacity_);
  cairo_set_source(cr, grad);
  cairo_rectangle(cr, 0, 0, w, kPanelHeight);
  cairo_fill(cr);
  cairo_pattern_destroy(grad);

  Window active = wm_.GetActiveWindow();
  bool show_win_btns = (active != 0 && wm_.IsWindowMaximized(active));
  int left_x = 4; // PanelMenuView MAIN_LEFT_PADDING = 4_em

  close_btn_geo_ = {};
  min_btn_geo_ = {};
  max_btn_geo_ = {};
  appmenu_boxes_.clear();

  if (show_win_btns)
  {
    int by = (kPanelHeight - kButtonSize) / 2;
    close_btn_geo_ = nux::Geometry(left_x, by, kButtonSize, kButtonSize);
    min_btn_geo_   = nux::Geometry(left_x + kButtonSize + 2, by, kButtonSize, kButtonSize);
    max_btn_geo_   = nux::Geometry(left_x + (kButtonSize + 2) * 2, by, kButtonSize, kButtonSize);

    draw::DrawAssetImage(cr,
      hovered_btn_ == 0 ? "window_controls/close_focused_prelight.svg"
                        : "window_controls/close_focused_normal.svg",
      close_btn_geo_.x, close_btn_geo_.y, kButtonSize, kButtonSize);
    draw::DrawAssetImage(cr,
      hovered_btn_ == 1 ? "window_controls/minimize_focused_prelight.svg"
                        : "window_controls/minimize_focused_normal.svg",
      min_btn_geo_.x, min_btn_geo_.y, kButtonSize, kButtonSize);
    draw::DrawAssetImage(cr,
      hovered_btn_ == 2 ? "window_controls/unmaximize_focused_prelight.svg"
                        : "window_controls/unmaximize_focused_normal.svg",
      max_btn_geo_.x, max_btn_geo_.y, kButtonSize, kButtonSize);

    left_x += (kButtonSize + 2) * 3 + 8;
  }

  // Active application title / Global Menu (dbusmenu or fallback)
  std::string title = i18n::Tr("Ubuntu Desktop");
  if (!overlay_title_.empty())
    title = overlay_title_;
  else if (auto const* app = bamf_.GetActiveApp(); app && !app->name.empty())
    title = app->name;
  else if (active != 0)
  {
    std::string wt = wm_.GetWindowName(active);
    if (!wt.empty()) title = wt;
  }

  std::uint32_t wid = static_cast<std::uint32_t>(active);
  bool has_live_appmenu = (appmenu_ && wid != 0 && appmenu_->HasMenuForWindow(wid));
  bool show_menus = (overlay_title_.empty() && active != 0 &&
                     (menu_alpha_ > 0.05f || always_show_menus_ || popup_kind_ == PopupKind::APPMENU || has_live_appmenu));

  if (show_menus && (menu_alpha_ > 0.05f || always_show_menus_ || popup_kind_ == PopupKind::APPMENU))
  {
    float effective_alpha = (always_show_menus_ || popup_kind_ == PopupKind::APPMENU) ? 1.0f : menu_alpha_;
    int mx = left_x;
    if (has_live_appmenu)
    {
      auto const* root = appmenu_->GetMenuTree(wid);
      for (auto const& item : root->children)
      {
        if (!item.visible || item.label.empty())
          continue;
        int mw = std::max(36, static_cast<int>(g_utf8_strlen(item.label.c_str(), -1)) * 9 + 14);
        appmenu_boxes_.push_back({item.id, item.label, nux::Geometry(mx, 0, mw, kPanelHeight)});
        draw::DrawText(cr, item.label, mx + 6, 3, mw - 6, kPanelHeight - 4,
                       "Ubuntu 10", nux::Color(1.0f, 1.0f, 1.0f, 0.94f * effective_alpha));
        mx += mw;
        if (mx > w - 320)
          break;
      }
    }
    else
    {
      static char const* const kFallbackMenu[] = {"File", "Edit", "View", "Help"};
      for (char const* item : kFallbackMenu)
      {
        char const* loc = i18n::Tr(item);
        int mw = std::max(46, static_cast<int>(g_utf8_strlen(loc, -1)) * 8 + 14);
        draw::DrawText(cr, loc, mx + 6, 3, mw, kPanelHeight - 4,
                       "Ubuntu 10", nux::Color(1.0f, 1.0f, 1.0f, 0.92f * effective_alpha));
        mx += mw;
      }
    }
  }
  else
  {
    draw::DrawText(cr, title, left_x, 3, 380, kPanelHeight - 4,
                   "Ubuntu Bold 10", nux::color::White);
  }

  // Right side: Live System Indicators from IndicatorClient (ordered right-to-left)
  indicator_boxes_.clear();
  std::vector<settings::IndicatorEntry> entries =
    indicators_ ? indicators_->Entries() : settings::ProbeSystemIndicators({});

  nux::Color ind_white(0.93f, 0.93f, 0.93f, 1.0f);
  int iy = (kPanelHeight - 16) / 2;
  int right_cursor = w - 8;

  for (auto it = entries.rbegin(); it != entries.rend(); ++it)
  {
    settings::IndicatorEntry ent = *it;
    if (ent.id == "datetime")
    {
      std::time_t now_t = std::time(nullptr);
      std::tm tm_cur{};
      localtime_r(&now_t, &tm_cur);
      ent.label = i18n::FormatTopBarDateTime(tm_cur);
      last_clock_label_ = ent.label;
    }
    if (!ent.label.empty())
    {
      PangoLayout* mlayout = pango_cairo_create_layout(cr);
      pango_layout_set_text(mlayout, ent.label.c_str(), static_cast<int>(ent.label.size()));
      PangoFontDescription* mdesc = pango_font_description_from_string("Ubuntu Bold 10");
      pango_layout_set_font_description(mlayout, mdesc);
      pango_font_description_free(mdesc);
      int pw = 0, ph = 0;
      pango_layout_get_pixel_size(mlayout, &pw, &ph);
      g_object_unref(mlayout);

      int lw = std::max(48, pw + 10);
      ent.hit_rect = nux::Geometry(right_cursor - lw, 0, lw, kPanelHeight);
      draw::DrawText(cr, ent.label, ent.hit_rect.x, 3, lw, kPanelHeight - 4,
                     "Ubuntu Bold 10", ind_white, PANGO_ALIGN_RIGHT, false);
      right_cursor -= (lw + 10);
    }
    else
    {
      int bw = (ent.id == "session") ? 22 : 20;
      ent.hit_rect = nux::Geometry(right_cursor - bw, 2, bw, kPanelHeight - 4);
      if (ent.id == "session" && hovered_btn_ == 3)
      {
        draw::RoundedRect(cr, ent.hit_rect.x, ent.hit_rect.y,
                          ent.hit_rect.width, ent.hit_rect.height, 3.0);
        draw::SetColor(cr, nux::Color(0.867f, 0.282f, 0.078f, 0.85f));
        cairo_fill(cr);
      }
      draw::DrawSymbolicIcon(cr, ent.icon_name, ent.hit_rect.x + (bw - 16) / 2, iy, 16, ind_white);
      right_cursor -= (bw + 4);
    }
    indicator_boxes_.push_back(std::move(ent));
  }
  std::reverse(indicator_boxes_.begin(), indicator_boxes_.end());

  buf_.EndDrawAndUpload(0, 0, 1.0f);
}

} // namespace shell
} // namespace unity
