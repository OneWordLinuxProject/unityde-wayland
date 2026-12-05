#include "unity/ExpoSpreadController.h"

#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{

ExpoSpreadController::ExpoSpreadController(WaylandWindowManager& wm, uw_compositor_t* comp)
  : wm_(wm)
  , comp_(comp)
{
  anim_.updated.connect([this](float const& p) { UpdateAnimation(p); });
}

ExpoSpreadController::~ExpoSpreadController()
{
  ClearSceneOverlays();
}

std::vector<nux::Geometry> ExpoSpreadController::ComputeExpoCellGeometries(
  nux::Geometry const& screen_geo,
  int x_offset,
  int y_top_offset,
  int h_count,
  int v_count)
{
  std::vector<nux::Geometry> cells;
  if (h_count <= 0 || v_count <= 0)
    return cells;

  constexpr int kPad = 24;
  int avail_x = screen_geo.x + x_offset + kPad;
  int avail_y = screen_geo.y + y_top_offset + kPad;
  int avail_w = std::max(100, screen_geo.width - x_offset - kPad * 2);
  int avail_h = std::max(100, screen_geo.height - y_top_offset - kPad * 2);

  int cell_w = std::max(64, (avail_w - (h_count - 1) * kPad) / h_count);
  int cell_h = std::max(64, (avail_h - (v_count - 1) * kPad) / v_count);

  cells.reserve(static_cast<std::size_t>(h_count * v_count));
  for (int row = 0; row < v_count; ++row)
  {
    for (int col = 0; col < h_count; ++col)
    {
      cells.emplace_back(
        avail_x + col * (cell_w + kPad),
        avail_y + row * (cell_h + kPad),
        cell_w,
        cell_h);
    }
  }
  return cells;
}

std::vector<nux::Geometry> ExpoSpreadController::ComputeSpreadSlotGeometries(
  std::vector<nux::Geometry> const& orig_geos,
  nux::Geometry const& area,
  int spacing,
  int title_height)
{
  std::vector<nux::Geometry> slots;
  std::size_t n = orig_geos.size();
  if (n == 0)
    return slots;

  int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n))));
  int rows = static_cast<int>(std::ceil(static_cast<double>(n) / cols));

  int cell_w = std::max(80, (area.width - spacing * (cols + 1)) / cols);
  int cell_h = std::max(80, (area.height - spacing * (rows + 1)) / rows);

  slots.reserve(n);
  for (std::size_t i = 0; i < n; ++i)
  {
    int r = static_cast<int>(i) / cols;
    int c = static_cast<int>(i) % cols;
    int cx = area.x + spacing + c * (cell_w + spacing);
    int cy = area.y + spacing + r * (cell_h + spacing) + title_height;
    int ch = std::max(48, cell_h - title_height);

    int ow = std::max(1, orig_geos[i].width);
    int oh = std::max(1, orig_geos[i].height);
    double scale = std::min({1.0, static_cast<double>(cell_w) / ow, static_cast<double>(ch) / oh});

    int tw = std::max(48, static_cast<int>(std::round(ow * scale)));
    int th = std::max(48, static_cast<int>(std::round(oh * scale)));
    int tx = cx + (cell_w - tw) / 2;
    int ty = cy + (ch - th) / 2;
    slots.emplace_back(tx, ty, tw, th);
  }
  return slots;
}

void ExpoSpreadController::ToggleExpo()
{
  if (mode_ == Mode::EXPO)
    ExitExpo();
  else
    EnterExpo();
}

void ExpoSpreadController::EnterExpo()
{
  if (mode_ == Mode::SPREAD)
    ExitSpread();
  if (mode_ == Mode::EXPO)
    return;

  mode_ = Mode::EXPO;
  hovered_vp_ = wm_.GetCurrentViewport();
  wm_.SetExpoActive(true);

  expo_cells_ = ComputeExpoCellGeometries(
    wm_.GetScreenGeometry(),
    wm_.LauncherWidth(),
    wm_.PanelHeight(),
    wm_.GetViewportHSize(),
    wm_.GetViewportVSize());

  anim_.Stop();
  anim_.SetStartValue(0.0f)
       .SetFinishValue(1.0f)
       .SetDuration(cfg_.expo_duration_ms)
       .SetEasingCurve(nux::animation::EasingCurve(nux::animation::EasingCurve::Type::InOutQuad))
       .Start();
}

void ExpoSpreadController::ExitExpo()
{
  if (mode_ != Mode::EXPO)
    return;

  anim_.Stop();
  mode_ = Mode::NONE;
  ClearSceneOverlays();

  // Restore windows to their native positions and visibility for current workspace
  for (Window id : wm_.GetWindowsInStackingOrder())
  {
    if (auto* h = wm_.LookupHandle(id))
    {
      uw_window_restore_scene_box(h);
      uw_window_set_visible(h, wm_.IsWindowOnCurrentDesktop(id) && !uw_window_is_minimized(h));
    }
  }

  wm_.SetExpoActive(false);
}

void ExpoSpreadController::ToggleSpread(bool current_app_only, bool all_workspaces)
{
  if (mode_ == Mode::SPREAD)
  {
    ExitSpread();
    return;
  }

  std::string filter_app;
  if (current_app_only)
  {
    Window active = wm_.GetActiveWindow();
    if (active != 0)
      filter_app = wm_.GetWindowAppId(active);
  }

  std::vector<Window> targets = wm_.GetWindowsForApp(filter_app, all_workspaces);
  if (targets.empty())
    return;

  EnterSpread(targets, current_app_only);
}

void ExpoSpreadController::EnterSpread(std::vector<Window> const& windows, bool for_group)
{
  if (mode_ == Mode::EXPO)
    ExitExpo();
  if (windows.empty())
    return;

  mode_ = Mode::SPREAD;
  spread_for_group_ = for_group;
  wm_.SetScaleActive(true, for_group);

  std::vector<nux::Geometry> origs;
  origs.reserve(windows.size());
  for (Window id : windows)
  {
    nux::Geometry g = wm_.GetWindowGeometry(id);
    if (g.IsNull())
      g = nux::Geometry(wm_.LauncherWidth(), wm_.PanelHeight(), 640, 480);
    origs.push_back(g);
  }

  nux::Geometry wa = wm_.GetWorkAreaGeometry();
  auto targets = ComputeSpreadSlotGeometries(origs, wa, cfg_.spread_spacing, cfg_.spread_title_height);

  spread_slots_.clear();
  for (std::size_t i = 0; i < windows.size(); ++i)
  {
    SpreadSlot slot;
    slot.window_id = windows[i];
    slot.start_geo = origs[i];
    slot.target_geo = targets[i];
    slot.titlebar_geo = nux::Geometry(
      targets[i].x,
      targets[i].y - cfg_.spread_title_height,
      targets[i].width,
      cfg_.spread_title_height);
    slot.close_button_geo = nux::Geometry(
      targets[i].x + 4,
      targets[i].y - cfg_.spread_title_height + 4,
      cfg_.close_btn_size,
      cfg_.close_btn_size);
    spread_slots_.push_back(slot);

    if (auto* h = wm_.LookupHandle(windows[i]))
      uw_window_set_visible(h, true);
  }

  int duration_ms = static_cast<int>(1000.0f / std::max(0.5f, cfg_.spread_speed)); // speed 5.0 -> 200ms
  anim_.Stop();
  anim_.SetStartValue(0.0f)
       .SetFinishValue(1.0f)
       .SetDuration(duration_ms)
       .SetEasingCurve(nux::animation::EasingCurve(nux::animation::EasingCurve::Type::OutQuad))
       .Start();
}

void ExpoSpreadController::ExitSpread()
{
  if (mode_ != Mode::SPREAD)
    return;

  anim_.Stop();
  mode_ = Mode::NONE;
  ClearSceneOverlays();

  for (auto const& slot : spread_slots_)
  {
    if (auto* h = wm_.LookupHandle(slot.window_id))
    {
      uw_window_restore_scene_box(h);
      uw_window_set_visible(h, wm_.IsWindowOnCurrentDesktop(slot.window_id) && !uw_window_is_minimized(h));
    }
  }
  spread_slots_.clear();
  wm_.SetScaleActive(false, false);
}

void ExpoSpreadController::UpdateAnimation(float progress)
{
  if (mode_ == Mode::EXPO)
    RebuildExpoOverlays(progress);
  else if (mode_ == Mode::SPREAD)
    RebuildSpreadOverlays(progress);
}

void ExpoSpreadController::ClearSceneOverlays()
{
  for (auto* r : expo_rects_)
    uw_scene_rect_free(r);
  expo_rects_.clear();

  for (auto& s : spread_slots_)
  {
    uw_scene_rect_free(s.frame_rect);
    uw_scene_rect_free(s.titlebar_rect);
    uw_scene_rect_free(s.close_rect);
    s.frame_rect = nullptr;
    s.titlebar_rect = nullptr;
    s.close_rect = nullptr;
  }

  if (backdrop_rect_)
  {
    uw_scene_rect_free(backdrop_rect_);
    backdrop_rect_ = nullptr;
  }
}

void ExpoSpreadController::RebuildExpoOverlays(float progress)
{
  if (!comp_)
    return;

  nux::Geometry scr = wm_.GetScreenGeometry();
  if (!backdrop_rect_)
  {
    backdrop_rect_ = uw_scene_rect_new(comp_, UW_LAYER_EXPO_SPREAD,
                                       scr.x, scr.y, scr.width, scr.height,
                                       0.05f, 0.04f, 0.06f, 0.85f * progress);
  }
  else
  {
    uw_scene_rect_update(backdrop_rect_, scr.x, scr.y, scr.width, scr.height,
                         0.05f, 0.04f, 0.06f, 0.85f * progress);
  }

  int h_cnt = wm_.GetViewportHSize();
  for (std::size_t i = 0; i < expo_cells_.size(); ++i)
  {
    int vx = static_cast<int>(i) % h_cnt;
    int vy = static_cast<int>(i) / h_cnt;
    bool is_selected = (vx == hovered_vp_.x && vy == hovered_vp_.y);

    auto const& c = expo_cells_[i];
    // Interpolate from full screen to cell rect
    int rx = static_cast<int>(scr.x + (c.x - scr.x) * progress);
    int ry = static_cast<int>(scr.y + (c.y - scr.y) * progress);
    int rw = static_cast<int>(scr.width + (c.width - scr.width) * progress);
    int rh = static_cast<int>(scr.height + (c.height - scr.height) * progress);

    float r = is_selected ? 0.867f : 0.243f; // Ubuntu Orange highlight vs Aubergine
    float g = is_selected ? 0.282f : 0.125f;
    float b = is_selected ? 0.078f : 0.376f;
    float a = is_selected ? 0.90f : 0.70f;

    if (i >= expo_rects_.size())
    {
      expo_rects_.push_back(uw_scene_rect_new(comp_, UW_LAYER_EXPO_SPREAD, rx, ry, rw, rh, r, g, b, a));
    }
    else
    {
      uw_scene_rect_update(expo_rects_[i], rx, ry, rw, rh, r, g, b, a);
    }
  }

  // Scale all windows into their workspace thumbnail cell
  for (Window id : wm_.GetWindowsInStackingOrder())
  {
    auto* h = wm_.LookupHandle(id);
    if (!h || !uw_window_is_mapped(h) || uw_window_is_minimized(h))
      continue;
    int wx = 0, wy = 0;
    uw_window_get_workspace(h, &wx, &wy);
    std::size_t idx = static_cast<std::size_t>(wy * h_cnt + wx);
    if (idx >= expo_cells_.size())
      continue;

    auto const& c = expo_cells_[idx];
    uw_window_set_visible(h, true);
    nux::Geometry g = wm_.GetWindowGeometry(id);
    double sx_ratio = static_cast<double>(c.width) / std::max(1, scr.width);
    double sy_ratio = static_cast<double>(c.height) / std::max(1, scr.height);

    int tx = c.x + static_cast<int>(g.x * sx_ratio);
    int ty = c.y + static_cast<int>(g.y * sy_ratio);
    int tw = std::max(16, static_cast<int>(g.width * sx_ratio));
    int th = std::max(16, static_cast<int>(g.height * sy_ratio));

    int ix = static_cast<int>(g.x + (tx - g.x) * progress);
    int iy = static_cast<int>(g.y + (ty - g.y) * progress);
    int iw = static_cast<int>(g.width + (tw - g.width) * progress);
    int ih = static_cast<int>(g.height + (th - g.height) * progress);
    uw_window_set_scene_scale_box(h, ix, iy, iw, ih);
  }
}

void ExpoSpreadController::RebuildSpreadOverlays(float progress)
{
  if (!comp_)
    return;

  nux::Geometry scr = wm_.GetScreenGeometry();
  if (!backdrop_rect_)
  {
    backdrop_rect_ = uw_scene_rect_new(comp_, UW_LAYER_EXPO_SPREAD,
                                       scr.x, scr.y, scr.width, scr.height,
                                       0.04f, 0.03f, 0.05f, 0.65f * progress);
  }
  else
  {
    uw_scene_rect_update(backdrop_rect_, scr.x, scr.y, scr.width, scr.height,
                         0.04f, 0.03f, 0.05f, 0.65f * progress);
  }

  for (auto& slot : spread_slots_)
  {
    auto* h = wm_.LookupHandle(slot.window_id);
    if (!h)
      continue;

    int ix = static_cast<int>(slot.start_geo.x + (slot.target_geo.x - slot.start_geo.x) * progress);
    int iy = static_cast<int>(slot.start_geo.y + (slot.target_geo.y - slot.start_geo.y) * progress);
    int iw = static_cast<int>(slot.start_geo.width + (slot.target_geo.width - slot.start_geo.width) * progress);
    int ih = static_cast<int>(slot.start_geo.height + (slot.target_geo.height - slot.start_geo.height) * progress);
    uw_window_set_scene_scale_box(h, ix, iy, std::max(16, iw), std::max(16, ih));

    // Fake titlebar + Ubuntu close button above the scaled window
    int tx = ix;
    int ty = iy - cfg_.spread_title_height;
    int tw = std::max(32, iw);
    if (!slot.titlebar_rect)
    {
      slot.titlebar_rect = uw_scene_rect_new(comp_, UW_LAYER_EXPO_SPREAD,
                                             tx, ty, tw, cfg_.spread_title_height,
                                             0.20f, 0.19f, 0.18f, 0.92f * progress);
    }
    else
    {
      uw_scene_rect_update(slot.titlebar_rect, tx, ty, tw, cfg_.spread_title_height,
                           0.20f, 0.19f, 0.18f, 0.92f * progress);
    }

    int cx = tx + 4;
    int cy = ty + 4;
    if (!slot.close_rect)
    {
      slot.close_rect = uw_scene_rect_new(comp_, UW_LAYER_EXPO_SPREAD,
                                          cx, cy, cfg_.close_btn_size, cfg_.close_btn_size,
                                          0.867f, 0.282f, 0.078f, progress);
    }
    else
    {
      uw_scene_rect_update(slot.close_rect, cx, cy, cfg_.close_btn_size, cfg_.close_btn_size,
                           0.867f, 0.282f, 0.078f, progress);
    }
  }
}

bool ExpoSpreadController::HandlePointerMotion(double lx, double ly)
{
  if (mode_ == Mode::NONE)
    return false;

  if (mode_ == Mode::EXPO)
  {
    int h_cnt = wm_.GetViewportHSize();
    nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
    for (std::size_t i = 0; i < expo_cells_.size(); ++i)
    {
      if (expo_cells_[i].IsInside(pt))
      {
        nux::Point np(static_cast<int>(i) % h_cnt, static_cast<int>(i) / h_cnt);
        if (np != hovered_vp_)
        {
          hovered_vp_ = np;
          RebuildExpoOverlays(1.0f);
        }
        break;
      }
    }
  }
  return true;
}

bool ExpoSpreadController::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (mode_ == Mode::NONE)
    return false;
  if (!pressed || button != BTN_LEFT)
    return true;

  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));

  if (mode_ == Mode::EXPO)
  {
    int h_cnt = wm_.GetViewportHSize();
    for (std::size_t i = 0; i < expo_cells_.size(); ++i)
    {
      if (expo_cells_[i].IsInside(pt))
      {
        wm_.SetCurrentViewport(nux::Point(static_cast<int>(i) % h_cnt, static_cast<int>(i) / h_cnt));
        ExitExpo();
        return true;
      }
    }
    ExitExpo();
    return true;
  }

  if (mode_ == Mode::SPREAD)
  {
    for (auto const& slot : spread_slots_)
    {
      if (slot.close_button_geo.IsInside(pt))
      {
        wm_.Close(slot.window_id);
        ExitSpread();
        return true;
      }
      if (slot.target_geo.IsInside(pt) || slot.titlebar_geo.IsInside(pt))
      {
        Window target = slot.window_id;
        ExitSpread();
        wm_.Activate(target);
        return true;
      }
    }
    ExitSpread();
    return true;
  }

  return true;
}

bool ExpoSpreadController::HandleKey(std::uint32_t keysym, std::uint32_t, bool pressed)
{
  if (mode_ == Mode::NONE)
    return false;
  if (!pressed)
    return true;

  if (keysym == XKB_KEY_Escape || keysym == XKB_KEY_Return)
  {
    if (mode_ == Mode::EXPO)
    {
      if (keysym == XKB_KEY_Return)
        wm_.SetCurrentViewport(hovered_vp_);
      ExitExpo();
    }
    else if (mode_ == Mode::SPREAD)
    {
      ExitSpread();
    }
    return true;
  }

  return true;
}

} // namespace unity
