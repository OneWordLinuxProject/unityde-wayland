#include "unity/WaylandWindowManager.h"

#include <algorithm>

namespace unity
{

WaylandWindowManager::WaylandWindowManager(uw_compositor_t* comp)
  : comp_(comp)
{}

void WaylandWindowManager::OnOutputUpdated(nux::Geometry const& screen_geo)
{
  screen_geo_ = screen_geo;
}

void WaylandWindowManager::SetLauncherWidth(int width)
{
  launcher_width_ = width;
}

void WaylandWindowManager::SetPanelHeight(int height)
{
  panel_height_ = height;
}

void WaylandWindowManager::SetExpoActive(bool active)
{
  if (expo_active_ == active)
    return;
  expo_active_ = active;
  if (active)
    initiate_expo.emit();
  else
    terminate_expo.emit();
}

void WaylandWindowManager::SetScaleActive(bool active, bool for_group)
{
  if (scale_active_ == active && scale_for_group_ == for_group)
    return;
  scale_active_ = active;
  scale_for_group_ = active ? for_group : false;
  if (active)
    initiate_spread.emit();
  else
    terminate_spread.emit();
}

void WaylandWindowManager::OnWindowMapped(uw_window_t* win)
{
  if (!win)
    return;

  Window id = uw_window_id(win);
  uw_window_set_workspace(win, current_vp_.x, current_vp_.y);

  uw_box_t box = uw_window_geometry(win);
  nux::Geometry workarea = GetWorkAreaGeometry(id);
  bool initially_maximized = uw_window_is_maximized(win);

  TrackedWindow tw;
  tw.handle = win;

  if (initially_maximized && !workarea.IsNull())
  {
    tw.was_maximized = true;
    int def_w = std::min(960, std::max(320, workarea.width - 80));
    int def_h = std::min(680, std::max(240, workarea.height - 60));
    tw.saved_geo = nux::Geometry(
      workarea.x + std::max(0, (workarea.width - def_w) / 2),
      workarea.y + std::max(0, (workarea.height - def_h) / 2),
      def_w, def_h);
    uw_window_set_geometry(win, uw_box_t{workarea.x, workarea.y, workarea.width, workarea.height});
  }
  else
  {
    // Give new windows comfortable breathing margin from Launcher & Top Panel
    if (box.x <= workarea.x)
      box.x = workarea.x + 28;
    if (box.y <= workarea.y)
      box.y = workarea.y + 20;

    // Cascade multiple windows cleanly (+36, +32) and clamp inside workarea
    for (int attempt = 0; attempt < 12; ++attempt)
    {
      bool overlaps = false;
      for (auto const& [oid, otw] : windows_)
      {
        if (oid == id || !otw.handle || !uw_window_is_mapped(otw.handle))
          continue;
        uw_box_t ob = uw_window_geometry(otw.handle);
        if (std::abs(ob.x - box.x) < 20 && std::abs(ob.y - box.y) < 20)
        {
          overlaps = true;
          break;
        }
      }
      if (!overlaps)
        break;
      box.x += 36;
      box.y += 32;
      if (box.x + std::max(box.width, 240) > workarea.x + workarea.width - 16)
        box.x = workarea.x + 28;
      if (box.y + std::max(box.height, 180) > workarea.y + workarea.height - 16)
        box.y = workarea.y + 20;
    }

    int span_w = (box.width > 0) ? box.width : 240;
    int span_h = (box.height > 0) ? box.height : 180;
    int max_x = std::max(workarea.x, workarea.x + workarea.width - span_w);
    int max_y = std::max(workarea.y, workarea.y + workarea.height - span_h);
    box.x = std::clamp(box.x, workarea.x, max_x);
    box.y = std::clamp(box.y, workarea.y, max_y);

    uw_window_move(win, box.x, box.y);
    tw.saved_geo = nux::Geometry(box.x, box.y, box.width, box.height);
  }

  windows_[id] = tw;

  if (std::find(stacking_order_.begin(), stacking_order_.end(), id) == stacking_order_.end())
    stacking_order_.push_back(id);

  window_mapped.emit(id);
  if (initially_maximized)
    window_maximized.emit(id);
}

void WaylandWindowManager::FocusNextTopmostWindow()
{
  Window fallback = 0;
  for (auto it = stacking_order_.rbegin(); it != stacking_order_.rend(); ++it)
  {
    Window cand = *it;
    uw_window_t* h = LookupHandle(cand);
    if (!h || !uw_window_is_mapped(h) || uw_window_is_minimized(h))
      continue;
    if (IsWindowOnCurrentDesktop(cand))
    {
      Activate(cand);
      return;
    }
    if (fallback == 0)
      fallback = cand;
  }
  if (fallback != 0)
  {
    Activate(fallback);
    return;
  }
  window_focus_changed.emit(0);
}

void WaylandWindowManager::OnWindowUnmapped(uw_window_t* win)
{
  if (!win)
    return;
  Window id = uw_window_id(win);
  bool was_active = (active_window_ == id);
  if (was_active)
    active_window_ = 0;

  stacking_order_.erase(
    std::remove(stacking_order_.begin(), stacking_order_.end(), id),
    stacking_order_.end());

  window_unmapped.emit(id);
  if (was_active)
    FocusNextTopmostWindow();
}

void WaylandWindowManager::OnWindowDestroyed(uw_window_t* win)
{
  if (!win)
    return;
  Window id = uw_window_id(win);
  bool was_active = (active_window_ == id);
  if (was_active)
    active_window_ = 0;

  stacking_order_.erase(
    std::remove(stacking_order_.begin(), stacking_order_.end(), id),
    stacking_order_.end());
  windows_.erase(id);
  if (was_active)
    FocusNextTopmostWindow();
}

void WaylandWindowManager::OnWindowFocused(uw_window_t* win)
{
  Window id = win ? uw_window_id(win) : 0;
  if (id != 0)
  {
    auto it = std::find(stacking_order_.begin(), stacking_order_.end(), id);
    if (it != stacking_order_.end())
    {
      stacking_order_.erase(it);
      stacking_order_.push_back(id);
    }
  }
  active_window_ = id;
  window_focus_changed.emit(id);
}

void WaylandWindowManager::OnWindowStateChanged(uw_window_t* win)
{
  if (!win)
    return;
  Window id = uw_window_id(win);
  auto it = windows_.find(id);
  if (it == windows_.end())
    return;

  bool is_max = uw_window_is_maximized(win);
  bool is_min = uw_window_is_minimized(win);

  if (is_max && !it->second.was_maximized)
  {
    uw_box_t cur = uw_window_geometry(win);
    if (cur.width > 0 && cur.height > 0)
      it->second.saved_geo = nux::Geometry(cur.x, cur.y, cur.width, cur.height);
    nux::Geometry wa = GetWorkAreaGeometry(id);
    uw_window_set_geometry(win, uw_box_t{wa.x, wa.y, wa.width, wa.height});
    it->second.was_maximized = true;
    window_maximized.emit(id);
  }
  else if (!is_max && it->second.was_maximized)
  {
    it->second.was_maximized = false;
    auto const& sg = it->second.saved_geo;
    if (!sg.IsNull())
      uw_window_set_geometry(win, uw_box_t{sg.x, sg.y, sg.width, sg.height});
    window_restored.emit(id);
  }

  if (is_min && !it->second.was_minimized)
  {
    it->second.was_minimized = true;
    window_minimized.emit(id);
  }
  else if (!is_min && it->second.was_minimized)
  {
    it->second.was_minimized = false;
    window_unminimized.emit(id);
  }
}

Window WaylandWindowManager::GetActiveWindow() const
{
  return active_window_;
}

std::vector<Window> WaylandWindowManager::GetWindowsInStackingOrder() const
{
  return stacking_order_;
}

uw_window_t* WaylandWindowManager::LookupHandle(Window id) const
{
  auto it = windows_.find(id);
  return (it != windows_.end()) ? it->second.handle : nullptr;
}

bool WaylandWindowManager::IsWindowMaximized(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_is_maximized(h) : false;
}

bool WaylandWindowManager::IsWindowFullscreen(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_is_fullscreen(h) : false;
}

bool WaylandWindowManager::IsWindowMapped(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_is_mapped(h) : false;
}

bool WaylandWindowManager::IsWindowVisible(Window window_id) const
{
  return IsWindowMapped(window_id) && !IsWindowMinimized(window_id) && IsWindowOnCurrentDesktop(window_id);
}

bool WaylandWindowManager::IsWindowMinimized(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_is_minimized(h) : false;
}

bool WaylandWindowManager::IsWindowOnCurrentDesktop(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  if (!h)
    return false;
  int wx = 0, wy = 0;
  uw_window_get_workspace(h, &wx, &wy);
  return wx == current_vp_.x && wy == current_vp_.y;
}

void WaylandWindowManager::ShowDesktop()
{
  in_show_desktop_ = !in_show_desktop_;
  for (auto& [id, tw] : windows_)
  {
    if (!tw.handle || !IsWindowOnCurrentDesktop(id))
      continue;
    if (in_show_desktop_)
    {
      if (!uw_window_is_minimized(tw.handle))
      {
        tw.hidden_by_show_desktop = true;
        uw_window_set_visible(tw.handle, false);
      }
    }
    else if (tw.hidden_by_show_desktop)
    {
      tw.hidden_by_show_desktop = false;
      uw_window_set_visible(tw.handle, !uw_window_is_minimized(tw.handle));
    }
  }
  show_desktop_changed.emit();
}

void WaylandWindowManager::Maximize(Window window_id)
{
  auto it = windows_.find(window_id);
  if (it == windows_.end() || !it->second.handle)
    return;
  if (!uw_window_is_maximized(it->second.handle))
  {
    nux::Geometry cur = GetWindowGeometry(window_id);
    if (!cur.IsNull())
      it->second.saved_geo = cur;
  }
  uw_window_set_maximized(it->second.handle, true);
  nux::Geometry wa = GetWorkAreaGeometry(window_id);
  if (!wa.IsNull())
    uw_window_set_geometry(it->second.handle, uw_box_t{wa.x, wa.y, wa.width, wa.height});
}

void WaylandWindowManager::Restore(Window window_id)
{
  auto it = windows_.find(window_id);
  if (it == windows_.end() || !it->second.handle)
    return;
  uw_window_set_tiled(it->second.handle, UW_EDGE_NONE);
  uw_window_set_maximized(it->second.handle, false);
  if (!it->second.saved_geo.IsNull())
  {
    nux::Geometry sg = it->second.saved_geo;
    uw_window_set_geometry(it->second.handle, uw_box_t{sg.x, sg.y, sg.width, sg.height});
  }
}

void WaylandWindowManager::Minimize(Window window_id)
{
  if (auto* h = LookupHandle(window_id))
    uw_window_set_minimized(h, true);
}

void WaylandWindowManager::UnMinimize(Window window_id)
{
  if (auto* h = LookupHandle(window_id))
    uw_window_set_minimized(h, false);
}

void WaylandWindowManager::Close(Window window_id)
{
  if (auto* h = LookupHandle(window_id))
    uw_window_close(h);
}

void WaylandWindowManager::Activate(Window window_id)
{
  if (auto* h = LookupHandle(window_id))
  {
    if (uw_window_is_minimized(h))
      UnMinimize(window_id);
    int wx = 0, wy = 0;
    uw_window_get_workspace(h, &wx, &wy);
    if (wx != current_vp_.x || wy != current_vp_.y)
      SetCurrentViewport(nux::Point(wx, wy));
    uw_window_raise(h);
    uw_window_activate(h, true);
  }
}

void WaylandWindowManager::Raise(Window window_id)
{
  if (auto* h = LookupHandle(window_id))
    uw_window_raise(h);
}

void WaylandWindowManager::Lower(Window window_id)
{
  if (auto* h = LookupHandle(window_id))
    uw_window_lower(h);
}

void WaylandWindowManager::InitiateExpo()
{
  expo_requested.emit(true);
}

void WaylandWindowManager::TerminateExpo()
{
  expo_requested.emit(false);
}

bool WaylandWindowManager::ScaleWindowGroup(std::vector<Window> const& windows, int, bool)
{
  scale_requested.emit(windows, true);
  return true;
}

void WaylandWindowManager::TerminateScale()
{
  scale_requested.emit({}, false);
}

void WaylandWindowManager::MoveResizeWindow(Window window_id, nux::Geometry geometry)
{
  auto it = windows_.find(window_id);
  if (it == windows_.end() || !it->second.handle)
    return;
  if (!uw_window_is_maximized(it->second.handle))
    it->second.saved_geo = geometry;
  uw_window_set_geometry(it->second.handle, uw_box_t{geometry.x, geometry.y, geometry.width, geometry.height});
  window_resized.emit(window_id);
}

void WaylandWindowManager::StartMove(Window window_id, int, int)
{
  Activate(window_id);
}

nux::Geometry WaylandWindowManager::GetWindowGeometry(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  if (!h)
    return {};
  uw_box_t b = uw_window_geometry(h);
  return nux::Geometry(b.x, b.y, b.width, b.height);
}

nux::Geometry WaylandWindowManager::GetWindowSavedGeometry(Window window_id) const
{
  auto it = windows_.find(window_id);
  if (it != windows_.end() && !it->second.saved_geo.IsNull())
    return it->second.saved_geo;
  return GetWindowGeometry(window_id);
}

nux::Geometry WaylandWindowManager::GetWorkAreaGeometry(Window) const
{
  int x = screen_geo_.x + launcher_width_;
  int y = screen_geo_.y + panel_height_;
  int w = std::max(1, screen_geo_.width - launcher_width_);
  int h = std::max(1, screen_geo_.height - panel_height_);
  return nux::Geometry(x, y, w, h);
}

void WaylandWindowManager::SetCurrentViewport(nux::Point const& vp)
{
  nux::Point clamped(
    std::clamp(vp.x, 0, std::max(0, vp_hsize_ - 1)),
    std::clamp(vp.y, 0, std::max(0, vp_vsize_ - 1)));
  if (clamped == current_vp_)
    return;
  current_vp_ = clamped;
  UpdateWorkspaceVisibility();
}

void WaylandWindowManager::SetViewportSize(int horizontal, int vertical)
{
  vp_hsize_ = std::max(1, horizontal);
  vp_vsize_ = std::max(1, vertical);
  current_vp_.x = std::clamp(current_vp_.x, 0, vp_hsize_ - 1);
  current_vp_.y = std::clamp(current_vp_.y, 0, vp_vsize_ - 1);
  viewport_layout_changed.emit(vp_hsize_, vp_vsize_);
}

void WaylandWindowManager::UpdateWorkspaceVisibility()
{
  for (auto const& [id, tw] : windows_)
  {
    if (!tw.handle)
      continue;
    bool vis = IsWindowOnCurrentDesktop(id) && !uw_window_is_minimized(tw.handle) && !tw.hidden_by_show_desktop;
    uw_window_set_visible(tw.handle, vis);
  }
}

std::string WaylandWindowManager::GetWindowName(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_title(h) : "";
}

std::string WaylandWindowManager::GetWindowAppId(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_app_id(h) : "";
}

std::int32_t WaylandWindowManager::GetWindowPid(Window window_id) const
{
  auto* h = LookupHandle(window_id);
  return h ? uw_window_pid(h) : 0;
}

std::vector<Window> WaylandWindowManager::GetWindowsForApp(std::string const& app_id, bool all_workspaces) const
{
  std::vector<Window> out;
  for (Window id : stacking_order_)
  {
    auto* h = LookupHandle(id);
    if (!h || !uw_window_is_mapped(h))
      continue;
    if (!all_workspaces && !IsWindowOnCurrentDesktop(id))
      continue;
    if (!app_id.empty() && uw_window_app_id(h) != app_id)
      continue;
    out.push_back(id);
  }
  return out;
}

} // namespace unity
