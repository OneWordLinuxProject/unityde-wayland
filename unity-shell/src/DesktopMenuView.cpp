#include "unity/shell/DesktopMenuView.h"
#include "unity/settings/GSettingsSync.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <glib.h>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{
namespace shell
{

namespace fs = std::filesystem;

namespace
{

void SpawnFirstAvailable(std::vector<std::vector<char const*>> const& candidates)
{
  for (auto const& argv : candidates)
  {
    if (argv.empty() || !argv[0])
      continue;
    gchar* found = g_find_program_in_path(argv[0]);
    if (!found)
      continue;
    g_free(found);

    std::vector<gchar*> mut;
    for (char const* arg : argv)
      mut.push_back(arg ? g_strdup(arg) : nullptr);
    GError* err = nullptr;
    gboolean ok = g_spawn_async(nullptr, mut.data(), nullptr, G_SPAWN_SEARCH_PATH,
                                nullptr, nullptr, nullptr, &err);
    for (gchar* p : mut)
      g_free(p);
    if (err)
      g_error_free(err);
    if (ok)
      return;
  }
}

} // namespace

DesktopMenuView::DesktopMenuView(uw_compositor_t* comp)
  : buf_(comp, UW_LAYER_UNITY_SHELL)
{
  items_ = {
    {"new-folder", "New Folder", false, {}},
    {"open-terminal", "Open in Terminal", false, {}},
    {"change-background", "Change Desktop Background...", true, {}},
  };
}

void DesktopMenuView::Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height)
{
  screen_geo_ = screen_geo;
  launcher_w_ = launcher_width;
  panel_h_ = panel_height;
  if (visible_)
    ShowAt(menu_geo_.x, menu_geo_.y);
}

void DesktopMenuView::ShowAt(int lx, int ly)
{
  items_ = {
    {"new-folder", i18n::Tr("New Folder"), false, {}},
    {"open-terminal", i18n::Tr("Open in Terminal"), false, {}},
    {"change-background", i18n::Tr("Change Desktop Background..."), true, {}},
  };

  constexpr int kMenuW = 272;
  constexpr int kPadY = 6;
  constexpr int kRowH = 30;
  constexpr int kSepH = 7;

  int total_h = 2 * kPadY;
  for (auto const& item : items_)
    total_h += item.separator_before ? (kRowH + kSepH) : kRowH;

  int min_x = launcher_w_ + 4;
  int min_y = panel_h_ + 4;
  int max_x = std::max(min_x, screen_geo_.width - kMenuW - 4);
  int max_y = std::max(min_y, screen_geo_.height - total_h - 4);

  int mx = std::clamp(lx, min_x, max_x);
  int my = std::clamp(ly, min_y, max_y);
  menu_geo_ = nux::Geometry(mx, my, kMenuW, total_h);

  int cy = my + kPadY;
  for (auto& item : items_)
  {
    if (item.separator_before)
      cy += kSepH;
    item.hit_rect = nux::Geometry(mx + 4, cy, kMenuW - 8, kRowH);
    cy += kRowH;
  }

  visible_ = true;
  hovered_idx_ = 0;
  buf_.SetEnabled(true);
  buf_.RaiseToTop();
  Render();
}

void DesktopMenuView::Hide()
{
  if (!visible_)
    return;
  visible_ = false;
  hovered_idx_ = -1;
  buf_.SetEnabled(false);
}

std::string DesktopMenuView::CreateUniqueDesktopFolder(std::string const& base_dir)
{
  std::string target_dir = base_dir;
  if (target_dir.empty())
  {
    char const* desktop = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP);
    if (desktop && *desktop)
      target_dir = desktop;
    else if (char const* home = g_get_home_dir())
      target_dir = (fs::path(home) / "Desktop").string();
  }
  if (target_dir.empty())
    return {};

  std::error_code ec;
  fs::create_directories(target_dir, ec);

  std::string base_folder = i18n::Tr("Untitled Folder");
  fs::path candidate = fs::path(target_dir) / base_folder;
  if (!fs::exists(candidate, ec))
  {
    if (fs::create_directory(candidate, ec))
      return candidate.string();
  }
  for (int i = 2; i < 1000; ++i)
  {
    candidate = fs::path(target_dir) / (base_folder + " " + std::to_string(i));
    if (!fs::exists(candidate, ec))
    {
      if (fs::create_directory(candidate, ec))
        return candidate.string();
    }
  }
  return {};
}

void DesktopMenuView::ActivateItem(std::string const& id)
{
  if (id == "new-folder")
  {
    CreateUniqueDesktopFolder();
  }
  else if (id == "open-terminal")
  {
    SpawnFirstAvailable({
      {"ptyxis", nullptr},
      {"x-terminal-emulator", nullptr},
      {"gnome-terminal", nullptr},
      {"xterm", nullptr},
    });
  }
  else if (id == "change-background")
  {
    std::string sb = settings::UnitySettingsState::ResolveSettingsBinaryPath();
    SpawnFirstAvailable({
      {sb.c_str(), "--panel", "appearance", nullptr},
      {"gnome-control-center", "background", nullptr},
    });
  }
  action_triggered.emit(id);
  Hide();
}

void DesktopMenuView::Render()
{
  if (!visible_ || menu_geo_.width <= 0 || menu_geo_.height <= 0)
    return;

  cairo_t* cr = buf_.BeginDraw(menu_geo_.width, menu_geo_.height);
  if (!cr)
    return;

  int w = menu_geo_.width;
  int h = menu_geo_.height;

  draw::RoundedRect(cr, 0.5, 0.5, w - 1.0, h - 1.0, 6.0);
  cairo_set_source_rgba(cr, 0.16, 0.15, 0.14, 0.95);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.16);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  for (int i = 0; i < static_cast<int>(items_.size()); ++i)
  {
    auto const& item = items_[i];
    int rx = item.hit_rect.x - menu_geo_.x;
    int ry = item.hit_rect.y - menu_geo_.y;
    int rw = item.hit_rect.width;
    int rh = item.hit_rect.height;

    if (item.separator_before)
    {
      cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.12);
      cairo_rectangle(cr, 10, ry - 4, w - 20, 1);
      cairo_fill(cr);
    }

    if (i == hovered_idx_)
    {
      draw::RoundedRect(cr, rx, ry, rw, rh, 4.0);
      cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 0.90);
      cairo_fill(cr);
    }

    draw::DrawText(cr, item.label, rx + 12, ry + 5, rw - 20, rh - 8,
                   "Ubuntu 10", nux::Color(0.95f, 0.95f, 0.95f, 1.0f),
                   PANGO_ALIGN_LEFT, true);
  }

  buf_.EndDrawAndUpload(menu_geo_.x, menu_geo_.y, 1.0f);
  buf_.RaiseToTop();
}

bool DesktopMenuView::HandlePointerMotion(double lx, double ly)
{
  if (!visible_)
    return false;
  int ix = static_cast<int>(std::lround(lx));
  int iy = static_cast<int>(std::lround(ly));

  int next_hover = -1;
  for (int i = 0; i < static_cast<int>(items_.size()); ++i)
  {
    if (items_[i].hit_rect.IsInside(nux::Point(ix, iy)))
    {
      next_hover = i;
      break;
    }
  }
  if (next_hover != hovered_idx_)
  {
    hovered_idx_ = next_hover;
    Render();
  }
  return menu_geo_.IsInside(nux::Point(ix, iy));
}

bool DesktopMenuView::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (!visible_)
    return false;
  if (!pressed)
    return menu_geo_.IsInside(nux::Point(static_cast<int>(std::lround(lx)), static_cast<int>(std::lround(ly))));

  int ix = static_cast<int>(std::lround(lx));
  int iy = static_cast<int>(std::lround(ly));
  if (!menu_geo_.IsInside(nux::Point(ix, iy)))
  {
    Hide();
    return false;
  }

  if (button == 272 || button == 273)
  {
    for (auto const& item : items_)
    {
      if (item.hit_rect.IsInside(nux::Point(ix, iy)))
      {
        ActivateItem(item.id);
        return true;
      }
    }
  }
  return true;
}

bool DesktopMenuView::HandleKey(std::uint32_t keysym, std::uint32_t, bool pressed)
{
  if (!visible_ || !pressed)
    return visible_;

  if (keysym == XKB_KEY_Escape)
  {
    Hide();
    return true;
  }
  if (keysym == XKB_KEY_Up)
  {
    if (!items_.empty())
      hovered_idx_ = hovered_idx_ <= 0 ? static_cast<int>(items_.size()) - 1 : hovered_idx_ - 1;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Down)
  {
    if (!items_.empty())
      hovered_idx_ = (hovered_idx_ + 1) % static_cast<int>(items_.size());
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Return || keysym == XKB_KEY_KP_Enter)
  {
    if (hovered_idx_ >= 0 && hovered_idx_ < static_cast<int>(items_.size()))
      ActivateItem(items_[hovered_idx_].id);
    return true;
  }
  return true;
}

} // namespace shell
} // namespace unity
