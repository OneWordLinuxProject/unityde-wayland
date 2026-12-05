#include "nux/GraphicsDisplayWayland.h"
#include "nux/Animation.h"
#include "xdg-shell-client-protocol.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>

namespace nux
{
namespace
{

GraphicsDisplayWayland* AsSelf(void* data)
{
  return static_cast<GraphicsDisplayWayland*>(data);
}

void RegistryGlobal(void* data, wl_registry* reg, uint32_t name,
                    char const* iface, uint32_t version)
{
  AsSelf(data)->HandleRegistryGlobal(reg, name, iface, version);
}

void RegistryRemove(void* data, wl_registry*, uint32_t name)
{
  AsSelf(data)->HandleRegistryRemove(name);
}

constexpr wl_registry_listener kRegistryListener = {
  .global = RegistryGlobal,
  .global_remove = RegistryRemove,
};

void XdgWmBasePing(void*, xdg_wm_base* wm_base, uint32_t serial)
{
  xdg_wm_base_pong(wm_base, serial);
}

constexpr xdg_wm_base_listener kXdgWmBaseListener = {
  .ping = XdgWmBasePing,
};

void XdgSurfaceConfigure(void* data, xdg_surface* surface, uint32_t serial)
{
  xdg_surface_ack_configure(surface, serial);
  AsSelf(data)->HandleXdgSurfaceConfigure(serial);
}

constexpr xdg_surface_listener kXdgSurfaceListener = {
  .configure = XdgSurfaceConfigure,
};

void XdgToplevelConfigure(void* data, xdg_toplevel*, int32_t width,
                          int32_t height, wl_array*)
{
  AsSelf(data)->HandleXdgToplevelConfigure(width, height);
}

void XdgToplevelClose(void* data, xdg_toplevel*)
{
  AsSelf(data)->HandleXdgToplevelClose();
}

void XdgToplevelConfigureBounds(void*, xdg_toplevel*, int32_t, int32_t) {}
void XdgToplevelWmCapabilities(void*, xdg_toplevel*, wl_array*) {}

constexpr xdg_toplevel_listener kXdgToplevelListener = {
  .configure = XdgToplevelConfigure,
  .close = XdgToplevelClose,
  .configure_bounds = XdgToplevelConfigureBounds,
  .wm_capabilities = XdgToplevelWmCapabilities,
};

void PointerEnter(void* data, wl_pointer*, uint32_t, wl_surface*,
                  wl_fixed_t sx, wl_fixed_t sy)
{
  AsSelf(data)->HandlePointerEnter(sx, sy);
}

void PointerLeave(void* data, wl_pointer*, uint32_t, wl_surface*)
{
  AsSelf(data)->HandlePointerLeave();
}

void PointerMotion(void* data, wl_pointer*, uint32_t time,
                   wl_fixed_t sx, wl_fixed_t sy)
{
  AsSelf(data)->HandlePointerMotion(time, sx, sy);
}

void PointerButton(void* data, wl_pointer*, uint32_t, uint32_t time,
                   uint32_t button, uint32_t state)
{
  AsSelf(data)->HandlePointerButton(time, button, state);
}

void PointerAxis(void* data, wl_pointer*, uint32_t time,
                 uint32_t axis, wl_fixed_t value)
{
  AsSelf(data)->HandlePointerAxis(time, axis, value);
}

void PointerFrame(void*, wl_pointer*) {}
void PointerAxisSource(void*, wl_pointer*, uint32_t) {}
void PointerAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {}
void PointerAxisDiscrete(void*, wl_pointer*, uint32_t, int32_t) {}

constexpr wl_pointer_listener kPointerListener = {
  .enter = PointerEnter,
  .leave = PointerLeave,
  .motion = PointerMotion,
  .button = PointerButton,
  .axis = PointerAxis,
  .frame = PointerFrame,
  .axis_source = PointerAxisSource,
  .axis_stop = PointerAxisStop,
  .axis_discrete = PointerAxisDiscrete,
  .axis_value120 = nullptr,
  .axis_relative_direction = nullptr,
#ifdef WL_POINTER_WARP_SINCE_VERSION
  .warp = nullptr,
#endif
};

void KeyboardKeymap(void* data, wl_keyboard*, uint32_t format,
                    int32_t fd, uint32_t size)
{
  AsSelf(data)->HandleKeyboardKeymap(format, fd, size);
}

void KeyboardEnter(void* data, wl_keyboard*, uint32_t, wl_surface*, wl_array*)
{
  AsSelf(data)->HandleKeyboardEnter();
}

void KeyboardLeave(void* data, wl_keyboard*, uint32_t, wl_surface*)
{
  AsSelf(data)->HandleKeyboardLeave();
}

void KeyboardKey(void* data, wl_keyboard*, uint32_t, uint32_t time,
                 uint32_t key, uint32_t state)
{
  AsSelf(data)->HandleKeyboardKey(time, key, state);
}

void KeyboardModifiers(void* data, wl_keyboard*, uint32_t,
                       uint32_t depressed, uint32_t latched,
                       uint32_t locked, uint32_t group)
{
  AsSelf(data)->HandleKeyboardModifiers(depressed, latched, locked, group);
}

void KeyboardRepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {}

constexpr wl_keyboard_listener kKeyboardListener = {
  .keymap = KeyboardKeymap,
  .enter = KeyboardEnter,
  .leave = KeyboardLeave,
  .key = KeyboardKey,
  .modifiers = KeyboardModifiers,
  .repeat_info = KeyboardRepeatInfo,
};

void TouchDown(void* data, wl_touch*, uint32_t, uint32_t time,
               wl_surface*, int32_t id, wl_fixed_t x, wl_fixed_t y)
{
  AsSelf(data)->HandleTouchDown(time, id, x, y);
}

void TouchUp(void* data, wl_touch*, uint32_t, uint32_t time, int32_t id)
{
  AsSelf(data)->HandleTouchUp(time, id);
}

void TouchMotion(void* data, wl_touch*, uint32_t time, int32_t id,
                 wl_fixed_t x, wl_fixed_t y)
{
  AsSelf(data)->HandleTouchMotion(time, id, x, y);
}

void TouchFrame(void*, wl_touch*) {}
void TouchCancel(void*, wl_touch*) {}

constexpr wl_touch_listener kTouchListener = {
  .down = TouchDown,
  .up = TouchUp,
  .motion = TouchMotion,
  .frame = TouchFrame,
  .cancel = TouchCancel,
  .shape = nullptr,
  .orientation = nullptr,
};

void SeatCapabilities(void* data, wl_seat*, uint32_t caps)
{
  AsSelf(data)->HandleSeatCapabilities(caps);
}

void SeatName(void*, wl_seat*, char const*) {}

constexpr wl_seat_listener kSeatListener = {
  .capabilities = SeatCapabilities,
  .name = SeatName,
};

void FrameCallbackDone(void* data, wl_callback* cb, uint32_t)
{
  wl_callback_destroy(cb);
  AsSelf(data)->HandleFrameDone();
}

constexpr wl_callback_listener kFrameListener = {
  .done = FrameCallbackDone,
};

MouseButton MapEvdevButton(uint32_t button)
{
  switch (button)
  {
    case BTN_LEFT:   return MOUSE_BUTTON1;
    case BTN_MIDDLE: return MOUSE_BUTTON2;
    case BTN_RIGHT:  return MOUSE_BUTTON3;
    case BTN_SIDE:   return MOUSE_BUTTON4;
    case BTN_EXTRA:  return MOUSE_BUTTON5;
    default:         return MOUSE_BUTTON_INVALID;
  }
}

} // namespace

GraphicsDisplayWayland::GraphicsDisplayWayland() = default;

GraphicsDisplayWayland::~GraphicsDisplayWayland()
{
  Destroy();
}

bool GraphicsDisplayWayland::CreateWaylandWindow(std::string const& title,
                                                 int width,
                                                 int height,
                                                 std::string* error_out)
{
  Destroy();
  embedded_mode_ = false;
  size_ = Size(width > 0 ? width : 960, height > 0 ? height : 600);

  xkb_ctx_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (!xkb_ctx_)
  {
    if (error_out)
      *error_out = "xkb_context_new failed";
    return false;
  }

  wl_display_ = wl_display_connect(nullptr);
  if (!wl_display_)
  {
    if (error_out)
      *error_out = "wl_display_connect failed (is WAYLAND_DISPLAY set?)";
    Destroy();
    return false;
  }

  wl_registry_ = wl_display_get_registry(wl_display_);
  wl_registry_add_listener(wl_registry_, &kRegistryListener, this);
  wl_display_roundtrip(wl_display_);

  if (!wl_compositor_ || !xdg_wm_base_)
  {
    if (error_out)
      *error_out = "Missing required Wayland globals (wl_compositor or xdg_wm_base)";
    Destroy();
    return false;
  }

  // Second roundtrip for seat capabilities & keymap
  wl_display_roundtrip(wl_display_);

  wl_surface_ = wl_compositor_create_surface(wl_compositor_);
  xdg_surface_ = xdg_wm_base_get_xdg_surface(xdg_wm_base_, wl_surface_);
  xdg_surface_add_listener(xdg_surface_, &kXdgSurfaceListener, this);

  xdg_toplevel_ = xdg_surface_get_toplevel(xdg_surface_);
  xdg_toplevel_add_listener(xdg_toplevel_, &kXdgToplevelListener, this);
  xdg_toplevel_set_title(xdg_toplevel_, title.c_str());
  xdg_toplevel_set_app_id(xdg_toplevel_, "org.unity7.wayland.nux");

  wl_surface_commit(wl_surface_);

  // Wait for initial xdg_surface.configure before creating EGL surface
  while (!configured_)
  {
    if (wl_display_dispatch(wl_display_) < 0)
    {
      if (error_out)
        *error_out = "wl_display_dispatch failed waiting for configure";
      Destroy();
      return false;
    }
  }

  if (!InitEGLWayland(error_out))
  {
    Destroy();
    return false;
  }

  if (!gfx_engine_.Initialize(size_.width, size_.height, error_out))
  {
    Destroy();
    return false;
  }

  needs_redraw_ = true;
  return true;
}

bool GraphicsDisplayWayland::CreateFromCompositorContext(EGLDisplay egl_display,
                                                         EGLContext egl_context,
                                                         int width,
                                                         int height,
                                                         std::string* error_out)
{
  Destroy();
  embedded_mode_ = true;
  egl_display_ = egl_display;
  egl_context_ = egl_context;
  size_ = Size(width > 0 ? width : 1, height > 0 ? height : 1);

  if (egl_display_ == EGL_NO_DISPLAY || egl_context_ == EGL_NO_CONTEXT)
  {
    if (error_out)
      *error_out = "Invalid compositor EGLDisplay or EGLContext";
    return false;
  }

  EGLDisplay prev_dpy = eglGetCurrentDisplay();
  EGLSurface prev_draw = eglGetCurrentSurface(EGL_DRAW);
  EGLSurface prev_read = eglGetCurrentSurface(EGL_READ);
  EGLContext prev_ctx = eglGetCurrentContext();

  if (!eglMakeCurrent(egl_display_, EGL_NO_SURFACE, EGL_NO_SURFACE, egl_context_))
  {
    if (error_out)
      *error_out = "eglMakeCurrent(surfaceless) failed for compositor context";
    return false;
  }

  bool ok = gfx_engine_.Initialize(size_.width, size_.height, error_out);

  if (prev_dpy != EGL_NO_DISPLAY && prev_ctx != EGL_NO_CONTEXT)
    eglMakeCurrent(prev_dpy, prev_draw, prev_read, prev_ctx);
  else
    eglMakeCurrent(egl_display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

  return ok;
}

bool GraphicsDisplayWayland::InitEGLWayland(std::string* error_out)
{
  auto get_platform_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
    eglGetProcAddress("eglGetPlatformDisplayEXT"));

  if (get_platform_display)
    egl_display_ = get_platform_display(EGL_PLATFORM_WAYLAND_KHR, wl_display_, nullptr);
  else
    egl_display_ = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(wl_display_));

  if (egl_display_ == EGL_NO_DISPLAY)
  {
    if (error_out)
      *error_out = "eglGetPlatformDisplayEXT(EGL_PLATFORM_WAYLAND_KHR) failed";
    return false;
  }

  EGLint major = 0, minor = 0;
  if (!eglInitialize(egl_display_, &major, &minor))
  {
    if (error_out)
      *error_out = "eglInitialize failed";
    return false;
  }

  if (!eglBindAPI(EGL_OPENGL_ES_API))
  {
    if (error_out)
      *error_out = "eglBindAPI(EGL_OPENGL_ES_API) failed";
    return false;
  }

  constexpr EGLint kConfigAttribs[] = {
    EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
    EGL_RED_SIZE,        8,
    EGL_GREEN_SIZE,      8,
    EGL_BLUE_SIZE,       8,
    EGL_ALPHA_SIZE,      8,
    EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
    EGL_NONE
  };

  EGLint num_configs = 0;
  if (!eglChooseConfig(egl_display_, kConfigAttribs, &egl_config_, 1, &num_configs) ||
      num_configs < 1)
  {
    if (error_out)
      *error_out = "eglChooseConfig(GLES2) failed";
    return false;
  }

  constexpr EGLint kCtxAttribs[] = {
    EGL_CONTEXT_CLIENT_VERSION, 2,
    EGL_NONE
  };

  egl_context_ = eglCreateContext(egl_display_, egl_config_, EGL_NO_CONTEXT, kCtxAttribs);
  if (egl_context_ == EGL_NO_CONTEXT)
  {
    if (error_out)
      *error_out = "eglCreateContext(GLES2) failed";
    return false;
  }

  wl_egl_window_ = wl_egl_window_create(wl_surface_, size_.width, size_.height);
  if (!wl_egl_window_)
  {
    if (error_out)
      *error_out = "wl_egl_window_create failed";
    return false;
  }

  egl_surface_ = eglCreateWindowSurface(
    egl_display_, egl_config_,
    reinterpret_cast<EGLNativeWindowType>(wl_egl_window_), nullptr);
  if (egl_surface_ == EGL_NO_SURFACE)
  {
    if (error_out)
      *error_out = "eglCreateWindowSurface failed";
    return false;
  }

  if (!MakeCurrent())
  {
    if (error_out)
      *error_out = "eglMakeCurrent failed";
    return false;
  }

  eglSwapInterval(egl_display_, 1);
  return true;
}

void GraphicsDisplayWayland::Destroy()
{
  running_ = false;
  gfx_engine_.Shutdown();

  if (frame_callback_)
  {
    wl_callback_destroy(frame_callback_);
    frame_callback_ = nullptr;
  }

  if (!embedded_mode_)
  {
    if (egl_display_ != EGL_NO_DISPLAY)
    {
      eglMakeCurrent(egl_display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (egl_surface_ != EGL_NO_SURFACE)
        eglDestroySurface(egl_display_, egl_surface_);
      if (egl_context_ != EGL_NO_CONTEXT)
        eglDestroyContext(egl_display_, egl_context_);
      eglTerminate(egl_display_);
    }
    if (wl_egl_window_)
      wl_egl_window_destroy(wl_egl_window_);
    if (xdg_toplevel_)
      xdg_toplevel_destroy(xdg_toplevel_);
    if (xdg_surface_)
      xdg_surface_destroy(xdg_surface_);
    if (wl_surface_)
      wl_surface_destroy(wl_surface_);
    if (wl_touch_)
      wl_touch_destroy(wl_touch_);
    if (wl_keyboard_)
      wl_keyboard_destroy(wl_keyboard_);
    if (wl_pointer_)
      wl_pointer_destroy(wl_pointer_);
    if (wl_seat_)
      wl_seat_destroy(wl_seat_);
    if (xdg_wm_base_)
      xdg_wm_base_destroy(xdg_wm_base_);
    if (wl_compositor_)
      wl_compositor_destroy(wl_compositor_);
    if (wl_registry_)
      wl_registry_destroy(wl_registry_);
    if (wl_display_)
      wl_display_disconnect(wl_display_);
  }

  egl_display_ = EGL_NO_DISPLAY;
  egl_context_ = EGL_NO_CONTEXT;
  egl_surface_ = EGL_NO_SURFACE;
  wl_egl_window_ = nullptr;
  xdg_toplevel_ = nullptr;
  xdg_surface_ = nullptr;
  wl_surface_ = nullptr;
  wl_touch_ = nullptr;
  wl_keyboard_ = nullptr;
  wl_pointer_ = nullptr;
  wl_seat_ = nullptr;
  xdg_wm_base_ = nullptr;
  wl_compositor_ = nullptr;
  wl_registry_ = nullptr;
  wl_display_ = nullptr;

  if (xkb_state_)
  {
    xkb_state_unref(xkb_state_);
    xkb_state_ = nullptr;
  }
  if (xkb_keymap_)
  {
    xkb_keymap_unref(xkb_keymap_);
    xkb_keymap_ = nullptr;
  }
  if (xkb_ctx_)
  {
    xkb_context_unref(xkb_ctx_);
    xkb_ctx_ = nullptr;
  }

  configured_ = false;
  embedded_mode_ = false;
}

bool GraphicsDisplayWayland::MakeCurrent()
{
  if (egl_display_ == EGL_NO_DISPLAY || egl_context_ == EGL_NO_CONTEXT)
    return false;
  if (embedded_mode_)
    return true;
  return eglMakeCurrent(egl_display_, egl_surface_, egl_surface_, egl_context_) == EGL_TRUE;
}

void GraphicsDisplayWayland::SwapBuffers()
{
  if (!embedded_mode_ && egl_display_ != EGL_NO_DISPLAY && egl_surface_ != EGL_NO_SURFACE)
    eglSwapBuffers(egl_display_, egl_surface_);
}

void GraphicsDisplayWayland::RequestRedraw()
{
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::RenderFrame()
{
  if (!MakeCurrent())
    return;

  if (render_cb_)
    render_cb_(gfx_engine_);

  if (!frame_callback_ && wl_surface_)
  {
    frame_callback_ = wl_surface_frame(wl_surface_);
    wl_callback_add_listener(frame_callback_, &kFrameListener, this);
  }

  SwapBuffers();
  ++frames_rendered_;
  needs_redraw_ = false;
}

int GraphicsDisplayWayland::RunMainLoop(int max_frames)
{
  if (!wl_display_)
    return -1;

  running_ = true;
  frames_rendered_ = 0;

  auto last_tick = std::chrono::steady_clock::now();
  RenderFrame();

  int wl_fd = wl_display_get_fd(wl_display_);

  while (running_)
  {
    if (max_frames > 0 && frames_rendered_ >= max_frames)
      break;

    while (wl_display_prepare_read(wl_display_) != 0)
    {
      if (wl_display_dispatch_pending(wl_display_) < 0)
        return -1;
    }

    if (wl_display_flush(wl_display_) < 0)
    {
      wl_display_cancel_read(wl_display_);
      return -1;
    }

    bool has_anims = animation::AnimationController::Instance()->ActiveCount() > 0;
    int timeout_ms = (has_anims || needs_redraw_) ? 16 : 200;

    pollfd pfd{wl_fd, POLLIN, 0};
    int ret = poll(&pfd, 1, timeout_ms);
    if (ret > 0 && (pfd.revents & POLLIN))
    {
      if (wl_display_read_events(wl_display_) < 0)
        return -1;
      if (wl_display_dispatch_pending(wl_display_) < 0)
        return -1;
    }
    else
    {
      wl_display_cancel_read(wl_display_);
    }

    auto now = std::chrono::steady_clock::now();
    int dt_ms = static_cast<int>(
      std::chrono::duration_cast<std::chrono::milliseconds>(now - last_tick).count());
    if (dt_ms > 0)
    {
      last_tick = now;
      if (animation::AnimationController::Instance()->ActiveCount() > 0)
      {
        animation::AnimationController::Instance()->Tick(dt_ms);
        needs_redraw_ = true;
      }
    }

    if (running_ && needs_redraw_ && !frame_callback_)
      RenderFrame();
  }

  return frames_rendered_;
}

void GraphicsDisplayWayland::InjectEvent(Event const& evt)
{
  EmitEvent(evt);
}

void GraphicsDisplayWayland::EmitEvent(Event const& evt)
{
  if (event_cb_)
    event_cb_(evt);
}

void GraphicsDisplayWayland::HandleRegistryGlobal(wl_registry* reg, uint32_t name,
                                                  char const* iface, uint32_t version)
{
  if (std::strcmp(iface, wl_compositor_interface.name) == 0)
  {
    wl_compositor_ = static_cast<wl_compositor*>(
      wl_registry_bind(reg, name, &wl_compositor_interface, std::min(version, 4u)));
  }
  else if (std::strcmp(iface, xdg_wm_base_interface.name) == 0)
  {
    xdg_wm_base_ = static_cast<xdg_wm_base*>(
      wl_registry_bind(reg, name, &xdg_wm_base_interface, std::min(version, 2u)));
    xdg_wm_base_add_listener(xdg_wm_base_, &kXdgWmBaseListener, this);
  }
  else if (std::strcmp(iface, wl_seat_interface.name) == 0)
  {
    wl_seat_ = static_cast<wl_seat*>(
      wl_registry_bind(reg, name, &wl_seat_interface, std::min(version, 5u)));
    wl_seat_add_listener(wl_seat_, &kSeatListener, this);
  }
}

void GraphicsDisplayWayland::HandleRegistryRemove(uint32_t) {}

void GraphicsDisplayWayland::HandleSeatCapabilities(uint32_t caps)
{
  if ((caps & WL_SEAT_CAPABILITY_POINTER) && !wl_pointer_)
  {
    wl_pointer_ = wl_seat_get_pointer(wl_seat_);
    wl_pointer_add_listener(wl_pointer_, &kPointerListener, this);
  }
  else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && wl_pointer_)
  {
    wl_pointer_destroy(wl_pointer_);
    wl_pointer_ = nullptr;
  }

  if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !wl_keyboard_)
  {
    wl_keyboard_ = wl_seat_get_keyboard(wl_seat_);
    wl_keyboard_add_listener(wl_keyboard_, &kKeyboardListener, this);
  }
  else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && wl_keyboard_)
  {
    wl_keyboard_destroy(wl_keyboard_);
    wl_keyboard_ = nullptr;
  }

  if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !wl_touch_)
  {
    wl_touch_ = wl_seat_get_touch(wl_seat_);
    wl_touch_add_listener(wl_touch_, &kTouchListener, this);
  }
  else if (!(caps & WL_SEAT_CAPABILITY_TOUCH) && wl_touch_)
  {
    wl_touch_destroy(wl_touch_);
    wl_touch_ = nullptr;
  }
}

void GraphicsDisplayWayland::HandleXdgSurfaceConfigure(uint32_t)
{
  configured_ = true;
  if (pending_width_ > 0 && pending_height_ > 0 &&
      (pending_width_ != size_.width || pending_height_ != size_.height))
  {
    size_ = Size(pending_width_, pending_height_);
    if (wl_egl_window_)
      wl_egl_window_resize(wl_egl_window_, size_.width, size_.height, 0, 0);
    gfx_engine_.SetViewport(size_.width, size_.height);

    current_event_.Reset();
    current_event_.type = NUX_WINDOW_RESIZE;
    current_event_.width = size_.width;
    current_event_.height = size_.height;
    EmitEvent(current_event_);
    needs_redraw_ = true;
  }
}

void GraphicsDisplayWayland::HandleXdgToplevelConfigure(int32_t width, int32_t height)
{
  if (width > 0 && height > 0)
  {
    pending_width_ = width;
    pending_height_ = height;
  }
}

void GraphicsDisplayWayland::HandleXdgToplevelClose()
{
  current_event_.Reset();
  current_event_.type = NUX_WINDOW_CLOSE;
  EmitEvent(current_event_);
  running_ = false;
}

void GraphicsDisplayWayland::HandleFrameDone()
{
  frame_callback_ = nullptr;
  if (running_ && (needs_redraw_ || animation::AnimationController::Instance()->ActiveCount() > 0))
    RenderFrame();
}

void GraphicsDisplayWayland::HandlePointerEnter(wl_fixed_t sx, wl_fixed_t sy)
{
  last_pointer_x_ = wl_fixed_to_int(sx);
  last_pointer_y_ = wl_fixed_to_int(sy);
  current_event_.Reset();
  current_event_.type = NUX_WINDOW_ENTER;
  current_event_.x = last_pointer_x_;
  current_event_.y = last_pointer_y_;
  current_event_.mouse_buttons_state = pointer_buttons_;
  current_event_.modifiers = active_modifiers_;
  EmitEvent(current_event_);
}

void GraphicsDisplayWayland::HandlePointerLeave()
{
  current_event_.Reset();
  current_event_.type = NUX_WINDOW_LEAVE;
  current_event_.x = last_pointer_x_;
  current_event_.y = last_pointer_y_;
  current_event_.mouse_buttons_state = pointer_buttons_;
  current_event_.modifiers = active_modifiers_;
  EmitEvent(current_event_);
}

void GraphicsDisplayWayland::HandlePointerMotion(uint32_t time, wl_fixed_t sx, wl_fixed_t sy)
{
  int nx = wl_fixed_to_int(sx);
  int ny = wl_fixed_to_int(sy);
  current_event_.Reset();
  current_event_.type = NUX_MOUSE_MOVE;
  current_event_.dx = nx - last_pointer_x_;
  current_event_.dy = ny - last_pointer_y_;
  last_pointer_x_ = nx;
  last_pointer_y_ = ny;
  current_event_.x = nx;
  current_event_.y = ny;
  current_event_.mouse_buttons_state = pointer_buttons_;
  current_event_.modifiers = active_modifiers_;
  current_event_.timestamp_ms = time;
  EmitEvent(current_event_);
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::HandlePointerButton(uint32_t time, uint32_t button, uint32_t state)
{
  MouseButton nux_btn = MapEvdevButton(button);
  bool pressed = (state == WL_POINTER_BUTTON_STATE_PRESSED);
  if (nux_btn != MOUSE_BUTTON_INVALID)
  {
    std::uint32_t mask = 1u << (static_cast<std::uint32_t>(nux_btn) - 1u);
    if (pressed)
      pointer_buttons_ |= mask;
    else
      pointer_buttons_ &= ~mask;
  }

  current_event_.Reset();
  current_event_.type = pressed ? NUX_MOUSE_PRESSED : NUX_MOUSE_RELEASED;
  current_event_.button = nux_btn;
  current_event_.x = last_pointer_x_;
  current_event_.y = last_pointer_y_;
  current_event_.mouse_buttons_state = pointer_buttons_;
  current_event_.modifiers = active_modifiers_;
  current_event_.timestamp_ms = time;
  EmitEvent(current_event_);
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::HandlePointerAxis(uint32_t time, uint32_t, wl_fixed_t value)
{
  double val = wl_fixed_to_double(value);
  current_event_.Reset();
  current_event_.type = NUX_MOUSE_WHEEL;
  current_event_.wheel_delta = static_cast<int>(-val * (NUX_MOUSEWHEEL_DELTA / 10.0));
  current_event_.x = last_pointer_x_;
  current_event_.y = last_pointer_y_;
  current_event_.mouse_buttons_state = pointer_buttons_;
  current_event_.modifiers = active_modifiers_;
  current_event_.timestamp_ms = time;
  EmitEvent(current_event_);
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::HandleKeyboardKeymap(uint32_t format, int32_t fd, uint32_t size)
{
  if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1)
  {
    close(fd);
    return;
  }

  char* map_shm = static_cast<char*>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0));
  close(fd);
  if (map_shm == MAP_FAILED)
    return;

  xkb_keymap* new_keymap = xkb_keymap_new_from_string(
    xkb_ctx_, map_shm, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
  munmap(map_shm, size);

  if (!new_keymap)
    return;

  if (xkb_state_)
    xkb_state_unref(xkb_state_);
  if (xkb_keymap_)
    xkb_keymap_unref(xkb_keymap_);

  xkb_keymap_ = new_keymap;
  xkb_state_ = xkb_state_new(xkb_keymap_);
}

void GraphicsDisplayWayland::HandleKeyboardEnter()
{
  UpdateModifiersFromXkb();
}

void GraphicsDisplayWayland::HandleKeyboardLeave()
{
  active_modifiers_ = NUX_MOD_NONE;
}

void GraphicsDisplayWayland::HandleKeyboardKey(uint32_t time, uint32_t key, uint32_t state)
{
  bool pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED);
  std::uint32_t xkb_keycode = key + 8;

  current_event_.Reset();
  current_event_.type = pressed ? NUX_KEYDOWN : NUX_KEYUP;
  current_event_.keycode = xkb_keycode;
  current_event_.modifiers = active_modifiers_;
  current_event_.timestamp_ms = time;

  if (xkb_state_)
  {
    current_event_.keysym = xkb_state_key_get_one_sym(xkb_state_, xkb_keycode);
    if (pressed)
    {
      char buf[32]{};
      int len = xkb_state_key_get_utf8(xkb_state_, xkb_keycode, buf, sizeof(buf) - 1);
      if (len > 0)
        current_event_.text.assign(buf, static_cast<std::size_t>(len));
    }
  }

  EmitEvent(current_event_);
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::HandleKeyboardModifiers(uint32_t depressed, uint32_t latched,
                                                     uint32_t locked, uint32_t group)
{
  if (xkb_state_)
  {
    xkb_state_update_mask(xkb_state_, depressed, latched, locked, 0, 0, group);
    UpdateModifiersFromXkb();
  }
}

void GraphicsDisplayWayland::UpdateModifiersFromXkb()
{
  if (!xkb_state_)
    return;
  std::uint32_t mods = NUX_MOD_NONE;
  if (xkb_state_mod_name_is_active(xkb_state_, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0)
    mods |= NUX_MOD_SHIFT;
  if (xkb_state_mod_name_is_active(xkb_state_, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0)
    mods |= NUX_MOD_CTRL;
  if (xkb_state_mod_name_is_active(xkb_state_, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0)
    mods |= NUX_MOD_ALT;
  if (xkb_state_mod_name_is_active(xkb_state_, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0)
    mods |= NUX_MOD_SUPER;
  if (xkb_state_mod_name_is_active(xkb_state_, XKB_MOD_NAME_CAPS, XKB_STATE_MODS_EFFECTIVE) > 0)
    mods |= NUX_MOD_CAPS;
  active_modifiers_ = mods;
}

void GraphicsDisplayWayland::HandleTouchDown(uint32_t time, int32_t id,
                                             wl_fixed_t x, wl_fixed_t y)
{
  current_event_.Reset();
  current_event_.type = NUX_TOUCH_DOWN;
  current_event_.touch_id = id;
  current_event_.x = wl_fixed_to_int(x);
  current_event_.y = wl_fixed_to_int(y);
  current_event_.timestamp_ms = time;
  EmitEvent(current_event_);
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::HandleTouchUp(uint32_t time, int32_t id)
{
  current_event_.Reset();
  current_event_.type = NUX_TOUCH_UP;
  current_event_.touch_id = id;
  current_event_.timestamp_ms = time;
  EmitEvent(current_event_);
  needs_redraw_ = true;
}

void GraphicsDisplayWayland::HandleTouchMotion(uint32_t time, int32_t id,
                                               wl_fixed_t x, wl_fixed_t y)
{
  current_event_.Reset();
  current_event_.type = NUX_TOUCH_MOTION;
  current_event_.touch_id = id;
  current_event_.x = wl_fixed_to_int(x);
  current_event_.y = wl_fixed_to_int(y);
  current_event_.timestamp_ms = time;
  EmitEvent(current_event_);
  needs_redraw_ = true;
}

std::string GraphicsDisplayWayland::GetGLVendor() const
{
  auto const* s = reinterpret_cast<char const*>(glGetString(GL_VENDOR));
  return s ? s : "";
}

std::string GraphicsDisplayWayland::GetGLRenderer() const
{
  auto const* s = reinterpret_cast<char const*>(glGetString(GL_RENDERER));
  return s ? s : "";
}

std::string GraphicsDisplayWayland::GetGLVersion() const
{
  auto const* s = reinterpret_cast<char const*>(glGetString(GL_VERSION));
  return s ? s : "";
}

std::string GraphicsDisplayWayland::GetEGLVendor() const
{
  if (egl_display_ == EGL_NO_DISPLAY)
    return "";
  char const* s = eglQueryString(egl_display_, EGL_VENDOR);
  return s ? s : "";
}

} // namespace nux
