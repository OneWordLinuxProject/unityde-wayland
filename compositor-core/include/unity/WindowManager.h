#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "nux/Color.h"
#include "nux/Geometry.h"
#include "nux/Signal.h"

namespace unity
{

using Window = std::uint64_t;

class WindowManager
{
public:
  virtual ~WindowManager() = default;

  enum class FocusVisibility
  {
    OnlyVisible,
    ForceUnminimizeInvisible,
    ForceUnminimizeOnCurrentDesktop
  };

  enum class Edge : unsigned
  {
    LEFT,
    RIGHT,
    TOP,
    BOTTOM
  };

  virtual Window GetActiveWindow() const = 0;
  virtual std::vector<Window> GetWindowsInStackingOrder() const = 0;

  virtual bool IsWindowMaximized(Window window_id) const = 0;
  virtual bool IsWindowFullscreen(Window window_id) const = 0;
  virtual bool IsWindowMapped(Window window_id) const = 0;
  virtual bool IsWindowVisible(Window window_id) const = 0;
  virtual bool IsWindowMinimized(Window window_id) const = 0;
  virtual bool IsWindowOnCurrentDesktop(Window window_id) const = 0;

  virtual void ShowDesktop() = 0;
  virtual bool InShowDesktop() const = 0;

  virtual void Maximize(Window window_id) = 0;
  virtual void Restore(Window window_id) = 0;
  virtual void Minimize(Window window_id) = 0;
  virtual void UnMinimize(Window window_id) = 0;
  virtual void Close(Window window_id) = 0;

  virtual void Activate(Window window_id) = 0;
  virtual void Raise(Window window_id) = 0;
  virtual void Lower(Window window_id) = 0;

  virtual void InitiateExpo() = 0;
  virtual void TerminateExpo() = 0;
  virtual bool IsExpoActive() const = 0;

  virtual bool ScaleWindowGroup(std::vector<Window> const& windows, int state, bool force) = 0;
  virtual void TerminateScale() = 0;
  virtual bool IsScaleActive() const = 0;
  virtual bool IsScaleActiveForGroup() const = 0;

  virtual void MoveResizeWindow(Window window_id, nux::Geometry geometry) = 0;
  virtual void StartMove(Window window_id, int x, int y) = 0;

  virtual nux::Geometry GetWindowGeometry(Window window_id) const = 0;
  virtual nux::Geometry GetWindowSavedGeometry(Window window_id) const = 0;
  virtual nux::Geometry GetScreenGeometry() const = 0;
  virtual nux::Geometry GetWorkAreaGeometry(Window window_id = 0) const = 0;

  virtual int WorkspaceCount() const = 0;
  virtual nux::Point GetCurrentViewport() const = 0;
  virtual void SetCurrentViewport(nux::Point const& vp) = 0;
  virtual void SetViewportSize(int horizontal, int vertical) = 0;
  virtual int GetViewportHSize() const = 0;
  virtual int GetViewportVSize() const = 0;

  virtual std::string GetWindowName(Window window_id) const = 0;
  virtual std::string GetWindowAppId(Window window_id) const = 0;
  virtual std::int32_t GetWindowPid(Window window_id) const = 0;

  // Signals matching unity-shared/WindowManager.h
  nux::Signal<Window> window_mapped;
  nux::Signal<Window> window_unmapped;
  nux::Signal<Window> window_maximized;
  nux::Signal<Window> window_restored;
  nux::Signal<Window> window_minimized;
  nux::Signal<Window> window_unminimized;
  nux::Signal<Window> window_fullscreen;
  nux::Signal<Window> window_unfullscreen;
  nux::Signal<Window> window_resized;
  nux::Signal<Window> window_moved;
  nux::Signal<Window> window_focus_changed;

  nux::Signal<> show_desktop_changed;
  nux::Signal<> initiate_spread;
  nux::Signal<> terminate_spread;
  nux::Signal<> initiate_expo;
  nux::Signal<> terminate_expo;
  nux::Signal<int, int> viewport_layout_changed;

  nux::Color average_color = unity::colors::Aubergine;
};

} // namespace unity
