#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <sys/mman.h>
#include <poll.h>
#include <unistd.h>
#include <vector>
#include <wayland-client.h>

#include "ext-session-lock-v1-client-protocol.h"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

namespace
{

struct ToplevelInfo
{
  zwlr_foreign_toplevel_handle_v1* handle = nullptr;
  std::string title;
  std::string app_id;
  bool activated = false;
  bool maximized = false;
  bool minimized = false;
  bool done = false;
  bool closed = false;
};

struct ClientState
{
  wl_display* display = nullptr;
  wl_compositor* compositor = nullptr;
  wl_shm* shm = nullptr;
  struct xdg_wm_base* wm_base = nullptr;
  zwlr_foreign_toplevel_manager_v1* ft_mgr = nullptr;
  ext_session_lock_manager_v1* lock_mgr = nullptr;
  zxdg_decoration_manager_v1* deco_mgr = nullptr;

  std::vector<ToplevelInfo*> toplevels;
  bool lock_locked = false;
  bool lock_finished = false;
};

wl_buffer* CreateShmBuffer(wl_shm* shm, int w, int h, uint32_t argb)
{
  int stride = w * 4;
  int size = stride * h;
  int fd = memfd_create("unity-test-shm", MFD_CLOEXEC);
  assert(fd >= 0);
  assert(ftruncate(fd, size) == 0);
  auto* pixels = static_cast<uint32_t*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
  assert(pixels != MAP_FAILED);
  for (int i = 0; i < w * h; ++i)
    pixels[i] = argb;
  munmap(pixels, size);

  wl_shm_pool* pool = wl_shm_create_pool(shm, fd, size);
  wl_buffer* buf = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
  wl_shm_pool_destroy(pool);
  close(fd);
  return buf;
}

void FtTitle(void* data, zwlr_foreign_toplevel_handle_v1*, char const* title)
{
  static_cast<ToplevelInfo*>(data)->title = title ? title : "";
}

void FtAppId(void* data, zwlr_foreign_toplevel_handle_v1*, char const* app_id)
{
  static_cast<ToplevelInfo*>(data)->app_id = app_id ? app_id : "";
}

void FtOutputEnter(void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) {}
void FtOutputLeave(void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) {}

void FtState(void* data, zwlr_foreign_toplevel_handle_v1*, wl_array* state)
{
  auto* info = static_cast<ToplevelInfo*>(data);
  info->activated = false;
  info->maximized = false;
  info->minimized = false;
  auto const* vals = static_cast<uint32_t const*>(state->data);
  std::size_t cnt = state->size / sizeof(uint32_t);
  for (std::size_t i = 0; i < cnt; ++i)
  {
    if (vals[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED) info->activated = true;
    if (vals[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MAXIMIZED) info->maximized = true;
    if (vals[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED) info->minimized = true;
  }
}

void FtDone(void* data, zwlr_foreign_toplevel_handle_v1*)
{
  static_cast<ToplevelInfo*>(data)->done = true;
}

void FtClosed(void* data, zwlr_foreign_toplevel_handle_v1*)
{
  static_cast<ToplevelInfo*>(data)->closed = true;
}

void FtParent(void*, zwlr_foreign_toplevel_handle_v1*, zwlr_foreign_toplevel_handle_v1*) {}

constexpr zwlr_foreign_toplevel_handle_v1_listener kFtHandleListener = {
  .title = FtTitle,
  .app_id = FtAppId,
  .output_enter = FtOutputEnter,
  .output_leave = FtOutputLeave,
  .state = FtState,
  .done = FtDone,
  .closed = FtClosed,
  .parent = FtParent,
};

void FtNewToplevel(void* data, zwlr_foreign_toplevel_manager_v1*, zwlr_foreign_toplevel_handle_v1* handle)
{
  auto* cs = static_cast<ClientState*>(data);
  auto* info = new ToplevelInfo();
  info->handle = handle;
  cs->toplevels.push_back(info);
  zwlr_foreign_toplevel_handle_v1_add_listener(handle, &kFtHandleListener, info);
}

void FtFinished(void*, zwlr_foreign_toplevel_manager_v1*) {}

constexpr zwlr_foreign_toplevel_manager_v1_listener kFtMgrListener = {
  .toplevel = FtNewToplevel,
  .finished = FtFinished,
};

void XdgPing(void*, xdg_wm_base* wm, uint32_t serial) { xdg_wm_base_pong(wm, serial); }
constexpr xdg_wm_base_listener kXdgWmListener = { .ping = XdgPing };

struct WinSurface
{
  ClientState* cs = nullptr;
  uint32_t color = 0xFFDD4814u;
  int32_t pending_w = 0;
  int32_t pending_h = 0;
  int32_t cur_w = 360;
  int32_t cur_h = 240;
  wl_surface* surf = nullptr;
  xdg_surface* xdg_surf = nullptr;
  xdg_toplevel* tl = nullptr;
  wl_buffer* buf = nullptr;
  zxdg_toplevel_decoration_v1* deco = nullptr;
  bool configured = false;
  bool close_requested = false;
};

void XdgSurfConfigure(void* data, xdg_surface* xs, uint32_t serial)
{
  auto* ws = static_cast<WinSurface*>(data);
  xdg_surface_ack_configure(xs, serial);
  ws->configured = true;
  if (ws->cs && ws->cs->shm && ws->surf &&
      ws->pending_w > 0 && ws->pending_h > 0 &&
      (ws->pending_w != ws->cur_w || ws->pending_h != ws->cur_h))
  {
    if (ws->buf)
      wl_buffer_destroy(ws->buf);
    ws->cur_w = ws->pending_w;
    ws->cur_h = ws->pending_h;
    ws->buf = CreateShmBuffer(ws->cs->shm, ws->cur_w, ws->cur_h, ws->color);
    wl_surface_attach(ws->surf, ws->buf, 0, 0);
    wl_surface_damage_buffer(ws->surf, 0, 0, ws->cur_w, ws->cur_h);
    wl_surface_commit(ws->surf);
  }
}
constexpr xdg_surface_listener kXdgSurfListener = { .configure = XdgSurfConfigure };

void XdgTlConfigure(void* data, xdg_toplevel*, int32_t w, int32_t h, wl_array*)
{
  auto* ws = static_cast<WinSurface*>(data);
  if (ws)
  {
    ws->pending_w = w;
    ws->pending_h = h;
  }
}
void XdgTlClose(void* data, xdg_toplevel*)
{
  auto* ws = static_cast<WinSurface*>(data);
  if (ws)
    ws->close_requested = true;
}
void XdgTlBounds(void*, xdg_toplevel*, int32_t, int32_t) {}
void XdgTlCaps(void*, xdg_toplevel*, wl_array*) {}
constexpr xdg_toplevel_listener kXdgTlListener = {
  .configure = XdgTlConfigure,
  .close = XdgTlClose,
  .configure_bounds = XdgTlBounds,
  .wm_capabilities = XdgTlCaps,
};

void LockLocked(void* data, ext_session_lock_v1*)
{
  static_cast<ClientState*>(data)->lock_locked = true;
}
void LockFinished(void* data, ext_session_lock_v1*)
{
  static_cast<ClientState*>(data)->lock_finished = true;
}
constexpr ext_session_lock_v1_listener kLockListener = {
  .locked = LockLocked,
  .finished = LockFinished,
};

void RegGlobal(void* data, wl_registry* reg, uint32_t name, char const* iface, uint32_t)
{
  auto* cs = static_cast<ClientState*>(data);
  if (std::strcmp(iface, wl_compositor_interface.name) == 0)
    cs->compositor = static_cast<wl_compositor*>(wl_registry_bind(reg, name, &wl_compositor_interface, 4));
  else if (std::strcmp(iface, wl_shm_interface.name) == 0)
    cs->shm = static_cast<wl_shm*>(wl_registry_bind(reg, name, &wl_shm_interface, 1));
  else if (std::strcmp(iface, xdg_wm_base_interface.name) == 0)
  {
    cs->wm_base = static_cast<struct xdg_wm_base*>(wl_registry_bind(reg, name, &xdg_wm_base_interface, 2));
    xdg_wm_base_add_listener(cs->wm_base, &kXdgWmListener, cs);
  }
  else if (std::strcmp(iface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0)
  {
    cs->ft_mgr = static_cast<zwlr_foreign_toplevel_manager_v1*>(
      wl_registry_bind(reg, name, &zwlr_foreign_toplevel_manager_v1_interface, 3));
    zwlr_foreign_toplevel_manager_v1_add_listener(cs->ft_mgr, &kFtMgrListener, cs);
  }
  else if (std::strcmp(iface, ext_session_lock_manager_v1_interface.name) == 0)
  {
    cs->lock_mgr = static_cast<ext_session_lock_manager_v1*>(
      wl_registry_bind(reg, name, &ext_session_lock_manager_v1_interface, 1));
  }
  else if (std::strcmp(iface, zxdg_decoration_manager_v1_interface.name) == 0)
  {
    cs->deco_mgr = static_cast<zxdg_decoration_manager_v1*>(
      wl_registry_bind(reg, name, &zxdg_decoration_manager_v1_interface, 1));
  }
}
void RegRemove(void*, wl_registry*, uint32_t) {}
constexpr wl_registry_listener kRegListener = { .global = RegGlobal, .global_remove = RegRemove };

void InitWindow(WinSurface& ws, ClientState& cs, char const* app_id, char const* title, uint32_t color, bool request_ssd = false)
{
  ws.cs = &cs;
  ws.color = color;
  ws.surf = wl_compositor_create_surface(cs.compositor);
  ws.xdg_surf = xdg_wm_base_get_xdg_surface(cs.wm_base, ws.surf);
  xdg_surface_add_listener(ws.xdg_surf, &kXdgSurfListener, &ws);
  ws.tl = xdg_surface_get_toplevel(ws.xdg_surf);
  xdg_toplevel_add_listener(ws.tl, &kXdgTlListener, &ws);
  xdg_toplevel_set_app_id(ws.tl, app_id);
  xdg_toplevel_set_title(ws.tl, title);
  if (request_ssd && cs.deco_mgr)
  {
    ws.deco = zxdg_decoration_manager_v1_get_toplevel_decoration(cs.deco_mgr, ws.tl);
    zxdg_toplevel_decoration_v1_set_mode(ws.deco, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
  }
  wl_surface_commit(ws.surf);

  while (!ws.configured)
    wl_display_dispatch(cs.display);

  ws.buf = CreateShmBuffer(cs.shm, ws.cur_w, ws.cur_h, color);
  wl_surface_attach(ws.surf, ws.buf, 0, 0);
  wl_surface_damage_buffer(ws.surf, 0, 0, ws.cur_w, ws.cur_h);
  wl_surface_commit(ws.surf);
}

void DestroyWindow(WinSurface& ws)
{
  if (ws.deco)
  {
    zxdg_toplevel_decoration_v1_destroy(ws.deco);
    ws.deco = nullptr;
  }
  if (ws.tl)
  {
    xdg_toplevel_destroy(ws.tl);
    ws.tl = nullptr;
  }
  if (ws.xdg_surf)
  {
    xdg_surface_destroy(ws.xdg_surf);
    ws.xdg_surf = nullptr;
  }
  if (ws.surf)
  {
    wl_surface_destroy(ws.surf);
    ws.surf = nullptr;
  }
  if (ws.buf)
  {
    wl_buffer_destroy(ws.buf);
    ws.buf = nullptr;
  }
}

} // namespace

int main(int argc, char** argv)
{
  int keep_alive_ms = 0;
  bool no_minimize = false;
  int stress_cycles = 0;
  for (int i = 1; i < argc; ++i)
  {
    if (std::strcmp(argv[i], "--keep-alive-ms") == 0 && i + 1 < argc)
      keep_alive_ms = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--no-minimize") == 0)
      no_minimize = true;
    else if (std::strcmp(argv[i], "--stress-cycles") == 0 && i + 1 < argc)
      stress_cycles = std::atoi(argv[++i]);
  }
  ClientState cs;
  cs.display = wl_display_connect(nullptr);
  if (!cs.display)
  {
    std::cerr << "[FAIL] Could not connect to nested compositor WAYLAND_DISPLAY\n";
    return 1;
  }

  wl_registry* reg = wl_display_get_registry(cs.display);
  wl_registry_add_listener(reg, &kRegListener, &cs);
  int rt = wl_display_roundtrip(cs.display);
  if (!cs.compositor || !cs.shm || !cs.wm_base)
  {
    std::cerr << "[DIAG] WAYLAND_DISPLAY=" << (std::getenv("WAYLAND_DISPLAY") ? std::getenv("WAYLAND_DISPLAY") : "(null)")
              << " rt=" << rt << " wl_err=" << wl_display_get_error(cs.display)
              << " comp=" << cs.compositor << " shm=" << cs.shm << " wm=" << cs.wm_base << "\n";
  }

  assert(cs.compositor && cs.shm && cs.wm_base);
  assert(cs.ft_mgr != nullptr && "zwlr_foreign_toplevel_manager_v1 must be exposed");
  assert(cs.lock_mgr != nullptr && "ext_session_lock_manager_v1 must be exposed");

  if (stress_cycles > 0)
  {
    for (int cyc = 0; cyc < stress_cycles; ++cyc)
    {
      WinSurface sw{};
      std::string title = "Stress Window " + std::to_string(cyc + 1);
      bool want_ssd = (cyc % 2) == 1;
      InitWindow(sw, cs, want_ssd ? "org.unity.files" : "org.unity.terminal",
                 title.c_str(), want_ssd ? 0xFFDD4814u : 0xFF2C001Eu, want_ssd);
      wl_display_roundtrip(cs.display);
      wl_display_roundtrip(cs.display);
      DestroyWindow(sw);
      wl_display_roundtrip(cs.display);
    }
    wl_display_roundtrip(cs.display);
    std::size_t closed_seen = 0;
    for (auto it = cs.toplevels.begin(); it != cs.toplevels.end();)
    {
      if ((*it)->closed)
      {
        ++closed_seen;
        if ((*it)->handle)
          zwlr_foreign_toplevel_handle_v1_destroy((*it)->handle);
        delete *it;
        it = cs.toplevels.erase(it);
      }
      else
      {
        ++it;
      }
    }
    assert(closed_seen == static_cast<std::size_t>(stress_cycles));
    std::cout << "[PASS] Completed " << stress_cycles
              << " rapid back-to-back window open/close cycles cleanly (closed_handles="
              << closed_seen << ").\n";
    std::cout.flush();
  }

  WinSurface w1, w2;
  InitWindow(w1, cs, "org.unity.terminal", "Unity Terminal", 0xFF2C001Eu, false); // Pure CSD
  InitWindow(w2, cs, "org.unity.files", "Unity Files", 0xFFDD4814u, true);       // Explicit SSD

  for (int i = 0; i < 6; ++i)
    wl_display_roundtrip(cs.display);

  assert(cs.toplevels.size() == 2);
  bool saw_term = false, saw_files = false;
  for (auto* t : cs.toplevels)
  {
    if (t->app_id == "org.unity.terminal" && t->title == "Unity Terminal") saw_term = true;
    if (t->app_id == "org.unity.files" && t->title == "Unity Files") saw_files = true;
  }
  assert(saw_term && saw_files);
  std::cout << "[PASS] Two xdg_toplevel windows observed via zwlr_foreign_toplevel_manager_v1.\n";

  if (!no_minimize)
  {
    // Exercise foreign-toplevel maximize & minimize state changes
    zwlr_foreign_toplevel_handle_v1_set_maximized(cs.toplevels[0]->handle);
    for (int i = 0; i < 4; ++i)
      wl_display_roundtrip(cs.display);
    assert(cs.toplevels[0]->maximized);

    zwlr_foreign_toplevel_handle_v1_set_minimized(cs.toplevels[0]->handle);
    for (int i = 0; i < 4; ++i)
      wl_display_roundtrip(cs.display);
    assert(cs.toplevels[0]->minimized);
    std::cout << "[PASS] Maximize & minimize via zwlr_foreign_toplevel_handle_v1 verified.\n";

    // Exercise ext-session-lock-v1 lock & unlock
    ext_session_lock_v1* lock = ext_session_lock_manager_v1_lock(cs.lock_mgr);
    ext_session_lock_v1_add_listener(lock, &kLockListener, &cs);
    for (int i = 0; i < 4; ++i)
      wl_display_roundtrip(cs.display);
    assert(cs.lock_locked && !cs.lock_finished);
    ext_session_lock_v1_unlock_and_destroy(lock);
    wl_display_roundtrip(cs.display);
    std::cout << "[PASS] ext-session-lock-v1 lock/unlock cycle verified.\n";
  }

  if (keep_alive_ms > 0)
  {
    int loops = keep_alive_ms / 20;
    pollfd pfd{wl_display_get_fd(cs.display), POLLIN, 0};
    for (int i = 0; i < loops; ++i)
    {
      wl_display_flush(cs.display);
      while (wl_display_prepare_read(cs.display) != 0)
        wl_display_dispatch_pending(cs.display);
      if (poll(&pfd, 1, 20) > 0 && (pfd.revents & POLLIN))
        wl_display_read_events(cs.display);
      else
        wl_display_cancel_read(cs.display);
      wl_display_dispatch_pending(cs.display);
      if (w1.close_requested || w2.close_requested)
      {
        std::cout << "[client] Received xdg_toplevel.close — exiting cleanly.\n";
        break;
      }
    }
  }

  // Clean up in strict Wayland protocol dependency order
  DestroyWindow(w1);
  DestroyWindow(w2);
  wl_display_roundtrip(cs.display);
  for (auto* t : cs.toplevels)
  {
    if (t->handle)
      zwlr_foreign_toplevel_handle_v1_destroy(t->handle);
    delete t;
  }
  cs.toplevels.clear();
  if (cs.deco_mgr) zxdg_decoration_manager_v1_destroy(cs.deco_mgr);
  if (cs.lock_mgr) ext_session_lock_manager_v1_destroy(cs.lock_mgr);
  if (cs.ft_mgr) zwlr_foreign_toplevel_manager_v1_stop(cs.ft_mgr);
  if (cs.wm_base) xdg_wm_base_destroy(cs.wm_base);
  if (cs.shm) wl_shm_destroy(cs.shm);
  if (cs.compositor) wl_compositor_destroy(cs.compositor);
  wl_registry_destroy(reg);
  wl_display_disconnect(cs.display);

  std::cout << "NESTED CLIENT INTEGRATION TEST PASSED\n";
  return 0;
}
