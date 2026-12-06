#include "unity/shell/DashView.h"
#include "unity/shell/Utf8Input.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <gio/gio.h>
#include <glib.h>
#include <unordered_set>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{
namespace shell
{

namespace
{

std::string ToLower(std::string const& s)
{
  return Utf8CaseFold(s);
}

std::string CleanExecCommand(std::string const& exec_line)
{
  std::string out;
  out.reserve(exec_line.size());
  for (std::size_t i = 0; i < exec_line.size(); ++i)
  {
    if (exec_line[i] == '%' && i + 1 < exec_line.size())
    {
      ++i; // skip %u, %U, %f, %F, %i, %c, %k
      continue;
    }
    out.push_back(exec_line[i]);
  }
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  return out;
}

} // namespace

DashView::DashView(BGHash& bghash, uw_compositor_t* comp)
  : bghash_(bghash)
  , buf_(comp, UW_LAYER_UNITY_SHELL)
  , fade_anim_(kFadeDurationMs)
  , preview_anim_(kPreviewAnimMs)
{
  fade_anim_.SetEasingCurve(
    nux::animation::EasingCurve(nux::animation::EasingCurve::Type::InQuad));
  fade_anim_.updated.connect([this](float const& v) {
    opacity_ = v;
    if (visible_)
      Render();
    else
      buf_.SetOpacity(opacity_);
  });
  fade_anim_.finished.connect([this]() {
    if (!visible_ && opacity_ <= 0.01f)
      buf_.SetEnabled(false);
  });

  preview_anim_.SetEasingCurve(
    nux::animation::EasingCurve(nux::animation::EasingCurve::Type::OutQuad));
  preview_anim_.updated.connect([this](float const& v) {
    preview_progress_ = v;
    if (visible_)
      Render();
  });

  bghash_.color_changed.connect([this](nux::Color const&) {
    if (visible_)
      Render();
  });

  if (app_catalog_.empty())
    IndexCatalog();
  RebuildResults();
}

void DashView::Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height)
{
  screen_geo_ = screen_geo;
  launcher_w_ = launcher_width;
  panel_h_ = panel_height;

  int avail_w = std::max(400, screen_geo_.width - launcher_w_);
  int avail_h = std::max(300, screen_geo_.height - panel_h_);
  int w = std::min(1150, avail_w);
  int h = std::min(680, avail_h);

  dash_geo_ = nux::Geometry(launcher_w_, panel_h_, w, h);
  if (visible_)
    Render();
}

void DashView::Show(Scope initial_scope)
{
  scope_ = initial_scope;
  visible_ = true;
  preview_open_ = false;
  preview_progress_ = 0.0f;
  selected_idx_ = 0;
  if (app_catalog_.empty())
    IndexCatalog();
  RebuildResults();

  buf_.SetEnabled(true);
  buf_.RaiseToTop();
  Render();

  fade_anim_.Stop();
  fade_anim_.SetStartValue(opacity_).SetFinishValue(1.0f).Start();
  visibility_changed.emit(true);
}

void DashView::Hide()
{
  if (!visible_)
    return;
  visible_ = false;
  preview_open_ = false;
  query_.clear();

  fade_anim_.Stop();
  fade_anim_.SetStartValue(opacity_).SetFinishValue(0.0f).Start();
  if (opacity_ <= 0.01f)
    buf_.SetEnabled(false);
  visibility_changed.emit(false);
}

void DashView::Toggle(Scope initial_scope)
{
  if (visible_)
    Hide();
  else
    Show(initial_scope);
}

void DashView::SetSearchQuery(std::string const& q)
{
  query_ = q;
  selected_idx_ = 0;
  preview_open_ = false;
  RebuildResults();
  if (visible_)
    Render();
}

void DashView::SetScope(Scope s)
{
  scope_ = s;
  selected_idx_ = 0;
  preview_open_ = false;
  RebuildResults();
  if (visible_)
    Render();
}

void DashView::RefreshLocale()
{
  app_catalog_.clear();
  file_catalog_.clear();
  IndexCatalog();
  RebuildResults();
  if (visible_)
    Render();
}

void DashView::IndexCatalog()
{
  app_catalog_.clear();
  file_catalog_.clear();

  std::vector<std::string> app_dirs;
  if (char const* extra = std::getenv("BAMF_EXTRA_APPLICATIONS_DIR"); extra && *extra)
    app_dirs.emplace_back(extra);
  if (char const* home = std::getenv("HOME"))
  {
    app_dirs.push_back(std::string(home) + "/.local/share/applications");

    std::error_code ec;
    for (auto const& entry : std::filesystem::directory_iterator(home, ec))
    {
      if (ec)
        break;
      std::string name = entry.path().filename().string();
      if (name.empty() || name[0] == '.')
        continue;
      DashResultItem file_item;
      file_item.kind = DashResultItem::FILE;
      file_item.title = name;
      file_item.subtitle = entry.is_directory(ec) ? i18n::Tr("Folder") : i18n::Tr("Home File");
      file_item.icon = entry.is_directory(ec) ? "folder" : "text-x-generic";
      file_item.uri_or_exec = entry.path().string();
      file_catalog_.push_back(std::move(file_item));
      if (file_catalog_.size() >= 18)
        break;
    }
  }
  app_dirs.emplace_back("/usr/local/share/applications");
  app_dirs.emplace_back("/usr/share/applications");

  std::unordered_set<std::string> seen_files;
  std::unordered_set<std::string> seen_entries;

  for (auto const& dir : app_dirs)
  {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec))
      continue;
    for (auto const& entry : std::filesystem::directory_iterator(dir, ec))
    {
      if (ec)
        break;
      if (entry.path().extension() != ".desktop")
        continue;
      if (!seen_files.insert(entry.path().filename().string()).second)
        continue;

      GKeyFile* kf = g_key_file_new();
      if (g_key_file_load_from_file(kf, entry.path().c_str(), G_KEY_FILE_NONE, nullptr))
      {
        gboolean no_display = g_key_file_get_boolean(kf, "Desktop Entry", "NoDisplay", nullptr);
        gboolean hidden = g_key_file_get_boolean(kf, "Desktop Entry", "Hidden", nullptr);
        if (!no_display && !hidden)
        {
          char const* lang_key = i18n::IsTurkish() ? "tr" : nullptr;
          gchar* name = g_key_file_get_locale_string(kf, "Desktop Entry", "Name", lang_key, nullptr);
          if (!name)
            name = g_key_file_get_string(kf, "Desktop Entry", "Name", nullptr);
          gchar* comment = g_key_file_get_locale_string(kf, "Desktop Entry", "Comment", lang_key, nullptr);
          if (!comment)
            comment = g_key_file_get_string(kf, "Desktop Entry", "Comment", nullptr);
          gchar* icon = g_key_file_get_string(kf, "Desktop Entry", "Icon", nullptr);
          gchar* exec = g_key_file_get_string(kf, "Desktop Entry", "Exec", nullptr);
          gchar* cats = g_key_file_get_string(kf, "Desktop Entry", "Categories", nullptr);
          gchar* kw = g_key_file_get_locale_string(kf, "Desktop Entry", "Keywords", lang_key, nullptr);
          if (!kw)
            kw = g_key_file_get_string(kf, "Desktop Entry", "Keywords", nullptr);
          if (name && exec)
          {
            std::string clean_exec = CleanExecCommand(exec);
            std::string dedup_key = ToLower(name) + "|" + ToLower(clean_exec);
            if (seen_entries.insert(dedup_key).second)
            {
              DashResultItem item;
              item.kind = DashResultItem::APPLICATION;
              item.title = name;
              item.subtitle = comment ? comment : i18n::Tr("Application");
              if (kw && *kw)
                item.subtitle += std::string(" (") + kw + ")";
              if (cats && *cats)
                item.subtitle += std::string(" [") + cats + "]";
              item.icon = icon ? icon : "application-x-executable";
              item.uri_or_exec = std::move(clean_exec);
              item.desktop_file = entry.path().string();
              app_catalog_.push_back(std::move(item));
            }
          }
          g_free(name);
          g_free(comment);
          g_free(icon);
          g_free(exec);
          g_free(cats);
          g_free(kw);
        }
      }
      g_key_file_free(kf);
      if (app_catalog_.size() >= 140)
        break;
    }
  }

  std::sort(app_catalog_.begin(), app_catalog_.end(),
            [](DashResultItem const& a, DashResultItem const& b) {
              return ToLower(a.title) < ToLower(b.title);
            });
}

void DashView::RebuildResults()
{
  results_.clear();
  std::string q = ToLower(query_);

  auto matches = [&q](DashResultItem const& item) {
    if (q.empty())
      return true;
    return ToLower(item.title).find(q) != std::string::npos ||
           ToLower(item.subtitle).find(q) != std::string::npos ||
           ToLower(item.uri_or_exec).find(q) != std::string::npos;
  };

  if (scope_ == Scope::HOME || scope_ == Scope::APPLICATIONS)
  {
    for (auto const& app : app_catalog_)
    {
      if (matches(app))
        results_.push_back(app);
      if (results_.size() >= static_cast<std::size_t>(kColumns * 3))
        break;
    }
  }

  if (scope_ == Scope::HOME || scope_ == Scope::FILES)
  {
    std::size_t limit = (scope_ == Scope::FILES) ? static_cast<std::size_t>(kColumns * 3)
                                                 : static_cast<std::size_t>(kColumns * 3);
    for (auto const& file : file_catalog_)
    {
      if (results_.size() >= limit)
        break;
      if (matches(file))
        results_.push_back(file);
    }
  }

  if (scope_ == Scope::MUSIC || scope_ == Scope::VIDEOS)
  {
    char const* cat_tok = (scope_ == Scope::MUSIC) ? "audio" : "video";
    for (auto const& app : app_catalog_)
    {
      if (ToLower(app.subtitle).find(cat_tok) != std::string::npos && matches(app))
        results_.push_back(app);
      if (results_.size() >= static_cast<std::size_t>(kColumns * 3))
        break;
    }
    if (results_.empty())
    {
      for (auto const& file : file_catalog_)
      {
        if (matches(file))
          results_.push_back(file);
        if (results_.size() >= static_cast<std::size_t>(kColumns * 2))
          break;
      }
    }
  }

  if (!q.empty() && results_.empty())
  {
    DashResultItem cmd;
    cmd.kind = DashResultItem::COMMAND;
    cmd.title = std::string(i18n::Tr("Run command: ")) + query_;
    cmd.subtitle = i18n::Tr("Execute in shell");
    cmd.icon = "utilities-terminal";
    cmd.uri_or_exec = query_;
    results_.push_back(std::move(cmd));
  }

  if (selected_idx_ >= static_cast<int>(results_.size()))
    selected_idx_ = std::max(0, static_cast<int>(results_.size()) - 1);
}

void DashView::LaunchItem(DashResultItem const& item)
{
  std::string cmd = item.uri_or_exec;
  if (item.kind == DashResultItem::FILE)
  {
    gchar* quoted = g_shell_quote(item.uri_or_exec.c_str());
    cmd = std::string("xdg-open ") + quoted;
    g_free(quoted);
  }
  if (!cmd.empty())
    g_spawn_command_line_async(cmd.c_str(), nullptr);

  item_launched.emit(item.title);
  Hide();
}

bool DashView::HandlePointerMotion(double lx, double ly)
{
  if (!visible_)
    return false;
  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  if (!dash_geo_.IsInside(pt))
    return false;

  for (std::size_t i = 0; i < results_.size(); ++i)
  {
    if (results_[i].hit_rect.IsInside(pt))
    {
      if (selected_idx_ != static_cast<int>(i))
      {
        selected_idx_ = static_cast<int>(i);
        Render();
      }
      return true;
    }
  }
  return true;
}

bool DashView::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (!visible_)
    return false;

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  if (!dash_geo_.IsInside(pt))
  {
    if (pressed)
      Hide();
    return true;
  }

  if (!pressed)
    return true;

  for (std::size_t i = 0; i < scope_tabs_rects_.size() && i < static_cast<std::size_t>(kScopeCount); ++i)
  {
    if (scope_tabs_rects_[i].IsInside(pt))
    {
      SetScope(static_cast<Scope>(i));
      return true;
    }
  }

  if (preview_open_)
  {
    // Click anywhere inside preview card launches or closes
    if (button == 3)
    {
      preview_open_ = false;
      preview_anim_.Stop();
      preview_anim_.SetStartValue(preview_progress_).SetFinishValue(0.0f).Start();
      Render();
      return true;
    }
    nux::Geometry launch_btn(dash_geo_.x + dash_geo_.width - 210,
                             dash_geo_.y + dash_geo_.height - 110, 140, 38);
    if (launch_btn.IsInside(pt))
    {
      LaunchItem(preview_item_);
      return true;
    }
    preview_open_ = false;
    Render();
    return true;
  }

  for (std::size_t i = 0; i < results_.size(); ++i)
  {
    if (results_[i].hit_rect.IsInside(pt))
    {
      selected_idx_ = static_cast<int>(i);
      if (button == 3) // Right click -> open Unity Dash Preview card (250ms)
      {
        preview_item_ = results_[i];
        preview_open_ = true;
        preview_anim_.Stop();
        preview_anim_.SetStartValue(0.0f).SetFinishValue(1.0f).Start();
        Render();
      }
      else
      {
        LaunchItem(results_[i]);
      }
      return true;
    }
  }

  return true;
}

bool DashView::HandleKey(std::uint32_t keysym, std::uint32_t /*modifiers*/, bool pressed)
{
  if (!visible_ || !pressed)
    return visible_;

  if (keysym == XKB_KEY_Escape)
  {
    if (preview_open_)
    {
      preview_open_ = false;
      Render();
    }
    else
    {
      Hide();
    }
    return true;
  }

  if (keysym == XKB_KEY_Return || keysym == XKB_KEY_KP_Enter)
  {
    if (preview_open_)
      LaunchItem(preview_item_);
    else if (!results_.empty() && selected_idx_ < static_cast<int>(results_.size()))
      LaunchItem(results_[selected_idx_]);
    return true;
  }

  if (keysym == XKB_KEY_BackSpace)
  {
    if (!query_.empty())
    {
      PopBackUtf8(query_);
      SetSearchQuery(query_);
    }
    return true;
  }

  if (keysym == XKB_KEY_Left && selected_idx_ > 0)
  {
    --selected_idx_;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Right && selected_idx_ + 1 < static_cast<int>(results_.size()))
  {
    ++selected_idx_;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Up && selected_idx_ - kColumns >= 0)
  {
    selected_idx_ -= kColumns;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Down && selected_idx_ + kColumns < static_cast<int>(results_.size()))
  {
    selected_idx_ += kColumns;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Tab)
  {
    int next = (static_cast<int>(scope_) + 1) % kScopeCount;
    SetScope(static_cast<Scope>(next));
    return true;
  }

  if (std::string utf8 = KeysymToUtf8(keysym); !utf8.empty())
  {
    query_ += utf8;
    SetSearchQuery(query_);
    return true;
  }

  return true;
}

void DashView::Render()
{
  int w = dash_geo_.width;
  int h = dash_geo_.height;
  if (w <= 0 || h <= 0)
    return;

  cairo_t* cr = buf_.BeginDraw(w, h);
  if (!cr)
    return;

  constexpr int kBorderPad = 9;
  int cw = std::max(100, w - kBorderPad);
  int ch = std::max(100, h - kBorderPad);

  draw::DrawDashHudGlassChrome(cr, buf_.Surface(), w, h,
                               screen_geo_.width, screen_geo_.height,
                               dash_geo_.x, dash_geo_.y,
                               bghash_.CurrentColor(), kBlurRadius);

  // Search box (top bar matching dash-widgets.json + search_magnify.svg)
  int search_x = 24;
  int search_y = 20;
  int search_w = cw - 48;
  int search_h = 44;
  draw::RoundedRect(cr, search_x, search_y, search_w, search_h, 4.0);
  draw::SetColor(cr, nux::Color(0.0f, 0.0f, 0.0f, 0.34f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.28f));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  draw::DrawAssetImage(cr, "search_magnify.svg", search_x + 12, search_y + 11, 22, 22, 0.85f);

  std::string search_label = query_.empty() ? i18n::Tr("Search your computer") : (query_ + "|");
  nux::Color text_col = query_.empty() ? nux::Color(1.0f, 1.0f, 1.0f, 0.60f)
                                       : nux::color::White;
  draw::DrawText(cr, search_label, search_x + 42, search_y + 11, search_w - 56, 24,
                 "Ubuntu 15", text_col);

  if (preview_open_)
  {
    int card_x = 40;
    int card_y = 84;
    int card_w = cw - 80;
    int card_h = ch - 140;
    draw::RoundedRect(cr, card_x, card_y, card_w, card_h, kInnerCornerRadius);
    draw::SetColor(cr, nux::Color(0.06f, 0.04f, 0.08f, 0.72f));
    cairo_fill_preserve(cr);
    draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.15f));
    cairo_stroke(cr);

    draw::DrawThemedIcon(cr, preview_item_.icon, card_x + 48, card_y + 48, 128, bghash_.CurrentColor());
    draw::DrawText(cr, preview_item_.title, card_x + 210, card_y + 48, card_w - 240, 42,
                   "Ubuntu Light 24", nux::color::White);
    draw::DrawText(cr, preview_item_.subtitle, card_x + 210, card_y + 98, card_w - 240, 32,
                   "Ubuntu 13", nux::Color(1.0f, 1.0f, 1.0f, 0.8f));
    draw::DrawText(cr, preview_item_.uri_or_exec, card_x + 210, card_y + 140, card_w - 240, 28,
                   "Ubuntu Mono 11", nux::Color(1.0f, 1.0f, 1.0f, 0.6f));

    int bx = cw - 210;
    int by = ch - 110;
    draw::RoundedRect(cr, bx, by, 140, 38, 4.0);
    draw::SetColor(cr, nux::Color(0xE9 / 255.0f, 0x54 / 255.0f, 0x20 / 255.0f, 0.92f));
    cairo_fill(cr);
    draw::DrawText(cr, i18n::Tr("Launch"), bx + 10, by + 9, 120, 22, "Ubuntu Bold 12",
                   nux::color::White, PANGO_ALIGN_CENTER);
  }
  else
  {
    int grid_x = 24;
    int grid_y = 84;
    int grid_w = cw - 24 - 35; // DASH_RESULT_RIGHT_PAD = 35_em
    int cell_w = grid_w / kColumns;
    int cell_h = 128;

    int max_items = std::min(static_cast<int>(results_.size()), kColumns * 3);
    for (int i = 0; i < max_items; ++i)
    {
      int col = i % kColumns;
      int row = i / kColumns;
      int cx = grid_x + col * cell_w;
      int cy = grid_y + row * cell_h;

      results_[i].hit_rect = nux::Geometry(dash_geo_.x + cx, dash_geo_.y + cy, cell_w - 8, cell_h - 8);

      if (i == selected_idx_)
      {
        draw::RoundedRect(cr, cx, cy, cell_w - 8, cell_h - 8, 4.0);
        draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.16f));
        cairo_fill_preserve(cr);
        draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.45f));
        cairo_stroke(cr);
      }

      int icon_sz = 64;
      int ix = cx + (cell_w - 8 - icon_sz) / 2;
      draw::DrawThemedIcon(cr, results_[i].icon, ix, cy + 12, icon_sz, bghash_.CurrentColor());
      draw::DrawText(cr, results_[i].title, cx + 4, cy + 84, cell_w - 16, 36,
                     "Ubuntu 11", nux::color::White, PANGO_ALIGN_CENTER);
    }
  }

  // Bottom Scope / Lens bar (Home, Applications, Files with lens-nav SVGs)
  int bar_y = ch - 44;
  draw::SetColor(cr, nux::Color(0.0f, 0.0f, 0.0f, 0.25f));
  cairo_rectangle(cr, 0, bar_y, cw, 44);
  cairo_fill(cr);

  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.15f));
  cairo_rectangle(cr, 0, bar_y, cw, 1);
  cairo_fill(cr);

  scope_tabs_rects_.clear();
  static char const* const kScopeNames[kScopeCount] = {"Home", "Applications", "Files", "Music", "Video"};
  static char const* const kScopeIcons[kScopeCount] = {
    "lens-nav-home.svg", "lens-nav-app.svg", "lens-nav-file.svg",
    "lens-nav-music.svg", "lens-nav-video.svg"
  };
  int tab_w = 136;
  int start_tx = std::max(12, (cw - tab_w * kScopeCount) / 2);
  for (int i = 0; i < kScopeCount; ++i)
  {
    int tx = start_tx + i * tab_w;
    nux::Geometry tr(dash_geo_.x + tx, dash_geo_.y + bar_y + 4, tab_w - 8, 36);
    scope_tabs_rects_.push_back(tr);

    bool active = (static_cast<int>(scope_) == i);
    if (active)
    {
      draw::RoundedRect(cr, tx, bar_y + 6, tab_w - 8, 32, 4.0);
      draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.18f));
      cairo_fill(cr);
    }
    draw::DrawAssetImage(cr, kScopeIcons[i], tx + 10, bar_y + 12, 20, 20, active ? 1.0f : 0.65f);
    draw::DrawText(cr, i18n::Tr(kScopeNames[i]), tx + 34, bar_y + 13, tab_w - 44, 22,
                   active ? "Ubuntu Bold 11" : "Ubuntu 11",
                   active ? nux::color::White : nux::Color(1.0f, 1.0f, 1.0f, 0.65f),
                   PANGO_ALIGN_LEFT);
  }

  buf_.EndDrawAndUpload(dash_geo_.x, dash_geo_.y, opacity_);
}

} // namespace shell
} // namespace unity
