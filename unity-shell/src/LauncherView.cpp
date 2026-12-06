#include "unity/shell/LauncherView.h"
#include "unity/settings/GSettingsSync.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <filesystem>
#include <gio/gdesktopappinfo.h>
#include <linux/input-event-codes.h>

namespace unity
{
namespace shell
{

LauncherView::LauncherView(WaylandWindowManager& wm, BamfClient& bamf,
                           BGHash& bghash, uw_compositor_t* comp)
  : wm_(wm)
  , bamf_(bamf)
  , bghash_(bghash)
  , comp_(comp)
  , launcher_buf_(comp, UW_LAYER_UNITY_SHELL)
  , quicklist_buf_(comp, UW_LAYER_UNITY_SHELL)
  , shortcuts_buf_(comp, UW_LAYER_UNITY_SHELL)
  , hide_anim_(125) // Launcher.cpp ANIM_DURATION_SHORT = 125
{
  hide_anim_.SetEasingCurve(
    nux::animation::EasingCurve(nux::animation::EasingCurve::Type::OutQuad));
  hide_anim_.updated.connect([this](float const& val) {
    x_offset_ = val;
    wm_.SetLauncherWidth(VisibleWidth());
    RenderLauncher();
  });

  bamf_.changed.connect([this]() { RenderLauncher(); });
  bghash_.color_changed.connect([this](nux::Color const&) { RenderLauncher(); });
}

void LauncherView::Relayout(nux::Geometry const& screen_geo)
{
  screen_geo_ = screen_geo;
  wm_.SetLauncherWidth(VisibleWidth());
  RenderLauncher();
  if (shortcuts_visible_)
    RenderShortcutHintsOverlay();
}

int LauncherView::VisibleWidth() const
{
  if (locked_)
    return 0;
  return std::max(0, width_ + static_cast<int>(x_offset_));
}

void LauncherView::SetLocked(bool locked)
{
  locked_ = locked;
  launcher_buf_.SetEnabled(!locked_);
  if (locked_)
  {
    CloseQuicklist();
    SetShortcutHintsVisible(false);
  }
  wm_.SetLauncherWidth(VisibleWidth());
}

void LauncherView::SetDashOpen(bool open)
{
  dash_open_ = open;
  if (open && autohide_ && !revealed_)
    TriggerReveal();
  RenderLauncher();
}

void LauncherView::SetShortcutHintsVisible(bool visible)
{
  if (shortcuts_visible_ == visible)
    return;
  shortcuts_visible_ = visible;
  RenderLauncher();
  if (shortcuts_visible_)
    RenderShortcutHintsOverlay();
  else
    shortcuts_buf_.SetEnabled(false);
}

void LauncherView::ToggleAutoHide()
{
  autohide_ = !autohide_;
  revealed_ = !autohide_;
  hide_anim_.Stop();
  hide_anim_.SetStartValue(x_offset_)
            .SetFinishValue(revealed_ ? 0.0f : static_cast<float>(-width_))
            .Start();
}

void LauncherView::ApplySettings(int icon_size, float opacity, bool autohide)
{
  icon_size_ = std::clamp(icon_size, 24, 64);
  tile_size_ = icon_size_ + 6;
  width_ = tile_size_ + kPadding * 2;
  opacity_ = std::clamp(opacity, 0.0f, 1.0f);

  if (autohide_ != autohide)
  {
    autohide_ = autohide;
    revealed_ = !autohide_;
    hide_anim_.Stop();
    hide_anim_.SetStartValue(x_offset_)
              .SetFinishValue(revealed_ ? 0.0f : static_cast<float>(-width_))
              .Start();
  }
  else if (autohide_ && !revealed_)
  {
    x_offset_ = static_cast<float>(-width_);
  }

  wm_.SetLauncherWidth(VisibleWidth());
  RenderLauncher();
  redraw_requested.emit();
}

void LauncherView::SetWorkspacesEnabled(bool enabled)
{
  if (workspaces_enabled_ == enabled)
    return;
  workspaces_enabled_ = enabled;
  RenderLauncher();
}

void LauncherView::SetShowDesktopIcon(bool enabled)
{
  if (show_desktop_icon_ == enabled)
    return;
  show_desktop_icon_ = enabled;
  RenderLauncher();
}

void LauncherView::TriggerReveal()
{
  if (!autohide_ || revealed_)
    return;
  revealed_ = true;
  hide_anim_.Stop();
  hide_anim_.SetStartValue(x_offset_).SetFinishValue(0.0f).Start();
}

bool LauncherView::HandlePointerMotion(double lx, double ly)
{
  if (locked_)
    return false;

  if (autohide_ && !dash_open_)
  {
    if (lx > width_ + 18 && revealed_ && !quicklist_open_)
    {
      revealed_ = false;
      hide_anim_.Stop();
      hide_anim_.SetStartValue(x_offset_)
                .SetFinishValue(static_cast<float>(-width_))
                .Start();
    }
    else if (lx <= 2.0 && ly >= 24 && !revealed_)
    {
      TriggerReveal();
    }
  }

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  if (quicklist_open_ && quicklist_geo_.IsInside(pt))
  {
    int new_hov = -1;
    for (std::size_t i = 0; i < quicklist_items_.size(); ++i)
    {
      if (quicklist_items_[i].action != QuicklistItem::SEPARATOR &&
          quicklist_items_[i].rect.IsInside(pt))
      {
        new_hov = static_cast<int>(i);
        break;
      }
    }
    if (new_hov != quicklist_hovered_)
    {
      quicklist_hovered_ = new_hov;
      RenderQuicklist();
    }
    return true;
  }

  int new_tile = -1;
  if (VisibleWidth() > 0 && lx < VisibleWidth() && ly >= 24.0)
  {
    for (std::size_t i = 0; i < tiles_.size(); ++i)
    {
      if (tiles_[i].rect.IsInside(pt))
      {
        new_tile = static_cast<int>(i);
        break;
      }
    }
  }
  if (new_tile != hovered_tile_idx_)
  {
    hovered_tile_idx_ = new_tile;
    RenderLauncher();
  }
  return new_tile >= 0;
}

bool LauncherView::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (locked_)
    return false;
  if (!pressed)
    return (VisibleWidth() > 0 && lx >= 0.0 && lx < VisibleWidth() && ly >= 24.0);

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));

  // Quicklist interaction
  if (quicklist_open_)
  {
    if (quicklist_geo_.IsInside(pt))
    {
      for (auto const& item : quicklist_items_)
      {
        if (item.action == QuicklistItem::SEPARATOR)
          continue;
        if (item.rect.IsInside(pt))
        {
          switch (item.action)
          {
            case QuicklistItem::ACTIVATE:
              if (!quicklist_app_.xids.empty())
                wm_.Activate(quicklist_app_.xids.front());
              else
                LaunchDesktopFile(quicklist_app_.desktop_file);
              break;
            case QuicklistItem::DESKTOP_ACTION:
              if (!item.exec_cmd.empty())
                g_spawn_command_line_async(item.exec_cmd.c_str(), nullptr);
              break;
            case QuicklistItem::QUIT_APP:
              for (auto xid : quicklist_app_.xids)
                wm_.Close(xid);
              break;
            case QuicklistItem::TOGGLE_PIN:
              if (!quicklist_app_.desktop_file.empty())
              {
                if (bamf_.IsFavorite(quicklist_app_.desktop_file))
                  bamf_.UnpinFavorite(quicklist_app_.desktop_file);
                else
                  bamf_.PinFavorite(quicklist_app_.desktop_file);
              }
              break;
            case QuicklistItem::SEPARATOR:
              break;
          }
          CloseQuicklist();
          return true;
        }
      }
      return true;
    }
    CloseQuicklist();
  }

  if (VisibleWidth() <= 0 || lx < 0.0 || lx >= VisibleWidth() || ly < 24.0)
    return false;

  std::vector<TileHitBox> tiles_snap = tiles_;
  for (auto const& t : tiles_snap)
  {
    if (!t.rect.IsInside(pt))
      continue;

    if (t.kind == TileHitBox::BFB)
    {
      bfb_clicked.emit();
      return true;
    }
    if (t.kind == TileHitBox::EXPO)
    {
      expo_clicked.emit();
      return true;
    }
    if (t.kind == TileHitBox::SHOW_DESKTOP)
    {
      if (button == BTN_LEFT)
        show_desktop_clicked.emit();
      return true;
    }
    if (t.kind == TileHitBox::TRASH)
    {
      if (button == BTN_LEFT)
        g_spawn_command_line_async("xdg-open trash:///", nullptr);
      return true;
    }
    if (t.kind == TileHitBox::APP)
    {
      if (button == BTN_RIGHT)
      {
        OpenQuicklistForApp(t.app, t.rect.y + t.rect.height / 2);
        return true;
      }
      if (button == BTN_LEFT)
      {
        ActivateOrLaunchApp(t.app);
        return true;
      }
    }
  }
  return true;
}

void LauncherView::ActivateOrLaunchApp(BamfAppInfo const& app)
{
  std::vector<Window> valid_wids;
  for (std::uint32_t raw_id : app.xids)
  {
    Window wid = static_cast<Window>(raw_id);
    if (wm_.LookupHandle(wid) && wm_.IsWindowMapped(wid))
      valid_wids.push_back(wid);
  }
  if (!valid_wids.empty())
  {
    Window target = valid_wids.back();
    Window cur_active = wm_.GetActiveWindow();
    if (valid_wids.size() > 1)
    {
      for (std::size_t i = 0; i < valid_wids.size(); ++i)
      {
        if (valid_wids[i] == cur_active)
        {
          target = valid_wids[(i + 1) % valid_wids.size()];
          break;
        }
      }
    }
    wm_.Activate(target);
    return;
  }
  if (!app.desktop_file.empty())
    LaunchDesktopFile(app.desktop_file);
}

bool LauncherView::ActivateShortcutNumber(int num_1_to_0)
{
  std::vector<TileHitBox> tiles_snap = tiles_;
  for (auto const& t : tiles_snap)
  {
    if (t.kind == TileHitBox::APP && t.shortcut_num == num_1_to_0)
    {
      ActivateOrLaunchApp(t.app);
      return true;
    }
  }
  return false;
}

bool LauncherView::GetAppTileCenter(std::string const& desktop_substr, int& out_x, int& out_y) const
{
  for (auto const& t : tiles_)
  {
    if (t.kind != TileHitBox::APP)
      continue;
    if (t.app.desktop_file.find(desktop_substr) != std::string::npos ||
        t.app.name.find(desktop_substr) != std::string::npos)
    {
      out_x = t.rect.x + t.rect.width / 2;
      out_y = t.rect.y + t.rect.height / 2;
      return true;
    }
  }
  return false;
}

void LauncherView::LaunchDesktopFile(std::string const& desktop_file)
{
  if (desktop_file.empty())
    return;
  std::string base = std::filesystem::path(desktop_file).filename().string();
  if (base == "unity-control-center.desktop" || base == "unity-wayland-settings.desktop")
  {
    std::string sb = settings::UnitySettingsState::ResolveSettingsBinaryPath();
    gchar* argv[] = {const_cast<gchar*>(sb.c_str()), nullptr};
    if (g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr))
      return;
  }
  if (GDesktopAppInfo* dai = g_desktop_app_info_new_from_filename(desktop_file.c_str()))
  {
    g_app_info_launch(G_APP_INFO(dai), nullptr, nullptr, nullptr);
    g_object_unref(dai);
  }
}

namespace
{

std::string StripDesktopFieldCodes(std::string cmd)
{
  static char const* const kCodes[] = {"%u", "%U", "%f", "%F", "%i", "%c", "%k", nullptr};
  for (int c = 0; kCodes[c]; ++c)
  {
    std::size_t pos = 0;
    while ((pos = cmd.find(kCodes[c], pos)) != std::string::npos)
      cmd.erase(pos, 2);
  }
  while (!cmd.empty() && cmd.back() == ' ')
    cmd.pop_back();
  return cmd;
}

} // namespace

void LauncherView::OpenQuicklistForApp(BamfAppInfo const& app, int anchor_y)
{
  quicklist_open_ = true;
  quicklist_app_ = app;
  quicklist_items_.clear();
  quicklist_hovered_ = -1;

  int qw = 224;
  int row_h = 28;
  int sep_h = 9;
  int pad = 8;

  std::vector<QuicklistItem> entries;
  {
    QuicklistItem header;
    header.label = app.name.empty() ? i18n::Tr("Application") : app.name;
    header.action = QuicklistItem::ACTIVATE;
    entries.push_back(std::move(header));
  }

  // Parse [Desktop Action <id>] sections via GKeyFile (Unity Quicklist parity)
  if (!app.desktop_file.empty())
  {
    GKeyFile* kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, app.desktop_file.c_str(), G_KEY_FILE_NONE, nullptr))
    {
      gsize len = 0;
      if (gchar** acts = g_key_file_get_string_list(kf, G_KEY_FILE_DESKTOP_GROUP,
                                                    "Actions", &len, nullptr))
      {
        for (gsize i = 0; i < len; ++i)
        {
          std::string grp = std::string("Desktop Action ") + acts[i];
          if (!g_key_file_has_group(kf, grp.c_str()))
            continue;
          gchar* nm = g_key_file_get_locale_string(
            kf, grp.c_str(), "Name", i18n::IsTurkish() ? "tr" : nullptr, nullptr);
          gchar* ex = g_key_file_get_string(kf, grp.c_str(), "Exec", nullptr);
          if (nm && ex && *nm && *ex)
          {
            QuicklistItem act;
            act.label = nm;
            act.action = QuicklistItem::DESKTOP_ACTION;
            act.exec_cmd = StripDesktopFieldCodes(ex);
            entries.push_back(std::move(act));
          }
          g_free(nm);
          g_free(ex);
        }
        g_strfreev(acts);
      }
    }
    g_key_file_free(kf);

    QuicklistItem sep;
    sep.action = QuicklistItem::SEPARATOR;
    entries.push_back(sep);

    QuicklistItem pin;
    pin.label = bamf_.IsFavorite(app.desktop_file)
      ? i18n::Tr("Unlock from Launcher")
      : i18n::Tr("Lock to Launcher");
    pin.action = QuicklistItem::TOGGLE_PIN;
    entries.push_back(std::move(pin));
  }

  if (!app.xids.empty())
  {
    QuicklistItem quit;
    quit.label = i18n::Tr("Quit");
    quit.action = QuicklistItem::QUIT_APP;
    entries.push_back(std::move(quit));
  }

  int total_h = pad * 2;
  for (auto const& e : entries)
    total_h += (e.action == QuicklistItem::SEPARATOR) ? sep_h : row_h;

  int qx = VisibleWidth() + 4;
  int qy = std::clamp(anchor_y - total_h / 2, 28, std::max(28, screen_geo_.height - total_h - 8));
  quicklist_geo_ = nux::Geometry(qx, qy, qw, total_h);

  int cy = qy + pad;
  for (auto e : entries)
  {
    int rh = (e.action == QuicklistItem::SEPARATOR) ? sep_h : row_h;
    e.rect = nux::Geometry(qx + 4, cy, qw - 8, rh);
    quicklist_items_.push_back(std::move(e));
    cy += rh;
  }
  RenderQuicklist();
}

void LauncherView::CloseQuicklist()
{
  if (!quicklist_open_)
    return;
  quicklist_open_ = false;
  quicklist_buf_.SetEnabled(false);
}

void LauncherView::RenderQuicklist()
{
  if (!quicklist_open_)
    return;

  // QuicklistView.cpp metrics: ANCHOR_WIDTH=10, CORNER_RADIUS=4
  cairo_t* cr = quicklist_buf_.BeginDraw(quicklist_geo_.width, quicklist_geo_.height);
  draw::RoundedRect(cr, 0.5, 0.5, quicklist_geo_.width - 1, quicklist_geo_.height - 1, 4.0);
  draw::SetColor(cr, nux::Color(0.11f, 0.10f, 0.12f, 0.94f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.18f));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  for (std::size_t i = 0; i < quicklist_items_.size(); ++i)
  {
    auto const& it = quicklist_items_[i];
    int rx = it.rect.x - quicklist_geo_.x;
    int ry = it.rect.y - quicklist_geo_.y;
    if (it.action == QuicklistItem::SEPARATOR)
    {
      draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.14f));
      cairo_rectangle(cr, rx + 6, ry + 4, it.rect.width - 12, 1);
      cairo_fill(cr);
      continue;
    }
    if (static_cast<int>(i) == quicklist_hovered_)
    {
      draw::RoundedRect(cr, rx, ry, it.rect.width, it.rect.height, 3.0);
      draw::SetColor(cr, nux::Color(0.867f, 0.282f, 0.078f, 0.85f));
      cairo_fill(cr);
    }
    draw::DrawText(cr, it.label, rx + 10, ry + 5, it.rect.width - 20, it.rect.height,
                   "Ubuntu 10", nux::color::White, PANGO_ALIGN_LEFT);
  }

  quicklist_buf_.EndDrawAndUpload(quicklist_geo_.x, quicklist_geo_.y, 1.0f);
  quicklist_buf_.RaiseToTop();
}

void LauncherView::RenderLauncher()
{
  if (locked_)
    return;

  int panel_h = 24;
  int h = std::max(100, screen_geo_.height - panel_h);
  int lx = static_cast<int>(x_offset_);
  cairo_t* cr = launcher_buf_.BeginDraw(width_, h);

  // BGHash tint with live GSettings launcher-opacity (default 0.6667)
  nux::Color bg = bghash_.CurrentColor();
  bg.alpha = opacity_;
  draw::SetColor(cr, bg);
  cairo_rectangle(cr, 0, 0, width_, h);
  cairo_fill(cr);

  // Dark subtle gradient & 1px right border (Launcher.cpp SIDE_LINE_WIDTH = 1_em)
  draw::SetColor(cr, nux::Color(0.0f, 0.0f, 0.0f, 0.30f));
  cairo_rectangle(cr, 0, 0, width_ - 1, h);
  cairo_fill(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.14f));
  cairo_rectangle(cr, width_ - 1, 0, 1, h);
  cairo_fill(cr);

  tiles_.clear();
  int y = kPadding;
  int inner_icon = std::max(20, icon_size_ - 10);
  int inner_off = (tile_size_ - inner_icon) / 2;

  auto draw_squircle_tile = [&](int tx, int ty, nux::Color const& fill_col,
                                bool selected_glow, std::string const& asset_or_icon,
                                bool is_bundled_asset, bool hovered) {
    // 1) Base rounded squircle tint + launcher_icon_back_54.svg
    draw::RoundedRect(cr, tx + 2, ty + 2, tile_size_ - 4, tile_size_ - 4, std::max(5.0, tile_size_ * 0.15));
    draw::SetColor(cr, fill_col);
    cairo_fill(cr);

    draw::DrawAssetImage(cr, selected_glow ? "squircle_base_selected_54.png" : "squircle_base_54.png",
                         tx, ty, tile_size_, tile_size_, selected_glow ? 0.90f : 0.78f);

    if (selected_glow || hovered)
    {
      draw::DrawAssetImage(cr, "squircle_glow_62.png",
                           tx - 4, ty - 4, tile_size_ + 8, tile_size_ + 8,
                           selected_glow ? 0.55f : 0.30f);
    }

    // 2) Crisp application/system icon centered inside the glass frame
    if (is_bundled_asset)
    {
      draw::DrawAssetImage(cr, asset_or_icon, tx + inner_off, ty + inner_off,
                           inner_icon, inner_icon, 1.0f);
    }
    else
    {
      draw::DrawThemedIcon(cr, asset_or_icon, tx + inner_off, ty + inner_off,
                           inner_icon, fill_col);
    }

    // 3) Authentic Unity 7.4.5 edge + specular glass shine layers over icon
    draw::DrawAssetImage(cr, "launcher_icon_edge_54.svg", tx, ty, tile_size_, tile_size_, 0.85f);
    draw::DrawAssetImage(cr, "launcher_icon_shine_54.svg", tx, ty, tile_size_, tile_size_, 0.72f);
  };

  // 1) BFB (Big Freaking Button) Ubuntu Dash launcher icon at top (launcher_bfb.png)
  {
    TileHitBox bfb;
    bfb.kind = TileHitBox::BFB;
    bfb.rect = nux::Geometry(lx + kPadding, panel_h + y, tile_size_, tile_size_);
    tiles_.push_back(bfb);

    nux::Color bfb_col = dash_open_
      ? nux::Color(0.867f, 0.282f, 0.078f, kBacklight)
      : nux::Color(0.867f, 0.282f, 0.078f, hovered_tile_idx_ == 0 ? 0.85f : 0.65f);
    draw_squircle_tile(kPadding, y, bfb_col, dash_open_,
                       "launcher_bfb.png", true, hovered_tile_idx_ == 0);
    y += tile_size_ + kIconGap;
  }

  // 2) BAMF Applications (running + pinned favorites)
  auto apps = bamf_.GetLauncherApps();
  int shortcut_counter = 1;
  int bottom_reserve = (tile_size_ + kIconGap) * 2 + kPadding * 2;
  for (auto const& app : apps)
  {
    if (y + tile_size_ > h - bottom_reserve)
      break;

    int idx = static_cast<int>(tiles_.size());
    TileHitBox tb;
    tb.kind = TileHitBox::APP;
    tb.rect = nux::Geometry(lx + kPadding, panel_h + y, tile_size_, tile_size_);
    tb.app = app;
    if (shortcut_counter <= 10)
      tb.shortcut_num = (shortcut_counter == 10) ? 0 : shortcut_counter;
    ++shortcut_counter;
    tiles_.push_back(tb);

    bool hov = (hovered_tile_idx_ == idx);
    nux::Color tile_bg = nux::Color(0.18f, 0.16f, 0.20f, 0.55f);
    if (app.active)
      tile_bg = nux::Color(0.867f, 0.282f, 0.078f, kBacklight * 0.78f);
    else if (hov)
      tile_bg = nux::Color(1.0f, 1.0f, 1.0f, 0.28f);
    else if (app.running)
      tile_bg = nux::Color(1.0f, 1.0f, 1.0f, 0.18f);

    draw_squircle_tile(kPadding, y, tile_bg, app.active, app.icon, false, hov);

    if (app.urgent)
    {
      draw::RoundedRect(cr, kPadding + 1, y + 1, tile_size_ - 2, tile_size_ - 2,
                        std::max(5.0, tile_size_ * 0.15));
      cairo_set_source_rgba(cr, 0.25, 0.65, 1.0, 0.90);
      cairo_set_line_width(cr, 2.0);
      cairo_stroke(cr);
    }

    // com.canonical.Unity.LauncherEntry green progress bar (matching Unity LauncherIcon.cpp)
    if (app.progress_visible)
    {
      int bx = kPadding + 6;
      int by = y + tile_size_ - 12;
      int bw = std::max(16, tile_size_ - 12);
      int bh = 7;
      draw::RoundedRect(cr, bx, by, bw, bh, 3.0);
      cairo_set_source_rgba(cr, 0.08, 0.08, 0.08, 0.88);
      cairo_fill_preserve(cr);
      cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.28);
      cairo_set_line_width(cr, 0.8);
      cairo_stroke(cr);

      double frac = std::clamp(app.progress, 0.0, 1.0);
      int fill_w = static_cast<int>((bw - 2) * frac + 0.5);
      if (fill_w > 0)
      {
        cairo_pattern_t* pg = cairo_pattern_create_linear(0, by + 1, 0, by + bh - 1);
        cairo_pattern_add_color_stop_rgba(pg, 0.0, 0.52, 0.88, 0.34, 1.0);
        cairo_pattern_add_color_stop_rgba(pg, 1.0, 0.30, 0.68, 0.16, 1.0);
        draw::RoundedRect(cr, bx + 1, by + 1, fill_w, bh - 2, 2.0);
        cairo_set_source(cr, pg);
        cairo_fill(cr);
        cairo_pattern_destroy(pg);
      }
    }

    // com.canonical.Unity.LauncherEntry numeric count pill badge (top-right)
    if (app.count_visible && app.count > 0 && !shortcuts_visible_)
    {
      std::string lbl = (app.count > 999) ? "999+" : std::to_string(app.count);
      int badge_w = std::max(18, static_cast<int>(lbl.size()) * 7 + 8);
      int badge_x = kPadding + tile_size_ - badge_w - 2;
      int badge_y = y + 3;
      draw::RoundedRect(cr, badge_x, badge_y, badge_w, 16, 7.0);
      cairo_set_source_rgba(cr, 0.94, 0.94, 0.94, 0.96);
      cairo_fill_preserve(cr);
      cairo_set_source_rgba(cr, 0.20, 0.20, 0.20, 0.65);
      cairo_set_line_width(cr, 1.0);
      cairo_stroke(cr);
      draw::DrawText(cr, lbl, badge_x, badge_y + 1, badge_w, 15,
                     "Ubuntu Bold 8", nux::Color(0.12f, 0.12f, 0.12f, 1.0f),
                     PANGO_ALIGN_CENTER, false);
    }

    // Left running pips (triangles matching Unity launcher_pip_ltr_19)
    if (app.running)
    {
      int pips = std::min<int>(3, std::max<int>(1, static_cast<int>(app.xids.size())));
      int cy = y + tile_size_ / 2;
      for (int p = 0; p < pips; ++p)
      {
        int py = cy + (p - (pips - 1) / 2) * 7;
        draw::SetColor(cr, app.active ? nux::color::White : nux::Color(1.0f, 1.0f, 1.0f, 0.85f));
        cairo_move_to(cr, 0, py - 4);
        cairo_line_to(cr, 5, py);
        cairo_line_to(cr, 0, py + 4);
        cairo_close_path(cr);
        cairo_fill(cr);
      }
    }

    // Super held -> Shortcut number badge (1..9, 0)
    if (shortcuts_visible_ && shortcut_counter <= 11)
    {
      draw::RoundedRect(cr, kPadding + tile_size_ - 19, y + 3, 16, 16, 4.0);
      draw::SetColor(cr, nux::Color(0.05f, 0.05f, 0.05f, 0.85f));
      cairo_fill(cr);
      draw::DrawText(cr, std::to_string(tb.shortcut_num),
                     kPadding + tile_size_ - 19, y + 3, 16, 16,
                     "Ubuntu Bold 9", nux::color::White, PANGO_ALIGN_CENTER, false);
    }

    y += tile_size_ + kIconGap;
  }

  // Subtle horizontal separator above bottom utilities (Workspace Switcher / Show Desktop / Trash)
  int trash_y = h - tile_size_ - kPadding;
  int next_bottom_y = trash_y - tile_size_ - kIconGap;
  int show_desktop_y = -1;
  int expo_y = -1;
  if (show_desktop_icon_)
  {
    show_desktop_y = next_bottom_y;
    next_bottom_y -= (tile_size_ + kIconGap);
  }
  if (workspaces_enabled_)
  {
    expo_y = next_bottom_y;
    next_bottom_y -= (tile_size_ + kIconGap);
  }

  int sep_y = (expo_y >= 0 ? expo_y : (show_desktop_y >= 0 ? show_desktop_y : trash_y)) - 4;
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.14f));
  cairo_rectangle(cr, kPadding + 6, sep_y, tile_size_ - 12, 1);
  cairo_fill(cr);

  // 3) Bottom Workspace Switcher (when unity://expo-icon is enabled)
  if (workspaces_enabled_ && expo_y >= 0)
  {
    int idx = static_cast<int>(tiles_.size());
    TileHitBox expo;
    expo.kind = TileHitBox::EXPO;
    expo.rect = nux::Geometry(lx + kPadding, panel_h + expo_y, tile_size_, tile_size_);
    tiles_.push_back(expo);

    nux::Point vp = wm_.GetCurrentViewport();
    std::string ws_icon = "workspace-switcher-top-left.png";
    if (vp.x > 0 && vp.y == 0) ws_icon = "workspace-switcher-right-top.png";
    else if (vp.x == 0 && vp.y > 0) ws_icon = "workspace-switcher-left-bottom.png";
    else if (vp.x > 0 && vp.y > 0) ws_icon = "workspace-switcher-right-bottom.png";

    bool hov = (hovered_tile_idx_ == idx);
    draw_squircle_tile(kPadding, expo_y,
                       nux::Color(0.24f, 0.13f, 0.38f, hov ? 0.85f : 0.65f),
                       wm_.IsExpoActive(), ws_icon, true, hov);
  }

  // Optional Show Desktop icon (when unity://desktop-icon is enabled)
  if (show_desktop_icon_ && show_desktop_y >= 0)
  {
    int idx = static_cast<int>(tiles_.size());
    TileHitBox sd;
    sd.kind = TileHitBox::SHOW_DESKTOP;
    sd.rect = nux::Geometry(lx + kPadding, panel_h + show_desktop_y, tile_size_, tile_size_);
    tiles_.push_back(sd);

    bool hov = (hovered_tile_idx_ == idx);
    draw_squircle_tile(kPadding, show_desktop_y,
                       nux::Color(0.22f, 0.20f, 0.25f, hov ? 0.82f : 0.58f),
                       wm_.InShowDesktop(), "user-desktop", false, hov);
  }

  // 4) Bottom Trash (user-trash)
  {
    int idx = static_cast<int>(tiles_.size());
    TileHitBox trash;
    trash.kind = TileHitBox::TRASH;
    trash.rect = nux::Geometry(lx + kPadding, panel_h + trash_y, tile_size_, tile_size_);
    tiles_.push_back(trash);

    bool hov = (hovered_tile_idx_ == idx);
    draw_squircle_tile(kPadding, trash_y,
                       nux::Color(0.20f, 0.18f, 0.22f, hov ? 0.72f : 0.45f),
                       false, "user-trash.svg", true, hov);
  }

  launcher_buf_.EndDrawAndUpload(lx, panel_h, 1.0f);
}

void LauncherView::RenderShortcutHintsOverlay()
{
  // Exact ShortcutView.cpp metrics: MAIN_TITLE=15, SECTION=12, ENTRY=9, 30px padding
  int w = 720;
  int h = 420;
  int sx = kWidth + std::max(20, (screen_geo_.width - kWidth - w) / 2);
  int sy = 24 + std::max(20, (screen_geo_.height - 24 - h) / 2);

  cairo_t* cr = shortcuts_buf_.BeginDraw(w, h);
  draw::RoundedRect(cr, 0, 0, w, h, 8.0);
  draw::SetColor(cr, nux::Color(0.07f, 0.04f, 0.08f, 0.88f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.20f));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  draw::DrawText(cr, i18n::Tr("Keyboard Shortcuts"), 30, 18, w - 60, 28,
                 "Ubuntu Bold 15", nux::color::White);

  static std::pair<char const*, char const*> const kHints[] = {
    {"Super (Tap)",          "Open the Dash"},
    {"Super (Hold)",         "Open Launcher & Shortcut Numbers (1-9, 0)"},
    {"Alt (Tap)",            "Open the HUD (Head-Up Display)"},
    {"Super + S",            "Workspace Switcher (Expo)"},
    {"Super + W",            "Spread Windows in Current Workspace"},
    {"Ctrl + Super + W",     "Spread Windows of Active Application"},
    {"Super + L",            "Lock the Screen"},
    {"Alt + Tab / Super+Tab","Switch Applications"},
    {"Ctrl + Super + D",     "Show Desktop"},
    {"Ctrl + Alt + KP 1-9",  "Grid Snap Window"},
  };

  int y = 62;
  for (auto const& [key, desc] : kHints)
  {
    draw::DrawText(cr, key, 30, y, 220, 24, "Ubuntu Bold 9",
                   nux::Color(0.95f, 0.45f, 0.20f, 1.0f));
    draw::DrawText(cr, i18n::Tr(desc), 260, y, 420, 24, "Ubuntu 9", nux::color::White);
    y += 30;
  }

  shortcuts_buf_.EndDrawAndUpload(sx, sy, 1.0f);
  shortcuts_buf_.RaiseToTop();
}

} // namespace shell
} // namespace unity
