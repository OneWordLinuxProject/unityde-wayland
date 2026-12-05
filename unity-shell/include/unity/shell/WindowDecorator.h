#pragma once

#include <cstdint>
#include <string>

#include "nux/Geometry.h"
#include "unity/GridManager.h"
#include "unity/WaylandWindowManager.h"
#include "unity/wlr_bridge.h"

namespace unity
{
namespace shell
{

class WindowDecorator
{
public:
  enum class Button
  {
    NONE = 0,
    CLOSE,
    MINIMIZE,
    MAXIMIZE,
  };

  enum class Mode
  {
    NONE = 0,
    DRAG_MOVE,
    DRAG_RESIZE,
    BUTTON_PRESS,
  };

  WindowDecorator(WaylandWindowManager& wm, GridManager& grid, uw_compositor_t* comp);
  ~WindowDecorator() = default;

  void UpdateWindow(Window wid);
  void RefreshAll();
  void RemoveWindow(Window wid);

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed, std::uint32_t time_ms);

  void BeginMove(Window wid, double lx, double ly);
  void BeginResize(Window wid, std::uint32_t edges, double lx, double ly);

  bool IsInteracting() const { return mode_ != Mode::NONE; }
  static int constexpr kTitlebarHeight = 28;
  static int constexpr kResizeGrabPx = 6;

private:
  bool HitTest(int lx, int ly,
               Window& out_wid,
               Button& out_btn,
               std::uint32_t& out_edges,
               bool& out_in_titlebar) const;
  std::uint32_t ComputeResizeEdges(nux::Geometry const& geo, int lx, int ly, bool has_ssd) const;
  char const* CursorNameForEdges(std::uint32_t edges) const;
  Button HitTestTitlebarButton(nux::Geometry const& geo, int lx, int ly) const;
  void RenderTitlebar(uw_window_t* handle);

  WaylandWindowManager& wm_;
  GridManager& grid_;
  uw_compositor_t* comp_;

  Mode mode_ = Mode::NONE;
  Window active_wid_ = 0;
  Window hover_wid_ = 0;
  Button hover_btn_ = Button::NONE;
  Window pressed_wid_ = 0;
  Button pressed_btn_ = Button::NONE;
  std::uint32_t resize_edges_ = 0;
  int resize_start_x_ = 0;
  int resize_start_y_ = 0;
  nux::Geometry resize_orig_geo_;
  std::string current_cursor_ = "default";

  std::uint32_t last_click_ms_ = 0;
  Window last_click_wid_ = 0;
  double last_click_x_ = 0.0;
  double last_click_y_ = 0.0;
};

} // namespace shell
} // namespace unity
