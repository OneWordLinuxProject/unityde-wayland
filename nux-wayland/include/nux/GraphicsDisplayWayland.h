#pragma once

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <functional>
#include <memory>
#include <string>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <xkbcommon/xkbcommon.h>

#include "Events.h"
#include "Geometry.h"
#include "GraphicsEngine.h"

struct xdg_wm_base;
struct xdg_surface;
struct xdg_toplevel;

namespace nux
{

class GraphicsDisplayWayland
{
public:
  using EventCallback = std::function<void(Event const&)>;
  using RenderCallback = std::function<void(GraphicsEngine&)>;

  GraphicsDisplayWayland();
  ~GraphicsDisplayWayland();

  GraphicsDisplayWayland(GraphicsDisplayWayland const&) = delete;
  GraphicsDisplayWayland& operator=(GraphicsDisplayWayland const&) = delete;

  // Standalone Wayland client window (EGL_PLATFORM_WAYLAND_KHR + GLES2)
  bool CreateWaylandWindow(std::string const& title,
                           int width,
                           int height,
                           std::string* error_out = nullptr);

  // Embedded compositor mode (for Module 2 wlroots compositor integration)
  bool CreateFromCompositorContext(EGLDisplay egl_display,
                                   EGLContext egl_context,
                                   int width,
                                   int height,
                                   std::string* error_out = nullptr);

  void Destroy();

  void SetEventCallback(EventCallback cb) { event_cb_ = std::move(cb); }
  void SetRenderCallback(RenderCallback cb) { render_cb_ = std::move(cb); }

  bool MakeCurrent();
  void SwapBuffers();
  void RequestRedraw();

  // Runs Wayland event + vsync frame loop until Stop() or max_frames > 0 reached.
  int RunMainLoop(int max_frames = 0);
  void Stop() { running_ = false; }

  // Feed compositor-side events directly when running in embedded mode.
  void InjectEvent(Event const& evt);

  GraphicsEngine& GetGraphicsEngine() { return gfx_engine_; }
  Size GetSize() const { return size_; }
  bool IsEmbedded() const { return embedded_mode_; }
  bool HasKeyboard() const { return wl_keyboard_ != nullptr; }
  bool HasPointer() const { return wl_pointer_ != nullptr; }

  std::string GetGLVendor() const;
  std::string GetGLRenderer() const;
  std::string GetGLVersion() const;
  std::string GetEGLVendor() const;

  // Wayland protocol callback handlers (called by C listener trampolines)
  void HandleRegistryGlobal(wl_registry* reg, uint32_t name, char const* iface, uint32_t version);
  void HandleRegistryRemove(uint32_t name);
  void HandleSeatCapabilities(uint32_t caps);
  void HandleXdgSurfaceConfigure(uint32_t serial);
  void HandleXdgToplevelConfigure(int32_t width, int32_t height);
  void HandleXdgToplevelClose();
  void HandleFrameDone();

  void HandlePointerEnter(wl_fixed_t sx, wl_fixed_t sy);
  void HandlePointerLeave();
  void HandlePointerMotion(uint32_t time, wl_fixed_t sx, wl_fixed_t sy);
  void HandlePointerButton(uint32_t time, uint32_t button, uint32_t state);
  void HandlePointerAxis(uint32_t time, uint32_t axis, wl_fixed_t value);

  void HandleKeyboardKeymap(uint32_t format, int32_t fd, uint32_t size);
  void HandleKeyboardEnter();
  void HandleKeyboardLeave();
  void HandleKeyboardKey(uint32_t time, uint32_t key, uint32_t state);
  void HandleKeyboardModifiers(uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);

  void HandleTouchDown(uint32_t time, int32_t id, wl_fixed_t x, wl_fixed_t y);
  void HandleTouchUp(uint32_t time, int32_t id);
  void HandleTouchMotion(uint32_t time, int32_t id, wl_fixed_t x, wl_fixed_t y);

private:
  bool InitEGLWayland(std::string* error_out);
  void UpdateModifiersFromXkb();
  void EmitEvent(Event const& evt);
  void RenderFrame();

  wl_display* wl_display_ = nullptr;
  wl_registry* wl_registry_ = nullptr;
  wl_compositor* wl_compositor_ = nullptr;
  xdg_wm_base* xdg_wm_base_ = nullptr;
  wl_seat* wl_seat_ = nullptr;
  wl_pointer* wl_pointer_ = nullptr;
  wl_keyboard* wl_keyboard_ = nullptr;
  wl_touch* wl_touch_ = nullptr;

  wl_surface* wl_surface_ = nullptr;
  xdg_surface* xdg_surface_ = nullptr;
  xdg_toplevel* xdg_toplevel_ = nullptr;
  wl_egl_window* wl_egl_window_ = nullptr;
  wl_callback* frame_callback_ = nullptr;

  xkb_context* xkb_ctx_ = nullptr;
  xkb_keymap* xkb_keymap_ = nullptr;
  xkb_state* xkb_state_ = nullptr;

  EGLDisplay egl_display_ = EGL_NO_DISPLAY;
  EGLConfig egl_config_ = nullptr;
  EGLContext egl_context_ = EGL_NO_CONTEXT;
  EGLSurface egl_surface_ = EGL_NO_SURFACE;

  GraphicsEngine gfx_engine_;
  Event current_event_;
  Size size_{960, 600};
  int pending_width_ = 0;
  int pending_height_ = 0;
  bool configured_ = false;
  bool needs_redraw_ = true;
  bool running_ = false;
  bool embedded_mode_ = false;

  int last_pointer_x_ = 0;
  int last_pointer_y_ = 0;
  std::uint32_t pointer_buttons_ = 0;
  std::uint32_t active_modifiers_ = NUX_MOD_NONE;
  int frames_rendered_ = 0;

  EventCallback event_cb_;
  RenderCallback render_cb_;
};

} // namespace nux
