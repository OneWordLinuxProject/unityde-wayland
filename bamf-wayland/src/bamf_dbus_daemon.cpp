#include "bamf_dbus_daemon.h"

#include "bamf-gdbus-generated.h"
#include "bamf-gdbus-view-generated.h"

#include <algorithm>
#include <iostream>
#include <set>

namespace bamf
{

struct BamfDbusDaemon::AppRecord
{
  std::string path;
  std::string desktop_file;
  std::string name;
  std::string icon;
  std::vector<std::string> mime_types;
  std::vector<std::uint32_t> xids;
  bool favorite = false;
  bool active = false;
  bool running = false;

  BamfDBusItemView* view_skel = nullptr;
  BamfDBusItemApplication* app_skel = nullptr;
};

struct BamfDbusDaemon::WindowRecord
{
  std::string path;
  std::string app_path;
  TrackedToplevel tl;

  BamfDBusItemView* view_skel = nullptr;
  BamfDBusItemWindow* win_skel = nullptr;
};

struct BamfDbusDaemon::Impl
{
  DesktopMatcher& matcher;
  WaylandToplevelTracker& tracker;

  GMainLoop* loop = nullptr;
  GDBusConnection* conn = nullptr;
  guint name_owner_id = 0;

  BamfDBusControl* control_skel = nullptr;
  BamfDBusMatcher* matcher_skel = nullptr;

  std::unordered_map<std::string, std::unique_ptr<AppRecord>> apps_by_path;
  std::unordered_map<std::string, std::string> desktop_to_app_path;
  std::unordered_map<std::uint32_t, std::unique_ptr<WindowRecord>> windows_by_xid;

  std::uint32_t next_app_id = 1;
  std::string active_win_path;
  std::string active_app_path;

  Impl(DesktopMatcher& m, WaylandToplevelTracker& t)
    : matcher(m), tracker(t) {}
};

namespace
{

gchar** VecToStrv(std::vector<std::string> const& vec)
{
  gchar** arr = g_new0(gchar*, vec.size() + 1);
  for (std::size_t i = 0; i < vec.size(); ++i)
    arr[i] = g_strdup(vec[i].c_str());
  return arr;
}

GVariant* VecToUint32Array(std::vector<std::uint32_t> const& vec)
{
  GVariantBuilder b;
  g_variant_builder_init(&b, G_VARIANT_TYPE("au"));
  for (std::uint32_t v : vec)
    g_variant_builder_add(&b, "u", v);
  return g_variant_builder_end(&b);
}

} // namespace

BamfDbusDaemon::BamfDbusDaemon(DesktopMatcher& matcher, WaylandToplevelTracker& tracker)
  : impl_(std::make_unique<Impl>(matcher, tracker))
{
  tracker.on_window_opened = [this](TrackedToplevel const& tl) { OnWindowOpened(tl); };
  tracker.on_window_updated = [this](TrackedToplevel const& tl) { OnWindowUpdated(tl); };
  tracker.on_window_closed = [this](std::uint32_t xid) { OnWindowClosed(xid); };
  tracker.on_active_changed = [this](std::uint32_t xid) { OnActiveChanged(xid); };
  tracker.on_stacking_changed = [this]() { OnStackingChanged(); };
}

BamfDbusDaemon::~BamfDbusDaemon()
{
  Stop();
}

bool BamfDbusDaemon::Start(GMainLoop* loop, bool test_mode)
{
  impl_->loop = loop;
  GError* err = nullptr;
  impl_->conn = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (!impl_->conn)
  {
    if (err)
    {
      std::cerr << "[FAIL] BamfDbusDaemon: session bus error: " << err->message << "\n";
      g_error_free(err);
    }
    return false;
  }

  // Export /org/ayatana/bamf/control
  impl_->control_skel = bamf_dbus_control_skeleton_new();
  g_signal_connect(impl_->control_skel, "handle-quit",
                   G_CALLBACK(+[](BamfDBusControl* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     bamf_dbus_control_complete_quit(iface, inv);
                     if (self->impl_->loop) g_main_loop_quit(self->impl_->loop);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->control_skel, "handle-insert-desktop-file",
                   G_CALLBACK(+[](BamfDBusControl* iface, GDBusMethodInvocation* inv,
                                  gchar const* desktop_path, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     if (desktop_path) self->InsertDesktopFile(desktop_path);
                     bamf_dbus_control_complete_insert_desktop_file(iface, inv);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->control_skel, "handle-register-application-for-pid",
                   G_CALLBACK(+[](BamfDBusControl* iface, GDBusMethodInvocation* inv,
                                  gchar const* app, gint pid, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     if (app) self->RegisterApplicationForPid(app, pid);
                     bamf_dbus_control_complete_register_application_for_pid(iface, inv);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->control_skel, "handle-create-local-desktop-file",
                   G_CALLBACK(+[](BamfDBusControl* iface, GDBusMethodInvocation* inv,
                                  gchar const*, gpointer) -> gboolean {
                     bamf_dbus_control_complete_create_local_desktop_file(iface, inv);
                     return TRUE;
                   }),
                   this);

  if (!g_dbus_interface_skeleton_export(G_DBUS_INTERFACE_SKELETON(impl_->control_skel),
                                        impl_->conn, "/org/ayatana/bamf/control", &err))
  {
    if (err) g_error_free(err);
    return false;
  }

  // Export /org/ayatana/bamf/matcher
  impl_->matcher_skel = bamf_dbus_matcher_skeleton_new();
  g_signal_connect(impl_->matcher_skel, "handle-xids-for-application",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv,
                                  gchar const* df, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto xids = self->XidsForApplication(df ? df : "");
                     bamf_dbus_matcher_complete_xids_for_application(iface, inv, VecToUint32Array(xids));
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-tab-paths",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     gchar* empty[] = {nullptr};
                     bamf_dbus_matcher_complete_tab_paths(iface, inv, empty);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-running-applications",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto vec = self->RunningApplications();
                     gchar** arr = VecToStrv(vec);
                     bamf_dbus_matcher_complete_running_applications(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-running-applications-desktop-files",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto vec = self->RunningApplicationsDesktopFiles();
                     gchar** arr = VecToStrv(vec);
                     bamf_dbus_matcher_complete_running_applications_desktop_files(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-register-favorites",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv,
                                  gchar const* const* favs, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     std::vector<std::string> vec;
                     if (favs)
                       for (int i = 0; favs[i]; ++i) vec.emplace_back(favs[i]);
                     self->RegisterFavorites(vec);
                     bamf_dbus_matcher_complete_register_favorites(iface, inv);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-path-for-application",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv,
                                  gchar const* df, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto p = self->PathForApplication(df ? df : "");
                     bamf_dbus_matcher_complete_path_for_application(iface, inv, p.c_str());
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-window-paths",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto vec = self->WindowPaths();
                     gchar** arr = VecToStrv(vec);
                     bamf_dbus_matcher_complete_window_paths(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-application-paths",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto vec = self->ApplicationPaths();
                     gchar** arr = VecToStrv(vec);
                     bamf_dbus_matcher_complete_application_paths(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-application-is-running",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv,
                                  gchar const* df, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto xids = self->XidsForApplication(df ? df : "");
                     bamf_dbus_matcher_complete_application_is_running(iface, inv, !xids.empty());
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-application-for-xid",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv,
                                  guint xid, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto p = self->ApplicationForXid(xid);
                     bamf_dbus_matcher_complete_application_for_xid(iface, inv, p.c_str());
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-active-window",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto p = self->ActiveWindowPath();
                     bamf_dbus_matcher_complete_active_window(iface, inv, p.c_str());
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-active-application",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto p = self->ActiveApplicationPath();
                     bamf_dbus_matcher_complete_active_application(iface, inv, p.c_str());
                     return TRUE;
                   }),
                   this);
  g_signal_connect(impl_->matcher_skel, "handle-window-stack-for-monitor",
                   G_CALLBACK(+[](BamfDBusMatcher* iface, GDBusMethodInvocation* inv,
                                  gint monitor_id, gpointer ud) -> gboolean {
                     auto* self = static_cast<BamfDbusDaemon*>(ud);
                     auto vec = self->WindowStackForMonitor(monitor_id);
                     gchar** arr = VecToStrv(vec);
                     bamf_dbus_matcher_complete_window_stack_for_monitor(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   this);

  if (!g_dbus_interface_skeleton_export(G_DBUS_INTERFACE_SKELETON(impl_->matcher_skel),
                                        impl_->conn, "/org/ayatana/bamf/matcher", &err))
  {
    if (err) g_error_free(err);
    return false;
  }

  char const* bus_name = (test_mode || g_getenv("BAMF_TEST_MODE"))
                         ? "org.ayatana.bamf.Test"
                         : "org.ayatana.bamf";

  impl_->name_owner_id = g_bus_own_name_on_connection(
    impl_->conn, bus_name, G_BUS_NAME_OWNER_FLAGS_REPLACE,
    nullptr, nullptr, nullptr, nullptr);

  return true;
}

void BamfDbusDaemon::Stop()
{
  if (!impl_)
    return;

  for (auto& [xid, wrec] : impl_->windows_by_xid)
    UnexportWindowObject(wrec.get());
  impl_->windows_by_xid.clear();

  for (auto& [path, arec] : impl_->apps_by_path)
    UnexportAppObject(arec.get());
  impl_->apps_by_path.clear();

  if (impl_->name_owner_id)
  {
    g_bus_unown_name(impl_->name_owner_id);
    impl_->name_owner_id = 0;
  }
  if (impl_->matcher_skel)
  {
    g_dbus_interface_skeleton_unexport(G_DBUS_INTERFACE_SKELETON(impl_->matcher_skel));
    g_object_unref(impl_->matcher_skel);
    impl_->matcher_skel = nullptr;
  }
  if (impl_->control_skel)
  {
    g_dbus_interface_skeleton_unexport(G_DBUS_INTERFACE_SKELETON(impl_->control_skel));
    g_object_unref(impl_->control_skel);
    impl_->control_skel = nullptr;
  }
  if (impl_->conn)
  {
    g_object_unref(impl_->conn);
    impl_->conn = nullptr;
  }
}

BamfDbusDaemon::AppRecord* BamfDbusDaemon::EnsureAppForDesktop(std::string const& desktop_file,
                                                                 std::string const& fallback_name,
                                                                 std::string const& fallback_icon)
{
  std::string key = !desktop_file.empty() ? desktop_file : ("synthetic://" + fallback_name);
  auto it = impl_->desktop_to_app_path.find(key);
  if (it != impl_->desktop_to_app_path.end())
    return impl_->apps_by_path[it->second].get();

  auto rec = std::make_unique<AppRecord>();
  rec->path = "/org/ayatana/bamf/application/" + std::to_string(impl_->next_app_id++);
  rec->desktop_file = desktop_file;

  if (auto const* info = impl_->matcher.FindByDesktopFile(desktop_file))
  {
    rec->name = info->name;
    rec->icon = info->icon;
    rec->mime_types = info->mime_types;
  }
  else
  {
    rec->name = !fallback_name.empty() ? fallback_name : "Unknown Application";
    rec->icon = !fallback_icon.empty() ? fallback_icon : "application-default-icon";
  }

  AppRecord* raw = rec.get();
  std::string app_path = raw->path;
  impl_->desktop_to_app_path[key] = app_path;
  impl_->apps_by_path[app_path] = std::move(rec);

  ExportAppObject(raw);
  if (impl_->matcher_skel)
    bamf_dbus_matcher_emit_view_opened(impl_->matcher_skel, raw->path.c_str(), "application");

  return raw;
}

void BamfDbusDaemon::ExportAppObject(AppRecord* app)
{
  if (!impl_->conn || app->view_skel)
    return;

  app->view_skel = bamf_dbus_item_view_skeleton_new();
  g_object_set(app->view_skel,
               "name", app->name.c_str(),
               "icon", app->icon.c_str(),
               "user-visible", TRUE,
               "running", app->running,
               "starting", FALSE,
               "urgent", FALSE,
               "active", app->active,
               nullptr);

  g_signal_connect(app->view_skel, "handle-view-type",
                   G_CALLBACK(+[](BamfDBusItemView* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     bamf_dbus_item_view_complete_view_type(iface, inv, "application");
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->view_skel, "handle-parents",
                   G_CALLBACK(+[](BamfDBusItemView* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     gchar* empty[] = {nullptr};
                     bamf_dbus_item_view_complete_parents(iface, inv, empty);
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->view_skel, "handle-children",
                   G_CALLBACK(+[](BamfDBusItemView* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* a = static_cast<AppRecord*>(ud);
                     std::vector<std::string> children;
                     for (auto xid : a->xids)
                       children.push_back("/org/ayatana/bamf/window/" + std::to_string(xid));
                     gchar** arr = VecToStrv(children);
                     bamf_dbus_item_view_complete_children(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   app);

  app->app_skel = bamf_dbus_item_application_skeleton_new();
  g_signal_connect(app->app_skel, "handle-desktop-file",
                   G_CALLBACK(+[](BamfDBusItemApplication* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* a = static_cast<AppRecord*>(ud);
                     bamf_dbus_item_application_complete_desktop_file(iface, inv, a->desktop_file.c_str());
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->app_skel, "handle-xids",
                   G_CALLBACK(+[](BamfDBusItemApplication* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* a = static_cast<AppRecord*>(ud);
                     bamf_dbus_item_application_complete_xids(iface, inv, VecToUint32Array(a->xids));
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->app_skel, "handle-application-type",
                   G_CALLBACK(+[](BamfDBusItemApplication* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     bamf_dbus_item_application_complete_application_type(iface, inv, "system");
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->app_skel, "handle-show-stubs",
                   G_CALLBACK(+[](BamfDBusItemApplication* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     bamf_dbus_item_application_complete_show_stubs(iface, inv, TRUE);
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->app_skel, "handle-supported-mime-types",
                   G_CALLBACK(+[](BamfDBusItemApplication* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* a = static_cast<AppRecord*>(ud);
                     gchar** arr = VecToStrv(a->mime_types);
                     bamf_dbus_item_application_complete_supported_mime_types(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   app);
  g_signal_connect(app->app_skel, "handle-focusable-child",
                   G_CALLBACK(+[](BamfDBusItemApplication* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* a = static_cast<AppRecord*>(ud);
                     std::string child = a->xids.empty() ? "" : ("/org/ayatana/bamf/window/" + std::to_string(a->xids.back()));
                     bamf_dbus_item_application_complete_focusable_child(iface, inv, child.c_str());
                     return TRUE;
                   }),
                   app);

  g_dbus_interface_skeleton_export(G_DBUS_INTERFACE_SKELETON(app->view_skel), impl_->conn, app->path.c_str(), nullptr);
  g_dbus_interface_skeleton_export(G_DBUS_INTERFACE_SKELETON(app->app_skel), impl_->conn, app->path.c_str(), nullptr);
}

void BamfDbusDaemon::ExportWindowObject(WindowRecord* win)
{
  if (!impl_->conn || win->view_skel)
    return;

  win->view_skel = bamf_dbus_item_view_skeleton_new();
  g_object_set(win->view_skel,
               "name", win->tl.title.c_str(),
               "icon", "window",
               "user-visible", TRUE,
               "running", TRUE,
               "starting", FALSE,
               "urgent", FALSE,
               "active", win->tl.activated,
               nullptr);

  g_signal_connect(win->view_skel, "handle-view-type",
                   G_CALLBACK(+[](BamfDBusItemView* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     bamf_dbus_item_view_complete_view_type(iface, inv, "window");
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->view_skel, "handle-parents",
                   G_CALLBACK(+[](BamfDBusItemView* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* w = static_cast<WindowRecord*>(ud);
                     std::vector<std::string> p;
                     if (!w->app_path.empty()) p.push_back(w->app_path);
                     gchar** arr = VecToStrv(p);
                     bamf_dbus_item_view_complete_parents(iface, inv, arr);
                     g_strfreev(arr);
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->view_skel, "handle-children",
                   G_CALLBACK(+[](BamfDBusItemView* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     gchar* empty[] = {nullptr};
                     bamf_dbus_item_view_complete_children(iface, inv, empty);
                     return TRUE;
                   }),
                   win);

  win->win_skel = bamf_dbus_item_window_skeleton_new();
  g_signal_connect(win->win_skel, "handle-get-xid",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* w = static_cast<WindowRecord*>(ud);
                     bamf_dbus_item_window_complete_get_xid(iface, inv, w->tl.xid);
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->win_skel, "handle-get-pid",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* w = static_cast<WindowRecord*>(ud);
                     bamf_dbus_item_window_complete_get_pid(iface, inv, static_cast<guint>(std::max(0, w->tl.pid)));
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->win_skel, "handle-monitor",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* w = static_cast<WindowRecord*>(ud);
                     bamf_dbus_item_window_complete_monitor(iface, inv, w->tl.monitor);
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->win_skel, "handle-maximized",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv, gpointer ud) -> gboolean {
                     auto* w = static_cast<WindowRecord*>(ud);
                     bamf_dbus_item_window_complete_maximized(iface, inv, w->tl.maximized ? 3 : 0);
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->win_skel, "handle-window-type",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     bamf_dbus_item_window_complete_window_type(iface, inv, 0); // BAMF_WINDOW_NORMAL
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->win_skel, "handle-transient",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv, gpointer) -> gboolean {
                     bamf_dbus_item_window_complete_transient(iface, inv, "");
                     return TRUE;
                   }),
                   win);
  g_signal_connect(win->win_skel, "handle-xprop",
                   G_CALLBACK(+[](BamfDBusItemWindow* iface, GDBusMethodInvocation* inv,
                                  gchar const* prop, gpointer ud) -> gboolean {
                     auto* w = static_cast<WindowRecord*>(ud);
                     std::string val;
                     if (g_strcmp0(prop, "WM_CLASS") == 0) val = w->tl.app_id;
                     else if (g_strcmp0(prop, "_NET_WM_NAME") == 0) val = w->tl.title;
                     bamf_dbus_item_window_complete_xprop(iface, inv, val.c_str());
                     return TRUE;
                   }),
                   win);

  g_dbus_interface_skeleton_export(G_DBUS_INTERFACE_SKELETON(win->view_skel), impl_->conn, win->path.c_str(), nullptr);
  g_dbus_interface_skeleton_export(G_DBUS_INTERFACE_SKELETON(win->win_skel), impl_->conn, win->path.c_str(), nullptr);
}

void BamfDbusDaemon::UnexportAppObject(AppRecord* app)
{
  if (!app)
    return;
  if (app->view_skel)
  {
    bamf_dbus_item_view_emit_closed(app->view_skel);
    g_dbus_interface_skeleton_unexport(G_DBUS_INTERFACE_SKELETON(app->view_skel));
    g_object_unref(app->view_skel);
    app->view_skel = nullptr;
  }
  if (app->app_skel)
  {
    g_dbus_interface_skeleton_unexport(G_DBUS_INTERFACE_SKELETON(app->app_skel));
    g_object_unref(app->app_skel);
    app->app_skel = nullptr;
  }
}

void BamfDbusDaemon::UnexportWindowObject(WindowRecord* win)
{
  if (!win)
    return;
  if (win->view_skel)
  {
    bamf_dbus_item_view_emit_closed(win->view_skel);
    g_dbus_interface_skeleton_unexport(G_DBUS_INTERFACE_SKELETON(win->view_skel));
    g_object_unref(win->view_skel);
    win->view_skel = nullptr;
  }
  if (win->win_skel)
  {
    g_dbus_interface_skeleton_unexport(G_DBUS_INTERFACE_SKELETON(win->win_skel));
    g_object_unref(win->win_skel);
    win->win_skel = nullptr;
  }
}

void BamfDbusDaemon::OnWindowOpened(TrackedToplevel const& tl)
{
  DesktopEntryInfo const* match = impl_->matcher.MatchWindow(tl.app_id, tl.title, tl.pid);
  std::string df = match ? match->desktop_file : "";
  std::string fallback_name = !tl.app_id.empty() ? tl.app_id : tl.title;
  AppRecord* app = EnsureAppForDesktop(df, fallback_name, "application-default-icon");

  bool was_running = app->running;
  app->xids.push_back(tl.xid);
  app->running = true;
  if (app->view_skel)
  {
    g_object_set(app->view_skel, "running", TRUE, nullptr);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    bamf_dbus_item_view_emit_running_changed(app->view_skel, TRUE);
    G_GNUC_END_IGNORE_DEPRECATIONS
  }

  auto wrec = std::make_unique<WindowRecord>();
  wrec->path = "/org/ayatana/bamf/window/" + std::to_string(tl.xid);
  wrec->app_path = app->path;
  wrec->tl = tl;

  WindowRecord* wraw = wrec.get();
  impl_->windows_by_xid[tl.xid] = std::move(wrec);
  ExportWindowObject(wraw);

  if (app->view_skel)
    bamf_dbus_item_view_emit_child_added(app->view_skel, wraw->path.c_str());

  if (impl_->matcher_skel)
  {
    bamf_dbus_matcher_emit_view_opened(impl_->matcher_skel, wraw->path.c_str(), "window");
    if (!was_running && !app->desktop_file.empty())
    {
      gchar const* opened[] = {app->desktop_file.c_str(), nullptr};
      gchar const* closed[] = {nullptr};
      bamf_dbus_matcher_emit_running_applications_changed(impl_->matcher_skel, opened, closed);
    }
  }
}

void BamfDbusDaemon::OnWindowUpdated(TrackedToplevel const& tl)
{
  auto it = impl_->windows_by_xid.find(tl.xid);
  if (it == impl_->windows_by_xid.end())
    return;
  auto& wrec = it->second;
  bool title_changed = (wrec->tl.title != tl.title);
  wrec->tl = tl;
  if (wrec->view_skel && title_changed)
  {
    g_object_set(wrec->view_skel, "name", tl.title.c_str(), nullptr);
  }
}

void BamfDbusDaemon::OnWindowClosed(std::uint32_t xid)
{
  auto it = impl_->windows_by_xid.find(xid);
  if (it == impl_->windows_by_xid.end())
    return;

  std::string win_path = it->second->path;
  std::string app_path = it->second->app_path;

  UnexportWindowObject(it->second.get());
  impl_->windows_by_xid.erase(it);

  if (impl_->matcher_skel)
    bamf_dbus_matcher_emit_view_closed(impl_->matcher_skel, win_path.c_str(), "window");

  auto ait = impl_->apps_by_path.find(app_path);
  if (ait != impl_->apps_by_path.end())
  {
    auto* app = ait->second.get();
    app->xids.erase(std::remove(app->xids.begin(), app->xids.end(), xid), app->xids.end());
    if (app->view_skel)
      bamf_dbus_item_view_emit_child_removed(app->view_skel, win_path.c_str());

    if (app->xids.empty())
    {
      app->running = false;
      app->active = false;
      if (app->view_skel)
      {
        g_object_set(app->view_skel, "running", FALSE, "active", FALSE, nullptr);
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        bamf_dbus_item_view_emit_running_changed(app->view_skel, FALSE);
        G_GNUC_END_IGNORE_DEPRECATIONS
      }
      if (impl_->matcher_skel && !app->desktop_file.empty())
      {
        gchar const* opened[] = {nullptr};
        gchar const* closed[] = {app->desktop_file.c_str(), nullptr};
        bamf_dbus_matcher_emit_running_applications_changed(impl_->matcher_skel, opened, closed);
      }
      if (!app->favorite)
      {
        std::string df_key = !app->desktop_file.empty() ? app->desktop_file : ("synthetic://" + app->name);
        UnexportAppObject(app);
        if (impl_->matcher_skel)
          bamf_dbus_matcher_emit_view_closed(impl_->matcher_skel, app_path.c_str(), "application");
        impl_->desktop_to_app_path.erase(df_key);
        impl_->apps_by_path.erase(ait);
      }
    }
  }
}

void BamfDbusDaemon::OnActiveChanged(std::uint32_t xid)
{
  std::string old_win = impl_->active_win_path;
  std::string old_app = impl_->active_app_path;

  std::string new_win;
  std::string new_app;
  auto wit = impl_->windows_by_xid.find(xid);
  if (wit != impl_->windows_by_xid.end())
  {
    new_win = wit->second->path;
    new_app = wit->second->app_path;
  }

  for (auto& [id, w] : impl_->windows_by_xid)
  {
    bool act = (id == xid);
    if (w->tl.activated != act)
    {
      w->tl.activated = act;
      if (w->view_skel)
        g_object_set(w->view_skel, "active", act, nullptr);
    }
  }

  impl_->active_win_path = new_win;
  impl_->active_app_path = new_app;
  RefreshAppActiveStates();

  if (impl_->matcher_skel)
  {
    if (old_win != new_win)
      bamf_dbus_matcher_emit_active_window_changed(impl_->matcher_skel, old_win.c_str(), new_win.c_str());
    if (old_app != new_app)
      bamf_dbus_matcher_emit_active_application_changed(impl_->matcher_skel, old_app.c_str(), new_app.c_str());
  }
}

void BamfDbusDaemon::RefreshAppActiveStates()
{
  for (auto& [path, app] : impl_->apps_by_path)
  {
    bool act = (path == impl_->active_app_path);
    if (app->active != act)
    {
      app->active = act;
      if (app->view_skel)
      {
        g_object_set(app->view_skel, "active", act, nullptr);
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        bamf_dbus_item_view_emit_active_changed(app->view_skel, act);
        G_GNUC_END_IGNORE_DEPRECATIONS
      }
    }
  }
}

void BamfDbusDaemon::OnStackingChanged()
{
  if (impl_->matcher_skel)
    bamf_dbus_matcher_emit_stacking_order_changed(impl_->matcher_skel);
}

std::string BamfDbusDaemon::PathForApplication(std::string const& desktop_file) const
{
  auto it = impl_->desktop_to_app_path.find(desktop_file);
  return (it != impl_->desktop_to_app_path.end()) ? it->second : "";
}

std::vector<std::uint32_t> BamfDbusDaemon::XidsForApplication(std::string const& desktop_file) const
{
  auto it = impl_->desktop_to_app_path.find(desktop_file);
  if (it == impl_->desktop_to_app_path.end())
    return {};
  auto ait = impl_->apps_by_path.find(it->second);
  return (ait != impl_->apps_by_path.end()) ? ait->second->xids : std::vector<std::uint32_t>{};
}

std::string BamfDbusDaemon::ApplicationForXid(std::uint32_t xid) const
{
  auto it = impl_->windows_by_xid.find(xid);
  return (it != impl_->windows_by_xid.end()) ? it->second->app_path : "";
}

std::vector<std::string> BamfDbusDaemon::RunningApplications() const
{
  std::vector<std::string> out;
  for (auto const& [path, app] : impl_->apps_by_path)
  {
    if (app->running)
      out.push_back(path);
  }
  return out;
}

std::vector<std::string> BamfDbusDaemon::RunningApplicationsDesktopFiles() const
{
  std::vector<std::string> out;
  for (auto const& [path, app] : impl_->apps_by_path)
  {
    if (app->running && !app->desktop_file.empty())
      out.push_back(app->desktop_file);
  }
  return out;
}

std::vector<std::string> BamfDbusDaemon::WindowPaths() const
{
  std::vector<std::string> out;
  for (auto const& [xid, w] : impl_->windows_by_xid)
    out.push_back(w->path);
  return out;
}

std::vector<std::string> BamfDbusDaemon::ApplicationPaths() const
{
  std::vector<std::string> out;
  for (auto const& [path, app] : impl_->apps_by_path)
    out.push_back(path);
  return out;
}

std::string BamfDbusDaemon::ActiveWindowPath() const
{
  return impl_->active_win_path;
}

std::string BamfDbusDaemon::ActiveApplicationPath() const
{
  return impl_->active_app_path;
}

std::vector<std::string> BamfDbusDaemon::WindowStackForMonitor(std::int32_t monitor_id) const
{
  std::vector<std::string> out;
  for (std::uint32_t xid : impl_->tracker.GetStackingOrder())
  {
    auto it = impl_->windows_by_xid.find(xid);
    if (it != impl_->windows_by_xid.end() &&
        (monitor_id < 0 || it->second->tl.monitor == monitor_id))
    {
      out.push_back(it->second->path);
    }
  }
  return out;
}

void BamfDbusDaemon::RegisterFavorites(std::vector<std::string> const& favorites)
{
  for (auto const& fav : favorites)
  {
    if (fav.empty())
      continue;
    if (impl_->matcher.FindByDesktopFile(fav))
    {
      AppRecord* app = EnsureAppForDesktop(fav, "", "");
      app->favorite = true;
    }
  }
}

void BamfDbusDaemon::InsertDesktopFile(std::string const& path)
{
  impl_->matcher.InsertDesktopFile(path);
}

void BamfDbusDaemon::RegisterApplicationForPid(std::string const& desktop_file, std::int32_t pid)
{
  impl_->matcher.RegisterPidHint(pid, desktop_file);
}

} // namespace bamf
