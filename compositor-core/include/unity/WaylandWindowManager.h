#pragma once

#include <unordered_map>
#include <vector>

#include "unity/WindowManager.h"
#include "unity/wlr_bridge.h"

namespace unity
{

class WaylandWindowManager : public WindowManager
{
public:
  explicit WaylandWindowManager(uw_compositor_t* comp);
  ~WaylandWindowManager() override = default;

  void OnWindowMapped(uw_window_t* win);
  void OnWindowUnmapped(uw_window_t* win);
  void OnWindowDestroyed(uw_window_t* win);
  void OnWindowFocused(uw_window_t* win);
  void OnWindowStateChanged(uw_window_t* win);
  void OnOutputUpdated(nux::Geometry const& screen_geo);

  void SetLauncherWidth(int width);
  void SetPanelHeight(int height);
  int LauncherWidth() const { return launcher_width_; }
  int PanelHeight() const { return panel_height_; }

  void SetExpoActive(bool active);
  void SetScaleActive(bool active, bool for_group);

  Window GetActiveWindow() const override;
  std::vector<Window> GetWindowsInStackingOrder() const override;

  bool IsWindowMaximized(Window window_id) const override;
  bool IsWindowFullscreen(Window window_id) const override;
  bool IsWindowMapped(Window window_id) const override;
  bool IsWindowVisible(Window window_id) const override;
  bool IsWindowMinimized(Window window_id) const override;
  bool IsWindowOnCurrentDesktop(Window window_id) const override;

  void ShowDesktop() override;
  bool InShowDesktop() const override { return in_show_desktop_; }

  void Maximize(Window window_id) override;
  void Restore(Window window_id) override;
  void Minimize(Window window_id) override;
  void UnMinimize(Window window_id) override;
  void Close(Window window_id) override;

  void Activate(Window window_id) override;
  void Raise(Window window_id) override;
  void Lower(Window window_id) override;

  void InitiateExpo() override;
  void TerminateExpo() override;
  bool IsExpoActive() const override { return expo_active_; }

  bool ScaleWindowGroup(std::vector<Window> const& windows, int state, bool force) override;
  void TerminateScale() override;
  bool IsScaleActive() const override { return scale_active_; }
  bool IsScaleActiveForGroup() const override { return scale_for_group_; }

  void MoveResizeWindow(Window window_id, nux::Geometry geometry) override;
  void StartMove(Window window_id, int x, int y) override;

  nux::Geometry GetWindowGeometry(Window window_id) const override;
  nux::Geometry GetWindowSavedGeometry(Window window_id) const override;
  nux::Geometry GetScreenGeometry() const override { return screen_geo_; }
  nux::Geometry GetWorkAreaGeometry(Window window_id = 0) const override;

  int WorkspaceCount() const override { return vp_hsize_ * vp_vsize_; }
  nux::Point GetCurrentViewport() const override { return current_vp_; }
  void SetCurrentViewport(nux::Point const& vp) override;
  void SetViewportSize(int horizontal, int vertical) override;
  int GetViewportHSize() const override { return vp_hsize_; }
  int GetViewportVSize() const override { return vp_vsize_; }

  std::string GetWindowName(Window window_id) const override;
  std::string GetWindowAppId(Window window_id) const override;
  std::int32_t GetWindowPid(Window window_id) const override;

  uw_window_t* LookupHandle(Window id) const;
  std::vector<Window> GetWindowsForApp(std::string const& app_id, bool all_workspaces) const;

  nux::Signal<bool> expo_requested;
  nux::Signal<std::vector<Window> const&, bool> scale_requested;

private:
  struct TrackedWindow
  {
    uw_window_t* handle = nullptr;
    nux::Geometry saved_geo;
    bool was_maximized = false;
    bool was_minimized = false;
    bool hidden_by_show_desktop = false;
  };

  void UpdateWorkspaceVisibility();
  void FocusNextTopmostWindow();

  uw_compositor_t* comp_;
  std::unordered_map<Window, TrackedWindow> windows_;
  std::vector<Window> stacking_order_;
  Window active_window_ = 0;

  nux::Geometry screen_geo_{0, 0, 1280, 800};
  int launcher_width_ = 66;
  int panel_height_ = 24;

  // Default Unity 2x2 workspace grid
  int vp_hsize_ = 2;
  int vp_vsize_ = 2;
  nux::Point current_vp_{0, 0};

  bool in_show_desktop_ = false;
  bool expo_active_ = false;
  bool scale_active_ = false;
  bool scale_for_group_ = false;
};

} // namespace unity
