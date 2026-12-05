#include <cassert>
#include <cstring>
#include <gio/gio.h>
#include <iostream>
#include <string>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>
#include <wayland-client.h>

#include "bamf-gdbus-generated.h"
#include "bamf-gdbus-view-generated.h"
#include "xdg-shell-client-protocol.h"

namespace
{

struct WlApp
{
  wl_display* display = nullptr;
  wl_compositor* compositor = nullptr;
  wl_shm* shm = nullptr;
  struct xdg_wm_base* wm_base = nullptr;
  wl_surface* surf = nullptr;
  xdg_surface* xdg_surf = nullptr;
  xdg_toplevel* tl = nullptr;
  wl_buffer* buf = nullptr;
  bool configured = false;
};

wl_buffer* CreateShm(wl_shm* shm, int w, int h)
{
  int size = w * h * 4;
  int fd = memfd_create("bamf-int-shm", MFD_CLOEXEC);
  assert(fd >= 0);
  assert(ftruncate(fd, size) == 0);
  auto* px = static_cast<uint32_t*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
  for (int i = 0; i < w * h; ++i) px[i] = 0xFFDD4814u;
  munmap(px, size);
  wl_shm_pool* pool = wl_shm_create_pool(shm, fd, size);
  wl_buffer* b = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
  wl_shm_pool_destroy(pool);
  close(fd);
  return b;
}

void Ping(void*, struct xdg_wm_base* wm, uint32_t s) { xdg_wm_base_pong(wm, s); }
constexpr xdg_wm_base_listener kWmListener = { .ping = Ping };

void SurfConf(void* d, xdg_surface* xs, uint32_t s)
{
  xdg_surface_ack_configure(xs, s);
  static_cast<WlApp*>(d)->configured = true;
}
constexpr xdg_surface_listener kSurfListener = { .configure = SurfConf };

void TlConf(void*, xdg_toplevel*, int32_t, int32_t, wl_array*) {}
void TlClose(void*, xdg_toplevel*) {}
void TlBounds(void*, xdg_toplevel*, int32_t, int32_t) {}
void TlCaps(void*, xdg_toplevel*, wl_array*) {}
constexpr xdg_toplevel_listener kTlListener = {
  .configure = TlConf, .close = TlClose, .configure_bounds = TlBounds, .wm_capabilities = TlCaps,
};

void RegGlobal(void* d, wl_registry* reg, uint32_t name, char const* iface, uint32_t)
{
  auto* app = static_cast<WlApp*>(d);
  if (std::strcmp(iface, wl_compositor_interface.name) == 0)
    app->compositor = static_cast<wl_compositor*>(wl_registry_bind(reg, name, &wl_compositor_interface, 4));
  else if (std::strcmp(iface, wl_shm_interface.name) == 0)
    app->shm = static_cast<wl_shm*>(wl_registry_bind(reg, name, &wl_shm_interface, 1));
  else if (std::strcmp(iface, xdg_wm_base_interface.name) == 0)
  {
    app->wm_base = static_cast<struct xdg_wm_base*>(wl_registry_bind(reg, name, &xdg_wm_base_interface, 2));
    xdg_wm_base_add_listener(app->wm_base, &kWmListener, app);
  }
}
void RegRemove(void*, wl_registry*, uint32_t) {}
constexpr wl_registry_listener kRegListener = { .global = RegGlobal, .global_remove = RegRemove };

} // namespace

int main(int argc, char** argv)
{
  if (argc < 2)
  {
    std::cerr << "Usage: test_bamf_integration <expected_desktop_file>\n";
    return 1;
  }
  std::string expected_desktop = argv[1];

  // 1) Open real Wayland xdg_toplevel window with app_id="org.unity.bamftest"
  WlApp app;
  app.display = wl_display_connect(nullptr);
  assert(app.display != nullptr);
  wl_registry* reg = wl_display_get_registry(app.display);
  wl_registry_add_listener(reg, &kRegListener, &app);
  wl_display_roundtrip(app.display);
  assert(app.compositor && app.shm && app.wm_base);

  app.surf = wl_compositor_create_surface(app.compositor);
  app.xdg_surf = xdg_wm_base_get_xdg_surface(app.wm_base, app.surf);
  xdg_surface_add_listener(app.xdg_surf, &kSurfListener, &app);
  app.tl = xdg_surface_get_toplevel(app.xdg_surf);
  xdg_toplevel_add_listener(app.tl, &kTlListener, &app);
  xdg_toplevel_set_app_id(app.tl, "org.unity.bamftest");
  xdg_toplevel_set_title(app.tl, "BAMF Wayland Test Window");
  wl_surface_commit(app.surf);
  while (!app.configured)
    wl_display_dispatch(app.display);

  app.buf = CreateShm(app.shm, 400, 300);
  wl_surface_attach(app.surf, app.buf, 0, 0);
  wl_surface_damage_buffer(app.surf, 0, 0, 400, 300);
  wl_surface_commit(app.surf);
  wl_display_roundtrip(app.display);

  // Give compositor + bamfdaemon-wayland a moment to process foreign_toplevel & CompositorState
  usleep(250000);
  wl_display_roundtrip(app.display);

  // 2) Query org.ayatana.bamf.matcher over isolated session D-Bus
  GError* err = nullptr;
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  assert(bus != nullptr);

  BamfDBusMatcher* matcher = bamf_dbus_matcher_proxy_new_sync(
    bus, G_DBUS_PROXY_FLAGS_NONE, "org.ayatana.bamf", "/org/ayatana/bamf/matcher", nullptr, &err);
  assert(matcher != nullptr);

  gchar** running_dfs = nullptr;
  assert(bamf_dbus_matcher_call_running_applications_desktop_files_sync(matcher, &running_dfs, nullptr, &err));
  bool found_df = false;
  for (int i = 0; running_dfs && running_dfs[i]; ++i)
  {
    std::cout << "[INFO] Running desktop file: " << running_dfs[i] << "\n";
    if (expected_desktop == running_dfs[i])
      found_df = true;
  }
  g_strfreev(running_dfs);
  assert(found_df && "Expected .desktop file must be matched and running");

  gchar* app_path = nullptr;
  assert(bamf_dbus_matcher_call_path_for_application_sync(matcher, expected_desktop.c_str(), &app_path, nullptr, &err));
  assert(app_path && app_path[0] != '\0');
  std::cout << "[PASS] PathForApplication -> " << app_path << "\n";

  gchar* active_win = nullptr;
  assert(bamf_dbus_matcher_call_active_window_sync(matcher, &active_win, nullptr, &err));
  assert(active_win && active_win[0] != '\0');
  std::cout << "[PASS] ActiveWindow -> " << active_win << "\n";

  gchar* active_app = nullptr;
  assert(bamf_dbus_matcher_call_active_application_sync(matcher, &active_app, nullptr, &err));
  assert(active_app && std::string(active_app) == app_path);
  std::cout << "[PASS] ActiveApplication -> " << active_app << "\n";

  GVariant* xids_var = nullptr;
  assert(bamf_dbus_matcher_call_xids_for_application_sync(matcher, expected_desktop.c_str(), &xids_var, nullptr, &err));
  assert(g_variant_n_children(xids_var) >= 1);
  guint32 xid = 0;
  g_variant_get_child(xids_var, 0, "u", &xid);
  g_variant_unref(xids_var);
  assert(xid > 0);
  std::cout << "[PASS] XidsForApplication -> synthetic xid=" << xid << "\n";

  gchar* app_for_xid = nullptr;
  assert(bamf_dbus_matcher_call_application_for_xid_sync(matcher, xid, &app_for_xid, nullptr, &err));
  assert(app_for_xid && std::string(app_for_xid) == app_path);
  g_free(app_for_xid);

  gchar** stack = nullptr;
  assert(bamf_dbus_matcher_call_window_stack_for_monitor_sync(matcher, 0, &stack, nullptr, &err));
  assert(stack && stack[0] != nullptr);
  g_strfreev(stack);
  std::cout << "[PASS] WindowStackForMonitor(0) returned active stack.\n";

  // Verify org.ayatana.bamf.window PID matches our own process PID
  BamfDBusItemWindow* win_proxy = bamf_dbus_item_window_proxy_new_sync(
    bus, G_DBUS_PROXY_FLAGS_NONE, "org.ayatana.bamf", active_win, nullptr, &err);
  assert(win_proxy != nullptr);
  guint reported_pid = 0;
  assert(bamf_dbus_item_window_call_get_pid_sync(win_proxy, &reported_pid, nullptr, &err));
  std::cout << "[PASS] org.ayatana.bamf.window.GetPid() -> " << reported_pid
            << " (expected " << getpid() << ")\n";
  assert(reported_pid == static_cast<guint>(getpid()));

  g_object_unref(win_proxy);
  g_free(app_path);
  g_free(active_win);
  g_free(active_app);
  g_object_unref(matcher);
  g_object_unref(bus);

  xdg_toplevel_destroy(app.tl);
  xdg_surface_destroy(app.xdg_surf);
  wl_surface_destroy(app.surf);
  wl_buffer_destroy(app.buf);
  wl_display_roundtrip(app.display);
  wl_display_disconnect(app.display);

  std::cout << "BAMF WAYLAND INTEGRATION TEST PASSED\n";
  return 0;
}
