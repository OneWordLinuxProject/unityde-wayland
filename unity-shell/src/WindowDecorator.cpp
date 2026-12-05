#include "unity/shell/WindowDecorator.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

namespace
{

constexpr std::uint32_t kBtnLeft = 272;
constexpr std::uint32_t kBtnRight = 273;

nux::Geometry ButtonRect(nux::Geometry const& geo, WindowDecorator::Button btn)
{
  int const y = geo.y + 5;
  switch (btn)
  {
    case WindowDecorator::Button::CLOSE:    return nux::Geometry(geo.x + 8, y, 18, 18);
    case WindowDecorator::Button::MINIMIZE: return nux::Geometry(geo.x + 30, y, 18, 18);
    case WindowDecorator::Button::MAXIMIZE: return nux::Geometry(geo.x + 52, y, 18, 18);
    default: return {};
  }
}

char const* ControlSvgAsset(char const* prefix, bool active, bool hovered, bool pressed)
{
  if (!active)
  {
    if (std::string(prefix) == "close") return "window_controls/close_unfocused.svg";
    if (std::string(prefix) == "minimize") return "window_controls/minimize_unfocused.svg";
    return "window_controls/maximize_unfocused.svg";
  }
  if (pressed)
  {
    if (std::string(prefix) == "close") return "window_controls/close_focused_pressed.svg";
    if (std::string(prefix) == "minimize") return "window_controls/minimize_focused_pressed.svg";
    return "window_controls/maximize_focused_pressed.svg";
  }
  if (hovered)
  {
    if (std::string(prefix) == "close") return "window_controls/close_focused_prelight.svg";
    if (std::string(prefix) == "minimize") return "window_controls/minimize_focused_prelight.svg";
    return "window_controls/maximize_focused_prelight.svg";
  }
  if (std::string(prefix) == "close") return "window_controls/close_focused_normal.svg";
  if (std::string(prefix) == "minimize") return "window_controls/minimize_focused_normal.svg";
  return "window_controls/maximize_focused_normal.svg";
}

} // namespace

WindowDecorator::WindowDecorator(WaylandWindowManager& wm, GridManager& grid, uw_compositor_t* comp)
  : wm_(wm)
  , grid_(grid)
  , comp_(comp)
{
}

void WindowDecorator::UpdateWindow(Window wid)
{
  uw_window_t* handle = wm_.LookupHandle(wid);
  if (!handle || !uw_window_is_mapped(handle))
    return;
  RenderTitlebar(handle);
}

void WindowDecorator::RefreshAll()
{
  for (Window wid : wm_.GetWindowsInStackingOrder())
    UpdateWindow(wid);
}

void WindowDecorator::RemoveWindow(Window wid)
{
  if (active_wid_ == wid)
  {
    if (mode_ == Mode::DRAG_MOVE)
      grid_.EndWindowDrag();
    mode_ = Mode::NONE;
    active_wid_ = 0;
  }
  if (hover_wid_ == wid)
  {
    hover_wid_ = 0;
    hover_btn_ = Button::NONE;
  }
  if (pressed_wid_ == wid)
  {
    pressed_wid_ = 0;
    pressed_btn_ = Button::NONE;
    if (mode_ == Mode::BUTTON_PRESS)
      mode_ = Mode::NONE;
  }
  if (last_click_wid_ == wid)
    last_click_wid_ = 0;
}

void WindowDecorator::RenderTitlebar(uw_window_t* handle)
{
  if (!handle)
    return;

  Window wid = uw_window_id(handle);
  bool active = uw_window_is_active(handle);
  if (active)
    uw_window_set_border_color(handle, 0.24f, 0.23f, 0.21f, 1.0f);
  else
    uw_window_set_border_color(handle, 0.19f, 0.18f, 0.17f, 1.0f);

  if (!uw_window_has_ssd(handle))
    return;

  uw_box_t box = uw_window_geometry(handle);
  int w = box.width;
  int h = kTitlebarHeight;
  if (w < 80)
    return;

  cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  cairo_t* cr = cairo_create(surf);

  // Authentic Ubuntu Ambiance gradient (#595853 -> #4B4A46 -> #3C3B37 focused)
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, 0, 0, h);
  if (active)
  {
    cairo_pattern_add_color_stop_rgba(pat, 0.0, 0.349, 0.345, 0.325, 1.0);
    cairo_pattern_add_color_stop_rgba(pat, 0.45, 0.294, 0.290, 0.275, 1.0);
    cairo_pattern_add_color_stop_rgba(pat, 1.0, 0.235, 0.231, 0.216, 1.0);
  }
  else
  {
    cairo_pattern_add_color_stop_rgba(pat, 0.0, 0.251, 0.247, 0.231, 1.0);
    cairo_pattern_add_color_stop_rgba(pat, 1.0, 0.208, 0.204, 0.188, 1.0);
  }

  cairo_save(cr);
  draw::RoundedRect(cr, 0.0, 0.0, static_cast<double>(w), static_cast<double>(h + 6), 6.0);
  cairo_clip(cr);
  cairo_set_source(cr, pat);
  cairo_rectangle(cr, 0, 0, w, h);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);

  // Subtle top highlight & bottom hairline
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, active ? 0.11 : 0.05);
  cairo_rectangle(cr, 1, 0, std::max(0, w - 2), 1);
  cairo_fill(cr);

  cairo_set_source_rgba(cr, 0.14, 0.13, 0.12, 1.0);
  cairo_rectangle(cr, 0, h - 1, w, 1);
  cairo_fill(cr);
  cairo_restore(cr);

  bool press_close = (pressed_wid_ == wid && pressed_btn_ == Button::CLOSE && hover_wid_ == wid && hover_btn_ == Button::CLOSE);
  bool hover_close = (hover_wid_ == wid && hover_btn_ == Button::CLOSE);
  bool press_min = (pressed_wid_ == wid && pressed_btn_ == Button::MINIMIZE && hover_wid_ == wid && hover_btn_ == Button::MINIMIZE);
  bool hover_min = (hover_wid_ == wid && hover_btn_ == Button::MINIMIZE);
  bool press_max = (pressed_wid_ == wid && pressed_btn_ == Button::MAXIMIZE && hover_wid_ == wid && hover_btn_ == Button::MAXIMIZE);
  bool hover_max = (hover_wid_ == wid && hover_btn_ == Button::MAXIMIZE);

  draw::DrawAssetImage(cr, ControlSvgAsset("close", active, hover_close, press_close), 8, 5, 18, 18);
  draw::DrawAssetImage(cr, ControlSvgAsset("minimize", active, hover_min, press_min), 30, 5, 18, 18);
  draw::DrawAssetImage(cr, ControlSvgAsset("maximize", active, hover_max, press_max), 52, 5, 18, 18);

  std::string title = wm_.GetWindowName(wid);
  if (title.empty())
    title = "Application";
  int text_x = 80;
  int text_w = std::max(40, w - text_x - 16);
  nux::Color title_col = active ? nux::Color(0.93f, 0.92f, 0.90f, 1.0f)
                                : nux::Color(0.62f, 0.61f, 0.59f, 1.0f);
  draw::DrawText(cr, title, text_x, 5, text_w, h - 8, "Ubuntu Bold 10", title_col, PANGO_ALIGN_LEFT, true);

  cairo_destroy(cr);
  cairo_surface_flush(surf);

  int stride = cairo_image_surface_get_stride(surf);
  unsigned char const* data = cairo_image_surface_get_data(surf);
  uw_window_set_titlebar_pixels(handle, 0, 0, w, h, stride, data);
  cairo_surface_destroy(surf);
}

WindowDecorator::Button WindowDecorator::HitTestTitlebarButton(nux::Geometry const& geo, int lx, int ly) const
{
  if (ButtonRect(geo, Button::CLOSE).IsInside(nux::Point(lx, ly)))
    return Button::CLOSE;
  if (ButtonRect(geo, Button::MINIMIZE).IsInside(nux::Point(lx, ly)))
    return Button::MINIMIZE;
  if (ButtonRect(geo, Button::MAXIMIZE).IsInside(nux::Point(lx, ly)))
    return Button::MAXIMIZE;
  return Button::NONE;
}

std::uint32_t WindowDecorator::ComputeResizeEdges(nux::Geometry const& geo, int lx, int ly, bool has_ssd) const
{
  std::uint32_t edges = 0;
  int const top_band = has_ssd ? 4 : kResizeGrabPx;
  if (ly >= geo.y - kResizeGrabPx && ly <= geo.y + top_band)
    edges |= UW_EDGE_TOP;
  else if (ly >= geo.y + geo.height - kResizeGrabPx && ly <= geo.y + geo.height + kResizeGrabPx)
    edges |= UW_EDGE_BOTTOM;

  if (lx >= geo.x - kResizeGrabPx && lx <= geo.x + kResizeGrabPx)
    edges |= UW_EDGE_LEFT;
  else if (lx >= geo.x + geo.width - kResizeGrabPx && lx <= geo.x + geo.width + kResizeGrabPx)
    edges |= UW_EDGE_RIGHT;

  return edges;
}

char const* WindowDecorator::CursorNameForEdges(std::uint32_t edges) const
{
  bool top = (edges & UW_EDGE_TOP) != 0;
  bool bottom = (edges & UW_EDGE_BOTTOM) != 0;
  bool left = (edges & UW_EDGE_LEFT) != 0;
  bool right = (edges & UW_EDGE_RIGHT) != 0;

  if (top && left) return "nw-resize";
  if (top && right) return "ne-resize";
  if (bottom && left) return "sw-resize";
  if (bottom && right) return "se-resize";
  if (left) return "w-resize";
  if (right) return "e-resize";
  if (top) return "n-resize";
  if (bottom) return "s-resize";
  return "default";
}

bool WindowDecorator::HitTest(int lx, int ly,
                              Window& out_wid,
                              Button& out_btn,
                              std::uint32_t& out_edges,
                              bool& out_in_titlebar) const
{
  out_wid = 0;
  out_btn = Button::NONE;
  out_edges = 0;
  out_in_titlebar = false;

  uw_window_t* scene_hit = uw_compositor_window_at(comp_, static_cast<double>(lx), static_cast<double>(ly));
  Window scene_wid = scene_hit ? uw_window_id(scene_hit) : 0;

  // Scan top-to-bottom so resize border halo around topmost matching window takes priority
  auto stack = wm_.GetWindowsInStackingOrder();
  for (auto it = stack.rbegin(); it != stack.rend(); ++it)
  {
    Window wid = *it;
    uw_window_t* h = wm_.LookupHandle(wid);
    if (!h || !uw_window_is_mapped(h) || uw_window_is_minimized(h))
      continue;
    if (uw_window_is_maximized(h) || uw_window_is_fullscreen(h))
      continue;

    nux::Geometry geo = wm_.GetWindowGeometry(wid);
    if (geo.IsNull())
      continue;

    nux::Geometry outer(geo.x - kResizeGrabPx, geo.y - kResizeGrabPx,
                        geo.width + 2 * kResizeGrabPx, geo.height + 2 * kResizeGrabPx);
    if (!outer.IsInside(nux::Point(lx, ly)))
      continue;

    // If a higher window covers the interior at (lx, ly), respect stacking
    if (scene_wid != 0 && scene_wid != wid && geo.IsInside(nux::Point(lx, ly)))
      continue;

    bool has_ssd = uw_window_has_ssd(h);
    if (has_ssd && geo.IsInside(nux::Point(lx, ly)) && ly < geo.y + kTitlebarHeight)
    {
      Button btn = HitTestTitlebarButton(geo, lx, ly);
      if (btn != Button::NONE)
      {
        out_wid = wid;
        out_in_titlebar = true;
        out_btn = btn;
        return true;
      }
    }

    std::uint32_t edges = ComputeResizeEdges(geo, lx, ly, has_ssd);
    if (edges != 0)
    {
      out_wid = wid;
      out_edges = edges;
      return true;
    }

    if (has_ssd && geo.IsInside(nux::Point(lx, ly)) && ly < geo.y + kTitlebarHeight)
    {
      out_wid = wid;
      out_in_titlebar = true;
      out_btn = HitTestTitlebarButton(geo, lx, ly);
      return true;
    }
  }
  return false;
}

void WindowDecorator::BeginMove(Window wid, double lx, double ly)
{
  if (wid == 0)
    return;
  mode_ = Mode::DRAG_MOVE;
  active_wid_ = wid;
  grid_.BeginWindowDrag(wid, static_cast<int>(std::lround(lx)), static_cast<int>(std::lround(ly)));
}

void WindowDecorator::BeginResize(Window wid, std::uint32_t edges, double lx, double ly)
{
  if (wid == 0 || edges == 0)
    return;
  if (wm_.IsWindowMaximized(wid))
    return;
  mode_ = Mode::DRAG_RESIZE;
  active_wid_ = wid;
  resize_edges_ = edges;
  resize_start_x_ = static_cast<int>(std::lround(lx));
  resize_start_y_ = static_cast<int>(std::lround(ly));
  resize_orig_geo_ = wm_.GetWindowGeometry(wid);
  char const* cname = CursorNameForEdges(edges);
  current_cursor_ = cname;
  uw_set_cursor_name(comp_, cname);
}

bool WindowDecorator::HandlePointerMotion(double lx, double ly)
{
  int ix = static_cast<int>(std::lround(lx));
  int iy = static_cast<int>(std::lround(ly));

  if (mode_ == Mode::DRAG_MOVE)
  {
    grid_.UpdateWindowDrag(ix, iy);
    return true;
  }

  if (mode_ == Mode::DRAG_RESIZE)
  {
    int dx = ix - resize_start_x_;
    int dy = iy - resize_start_y_;
    nux::Geometry g = resize_orig_geo_;
    nux::Geometry wa = wm_.GetWorkAreaGeometry(active_wid_);
    constexpr int kMinW = 240;
    constexpr int kMinH = 160;

    if (resize_edges_ & UW_EDGE_RIGHT)
      g.width = std::max(kMinW, resize_orig_geo_.width + dx);
    if (resize_edges_ & UW_EDGE_BOTTOM)
      g.height = std::max(kMinH, resize_orig_geo_.height + dy);
    if (resize_edges_ & UW_EDGE_LEFT)
    {
      int nw = std::max(kMinW, resize_orig_geo_.width - dx);
      g.x = resize_orig_geo_.x + (resize_orig_geo_.width - nw);
      g.width = nw;
    }
    if (resize_edges_ & UW_EDGE_TOP)
    {
      int nh = std::max(kMinH, resize_orig_geo_.height - dy);
      int ny = resize_orig_geo_.y + (resize_orig_geo_.height - nh);
      if (ny < wa.y)
      {
        nh -= (wa.y - ny);
        ny = wa.y;
        nh = std::max(kMinH, nh);
      }
      g.y = ny;
      g.height = nh;
    }

    wm_.MoveResizeWindow(active_wid_, g);
    UpdateWindow(active_wid_);
    return true;
  }

  Window hit_wid = 0;
  Button hit_btn = Button::NONE;
  std::uint32_t edges = 0;
  bool in_tb = false;
  HitTest(ix, iy, hit_wid, hit_btn, edges, in_tb);

  if (mode_ == Mode::BUTTON_PRESS)
  {
    Window prev_hw = hover_wid_;
    Button prev_hb = hover_btn_;
    hover_wid_ = hit_wid;
    hover_btn_ = hit_btn;
    if (prev_hw != hover_wid_ || prev_hb != hover_btn_)
      UpdateWindow(pressed_wid_);
    return true;
  }

  char const* target_cursor = edges != 0 ? CursorNameForEdges(edges) : "default";
  if (current_cursor_ != target_cursor)
  {
    current_cursor_ = target_cursor;
    uw_set_cursor_name(comp_, target_cursor);
  }

  if (hover_wid_ != hit_wid || hover_btn_ != hit_btn)
  {
    Window prev = hover_wid_;
    hover_wid_ = hit_wid;
    hover_btn_ = hit_btn;
    if (prev != 0 && prev != hover_wid_)
      UpdateWindow(prev);
    if (hover_wid_ != 0)
      UpdateWindow(hover_wid_);
  }

  return false;
}

bool WindowDecorator::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed, std::uint32_t time_ms)
{
  int ix = static_cast<int>(std::lround(lx));
  int iy = static_cast<int>(std::lround(ly));

  if (!pressed)
  {
    if (mode_ == Mode::DRAG_MOVE)
    {
      grid_.EndWindowDrag();
      mode_ = Mode::NONE;
      active_wid_ = 0;
      return true;
    }
    if (mode_ == Mode::DRAG_RESIZE)
    {
      mode_ = Mode::NONE;
      active_wid_ = 0;
      current_cursor_ = "default";
      uw_set_cursor_name(comp_, "default");
      return true;
    }
    if (mode_ == Mode::BUTTON_PRESS)
    {
      Window wid = pressed_wid_;
      Button pbtn = pressed_btn_;
      mode_ = Mode::NONE;
      pressed_wid_ = 0;
      pressed_btn_ = Button::NONE;

      Window hit_wid = 0;
      Button hit_btn = Button::NONE;
      std::uint32_t edges = 0;
      bool in_tb = false;
      HitTest(ix, iy, hit_wid, hit_btn, edges, in_tb);

      if (hit_wid == wid && hit_btn == pbtn)
      {
        if (pbtn == Button::CLOSE)
          wm_.Close(wid);
        else if (pbtn == Button::MINIMIZE)
          wm_.Minimize(wid);
        else if (pbtn == Button::MAXIMIZE)
        {
          if (wm_.IsWindowMaximized(wid))
            wm_.Restore(wid);
          else
            wm_.Maximize(wid);
        }
      }
      if (wm_.LookupHandle(wid))
        UpdateWindow(wid);
      return true;
    }
    return false;
  }

  // Alt+Left Move / Alt+Right Resize anywhere inside window
  std::uint32_t mods = uw_compositor_get_keyboard_modifiers(comp_);
  if (mods & UW_MOD_ALT)
  {
    uw_window_t* h = uw_compositor_window_at(comp_, lx, ly);
    if (h && !uw_window_is_fullscreen(h))
    {
      Window wid = uw_window_id(h);
      wm_.Activate(wid);
      if (button == kBtnLeft)
      {
        BeginMove(wid, lx, ly);
        return true;
      }
      if (button == kBtnRight)
      {
        nux::Geometry geo = wm_.GetWindowGeometry(wid);
        std::uint32_t edges = 0;
        edges |= (ix < geo.x + geo.width / 2) ? UW_EDGE_LEFT : UW_EDGE_RIGHT;
        edges |= (iy < geo.y + geo.height / 2) ? UW_EDGE_TOP : UW_EDGE_BOTTOM;
        BeginResize(wid, edges, lx, ly);
        return true;
      }
    }
  }

  if (button != kBtnLeft)
    return false;

  Window wid = 0;
  Button btn = Button::NONE;
  std::uint32_t edges = 0;
  bool in_tb = false;
  if (!HitTest(ix, iy, wid, btn, edges, in_tb) || wid == 0)
    return false;

  wm_.Activate(wid);

  if (btn != Button::NONE)
  {
    mode_ = Mode::BUTTON_PRESS;
    pressed_wid_ = wid;
    pressed_btn_ = btn;
    hover_wid_ = wid;
    hover_btn_ = btn;
    UpdateWindow(wid);
    return true;
  }

  if (edges != 0)
  {
    BeginResize(wid, edges, lx, ly);
    return true;
  }

  if (in_tb)
  {
    bool is_dbl = (wid == last_click_wid_) &&
                  (time_ms >= last_click_ms_ && (time_ms - last_click_ms_) < 350) &&
                  (std::hypot(lx - last_click_x_, ly - last_click_y_) < 8.0);
    if (is_dbl)
    {
      last_click_ms_ = 0;
      last_click_wid_ = 0;
      if (wm_.IsWindowMaximized(wid))
        wm_.Restore(wid);
      else
        wm_.Maximize(wid);
      return true;
    }

    last_click_ms_ = time_ms;
    last_click_wid_ = wid;
    last_click_x_ = lx;
    last_click_y_ = ly;
    BeginMove(wid, lx, ly);
    return true;
  }

  return false;
}

} // namespace shell
} // namespace unity
