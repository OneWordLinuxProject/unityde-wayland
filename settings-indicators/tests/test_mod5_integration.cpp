#include <cassert>
#include <cstring>
#include <gio/gio.h>
#include <iostream>
#include <libdbusmenu-glib/dbusmenu-glib.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

#include "xdg-shell-client-protocol.h"

namespace
{

struct WlState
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

void XdgPing(void*, struct xdg_wm_base* wm, uint32_t s) { xdg_wm_base_pong(wm, s); }
constexpr struct xdg_wm_base_listener kWmListener = { .ping = XdgPing };
void XdgSurfConf(void* d, struct xdg_surface* xs, uint32_t s) {
  xdg_surface_ack_configure(xs, s);
  static_cast<WlState*>(d)->configured = true;
}
constexpr struct xdg_surface_listener kSurfListener = { .configure = XdgSurfConf };
void TlConf(void*, struct xdg_toplevel*, int32_t, int32_t, wl_array*) {}
void TlClose(void*, struct xdg_toplevel*) {}
void TlBounds(void*, struct xdg_toplevel*, int32_t, int32_t) {}
void TlCaps(void*, struct xdg_toplevel*, wl_array*) {}
constexpr struct xdg_toplevel_listener kTlListener = {
  .configure = TlConf, .close = TlClose, .configure_bounds = TlBounds, .wm_capabilities = TlCaps
};

void RegGlobal(void* d, wl_registry* reg, uint32_t name, char const* iface, uint32_t)
{
  auto* st = static_cast<WlState*>(d);
  if (std::strcmp(iface, wl_compositor_interface.name) == 0)
    st->compositor = static_cast<wl_compositor*>(wl_registry_bind(reg, name, &wl_compositor_interface, 4));
  else if (std::strcmp(iface, wl_shm_interface.name) == 0)
    st->shm = static_cast<wl_shm*>(wl_registry_bind(reg, name, &wl_shm_interface, 1));
  else if (std::strcmp(iface, xdg_wm_base_interface.name) == 0)
  {
    st->wm_base = static_cast<struct xdg_wm_base*>(wl_registry_bind(reg, name, &xdg_wm_base_interface, 2));
    xdg_wm_base_add_listener(st->wm_base, &kWmListener, st);
  }
}
void RegRem(void*, wl_registry*, uint32_t) {}
constexpr wl_registry_listener kRegListener = { .global = RegGlobal, .global_remove = RegRem };

wl_buffer* MakeBuf(wl_shm* shm, int w, int h)
{
  int sz = w * h * 4;
  int fd = memfd_create("mod5-shm", MFD_CLOEXEC);
  assert(fd >= 0);
  assert(ftruncate(fd, sz) == 0);
  auto* px = static_cast<uint32_t*>(mmap(nullptr, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
  for (int i = 0; i < w * h; ++i) px[i] = 0xFF2C001Eu;
  munmap(px, sz);
  wl_shm_pool* p = wl_shm_create_pool(shm, fd, sz);
  wl_buffer* b = wl_shm_pool_create_buffer(p, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
  wl_shm_pool_destroy(p);
  close(fd);
  return b;
}

} // namespace

int main()
{
  WlState wl;
  wl.display = wl_display_connect(nullptr);
  assert(wl.display != nullptr);
  wl_registry* reg = wl_display_get_registry(wl.display);
  wl_registry_add_listener(reg, &kRegListener, &wl);
  wl_display_roundtrip(wl.display);
  assert(wl.compositor && wl.shm && wl.wm_base);

  wl.surf = wl_compositor_create_surface(wl.compositor);
  wl.xdg_surf = xdg_wm_base_get_xdg_surface(wl.wm_base, wl.surf);
  xdg_surface_add_listener(wl.xdg_surf, &kSurfListener, &wl);
  wl.tl = xdg_surface_get_toplevel(wl.xdg_surf);
  xdg_toplevel_add_listener(wl.tl, &kTlListener, &wl);
  xdg_toplevel_set_app_id(wl.tl, "org.unity.mod5app");
  xdg_toplevel_set_title(wl.tl, "Unity Mod5 DBusMenu App");
  wl_surface_commit(wl.surf);
  while (!wl.configured)
    wl_display_dispatch(wl.display);

  wl.buf = MakeBuf(wl.shm, 420, 260);
  wl_surface_attach(wl.surf, wl.buf, 0, 0);
  wl_surface_damage_buffer(wl.surf, 0, 0, 420, 260);
  wl_surface_commit(wl.surf);
  wl_display_roundtrip(wl.display);

  GError* err = nullptr;
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  assert(bus != nullptr);

  // Query compositor state to get our mapped Wayland window_id
  GVariant* toplevels_res = g_dbus_connection_call_sync(
    bus, "org.unity7wayland.CompositorState", "/org/unity7wayland/CompositorState",
    "org.unity7wayland.CompositorState", "GetToplevels", nullptr,
    G_VARIANT_TYPE("(a(utssbbbi))"), G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, &err);
  assert(toplevels_res != nullptr);

  guint32 wid = 0;
  GVariantIter* iter = nullptr;
  g_variant_get(toplevels_res, "(a(utssbbbi))", &iter);
  guint32 id = 0; guint64 dummy = 0; gchar const* aid = nullptr; gchar const* ttl = nullptr;
  gboolean b1 = 0, b2 = 0, b3 = 0; gint32 pid = 0;
  while (g_variant_iter_loop(iter, "(ut&s&sbbbi)", &id, &dummy, &aid, &ttl, &b1, &b2, &b3, &pid))
  {
    if (aid && std::string(aid) == "org.unity.mod5app")
      wid = id;
  }
  g_variant_iter_free(iter);
  g_variant_unref(toplevels_res);
  assert(wid > 0);
  std::cout << "[PASS] Mapped Wayland window id=" << wid << " observed on CompositorState\n";

  // Build real libdbusmenu-glib-0.4 menu server
  DbusmenuServer* server = dbusmenu_server_new("/org/unity/testmenu");
  DbusmenuMenuitem* root = dbusmenu_menuitem_new();
  DbusmenuMenuitem* file_item = dbusmenu_menuitem_new();
  dbusmenu_menuitem_property_set(file_item, DBUSMENU_MENUITEM_PROP_LABEL, "_File");

  DbusmenuMenuitem* save_item = dbusmenu_menuitem_new();
  dbusmenu_menuitem_property_set(save_item, DBUSMENU_MENUITEM_PROP_LABEL, "_Save Test Document");

  bool activated = false;
  GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
  struct CbCtx { bool* act; GMainLoop* loop; } cb_ctx{&activated, loop};

  g_signal_connect(save_item, DBUSMENU_MENUITEM_SIGNAL_ITEM_ACTIVATED,
                   G_CALLBACK(+[](DbusmenuMenuitem*, guint, gpointer ud) {
                     auto* c = static_cast<CbCtx*>(ud);
                     *c->act = true;
                     std::cout << "[PASS] libdbusmenu Save Test Document activated from HUD/Panel!\n";
                     g_main_loop_quit(c->loop);
                   }),
                   &cb_ctx);

  dbusmenu_menuitem_child_append(file_item, save_item);
  dbusmenu_menuitem_child_append(root, file_item);
  dbusmenu_server_set_root(server, root);

  // Register with com.canonical.AppMenu.Registrar
  GVariant* reg_ret = g_dbus_connection_call_sync(
    bus, "com.canonical.AppMenu.Registrar", "/com/canonical/AppMenu/Registrar",
    "com.canonical.AppMenu.Registrar", "RegisterWindow",
    g_variant_new("(uo)", wid, "/org/unity/testmenu"),
    nullptr, G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, &err);
  assert(reg_ret != nullptr);
  g_variant_unref(reg_ret);

  // Verify GetMenuForWindow returns our bus & path
  GVariant* gm_ret = g_dbus_connection_call_sync(
    bus, "com.canonical.AppMenu.Registrar", "/com/canonical/AppMenu/Registrar",
    "com.canonical.AppMenu.Registrar", "GetMenuForWindow",
    g_variant_new("(u)", wid), G_VARIANT_TYPE("(so)"),
    G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, &err);
  assert(gm_ret != nullptr);
  gchar const* reg_svc = nullptr; gchar const* reg_path = nullptr;
  g_variant_get(gm_ret, "(&s&o)", &reg_svc, &reg_path);
  assert(reg_path && std::string(reg_path) == "/org/unity/testmenu");
  g_variant_unref(gm_ret);
  std::cout << "[PASS] com.canonical.AppMenu.Registrar RegisterWindow & GetMenuForWindow verified\n";

  // Register an SNI item with org.kde.StatusNotifierWatcher & verify PanelService GetIndicators
  GVariant* sni_ret = g_dbus_connection_call_sync(
    bus, "org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher",
    "org.kde.StatusNotifierWatcher", "RegisterStatusNotifierItem",
    g_variant_new("(s)", "org.unity.TestTray"), nullptr, G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, &err);
  if (sni_ret)
  {
    g_variant_unref(sni_ret);
    GVariant* ind_ret = g_dbus_connection_call_sync(
      bus, "org.unity7wayland.PanelService", "/org/unity7wayland/PanelService",
      "org.unity7wayland.PanelService", "GetIndicators", nullptr,
      G_VARIANT_TYPE("(a(ssssba(ssbb)))"), G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, &err);
    assert(ind_ret != nullptr);
    g_variant_unref(ind_ret);
    std::cout << "[PASS] org.kde.StatusNotifierWatcher & PanelService GetIndicators verified\n";
  }

  // Wait up to 4 seconds for compositor HUD/Panel activation of Save Test Document
  g_timeout_add(4000, +[](gpointer ud) -> gboolean {
    g_main_loop_quit(static_cast<GMainLoop*>(ud));
    return G_SOURCE_REMOVE;
  }, loop);

  g_main_loop_run(loop);
  assert(activated && "HUD/Panel must trigger Save Test Document via com.canonical.dbusmenu Event");

  g_main_loop_unref(loop);
  g_object_unref(save_item);
  g_object_unref(file_item);
  g_object_unref(root);
  g_object_unref(server);
  g_object_unref(bus);

  xdg_toplevel_destroy(wl.tl);
  xdg_surface_destroy(wl.xdg_surf);
  wl_surface_destroy(wl.surf);
  wl_buffer_destroy(wl.buf);
  wl_display_roundtrip(wl.display);
  wl_display_disconnect(wl.display);

  std::cout << "MODULE 5 INTEGRATION TEST PASSED\n";
  return 0;
}
