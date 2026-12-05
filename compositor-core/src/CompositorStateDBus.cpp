#include "unity/CompositorStateDBus.h"

#include <iostream>

namespace unity
{
namespace
{

constexpr gchar const kIntrospectionXml[] = R"XML(
<node>
  <interface name="org.unity7wayland.CompositorState">
    <method name="GetToplevels">
      <arg name="toplevels" type="a(utssbbbi)" direction="out"/>
    </method>
    <method name="GetStackingOrder">
      <arg name="window_ids" type="au" direction="out"/>
    </method>
    <method name="GetWorkarea">
      <arg name="x" type="i" direction="out"/>
      <arg name="y" type="i" direction="out"/>
      <arg name="width" type="i" direction="out"/>
      <arg name="height" type="i" direction="out"/>
    </method>
    <signal name="StackingOrderChanged"/>
    <signal name="WindowMetadataChanged">
      <arg name="window_id" type="u"/>
      <arg name="pid" type="i"/>
      <arg name="app_id" type="s"/>
      <arg name="title" type="s"/>
    </signal>
  </interface>
</node>
)XML";

} // namespace

CompositorStateDBus::CompositorStateDBus(WaylandWindowManager& wm)
  : wm_(wm)
{}

CompositorStateDBus::~CompositorStateDBus()
{
  Stop();
}

bool CompositorStateDBus::Start()
{
  GError* err = nullptr;
  conn_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (!conn_)
  {
    if (err)
    {
      // Non-fatal: compositor may run without a session D-Bus in bare smoke tests
      std::cerr << "[WARN] CompositorStateDBus session bus unavailable: " << err->message << "\n";
      g_error_free(err);
    }
    return false;
  }

  introspection_ = g_dbus_node_info_new_for_xml(kIntrospectionXml, &err);
  if (!introspection_)
  {
    if (err) g_error_free(err);
    Stop();
    return false;
  }

  static GDBusInterfaceVTable const kVTable = {
    .method_call = &CompositorStateDBus::OnMethodCall,
    .get_property = nullptr,
    .set_property = nullptr,
    .padding = {nullptr}
  };

  reg_id_ = g_dbus_connection_register_object(
    conn_,
    "/org/unity7wayland/CompositorState",
    introspection_->interfaces[0],
    &kVTable,
    this,
    nullptr,
    &err);

  if (reg_id_ == 0)
  {
    if (err) g_error_free(err);
    Stop();
    return false;
  }

  name_owner_id_ = g_bus_own_name_on_connection(
    conn_,
    "org.unity7wayland.CompositorState",
    G_BUS_NAME_OWNER_FLAGS_REPLACE,
    nullptr, nullptr, nullptr, nullptr);

  wm_.window_mapped.connect([this](Window id) {
    NotifyWindowChanged(id);
    NotifyStackingChanged();
  });
  wm_.window_unmapped.connect([this](Window) { NotifyStackingChanged(); });
  wm_.window_focus_changed.connect([this](Window id) {
    NotifyWindowChanged(id);
    NotifyStackingChanged();
  });
  wm_.window_maximized.connect([this](Window id) { NotifyWindowChanged(id); });
  wm_.window_restored.connect([this](Window id) { NotifyWindowChanged(id); });
  wm_.window_minimized.connect([this](Window id) { NotifyWindowChanged(id); });
  wm_.window_unminimized.connect([this](Window id) { NotifyWindowChanged(id); });

  return true;
}

void CompositorStateDBus::Stop()
{
  if (name_owner_id_ != 0)
  {
    g_bus_unown_name(name_owner_id_);
    name_owner_id_ = 0;
  }
  if (conn_ && reg_id_ != 0)
  {
    g_dbus_connection_unregister_object(conn_, reg_id_);
    reg_id_ = 0;
  }
  if (introspection_)
  {
    g_dbus_node_info_unref(introspection_);
    introspection_ = nullptr;
  }
  if (conn_)
  {
    g_object_unref(conn_);
    conn_ = nullptr;
  }
}

void CompositorStateDBus::Pump()
{
  while (g_main_context_pending(nullptr))
    g_main_context_iteration(nullptr, FALSE);
}

void CompositorStateDBus::NotifyStackingChanged()
{
  if (!conn_)
    return;
  g_dbus_connection_emit_signal(
    conn_, nullptr,
    "/org/unity7wayland/CompositorState",
    "org.unity7wayland.CompositorState",
    "StackingOrderChanged",
    nullptr, nullptr);
  g_dbus_connection_flush_sync(conn_, nullptr, nullptr);
}

void CompositorStateDBus::NotifyWindowChanged(Window id)
{
  if (!conn_ || id == 0)
    return;
  std::string app_id = wm_.GetWindowAppId(id);
  std::string title = wm_.GetWindowName(id);
  std::int32_t pid = wm_.GetWindowPid(id);

  g_dbus_connection_emit_signal(
    conn_, nullptr,
    "/org/unity7wayland/CompositorState",
    "org.unity7wayland.CompositorState",
    "WindowMetadataChanged",
    g_variant_new("(uiss)", static_cast<guint32>(id), static_cast<gint32>(pid),
                  app_id.c_str(), title.c_str()),
    nullptr);
}

GVariant* CompositorStateDBus::BuildToplevelsVariant() const
{
  GVariantBuilder builder;
  g_variant_builder_init(&builder, G_VARIANT_TYPE("a(utssbbbi)"));

  Window active = wm_.GetActiveWindow();
  for (Window id : wm_.GetWindowsInStackingOrder())
  {
    if (!wm_.IsWindowMapped(id))
      continue;
    std::string app_id = wm_.GetWindowAppId(id);
    std::string title = wm_.GetWindowName(id);
    std::int32_t pid = wm_.GetWindowPid(id);
    g_variant_builder_add(&builder, "(utssbbbi)",
                          static_cast<guint32>(id),
                          static_cast<guint64>(id),
                          app_id.c_str(),
                          title.c_str(),
                          id == active,
                          wm_.IsWindowMaximized(id),
                          wm_.IsWindowMinimized(id),
                          static_cast<gint32>(pid));
  }
  return g_variant_new("(a(utssbbbi))", &builder);
}

GVariant* CompositorStateDBus::BuildStackingVariant() const
{
  GVariantBuilder builder;
  g_variant_builder_init(&builder, G_VARIANT_TYPE("au"));
  for (Window id : wm_.GetWindowsInStackingOrder())
  {
    if (wm_.IsWindowMapped(id))
      g_variant_builder_add(&builder, "u", static_cast<guint32>(id));
  }
  return g_variant_new("(au)", &builder);
}

void CompositorStateDBus::OnMethodCall(GDBusConnection*,
                                       gchar const*,
                                       gchar const*,
                                       gchar const*,
                                       gchar const* method_name,
                                       GVariant*,
                                       GDBusMethodInvocation* invocation,
                                       gpointer user_data)
{
  auto* self = static_cast<CompositorStateDBus*>(user_data);
  if (g_strcmp0(method_name, "GetToplevels") == 0)
  {
    g_dbus_method_invocation_return_value(invocation, self->BuildToplevelsVariant());
  }
  else if (g_strcmp0(method_name, "GetStackingOrder") == 0)
  {
    g_dbus_method_invocation_return_value(invocation, self->BuildStackingVariant());
  }
  else if (g_strcmp0(method_name, "GetWorkarea") == 0)
  {
    auto wa = self->wm_.GetWorkAreaGeometry();
    g_dbus_method_invocation_return_value(
      invocation, g_variant_new("(iiii)", wa.x, wa.y, wa.width, wa.height));
  }
  else
  {
    g_dbus_method_invocation_return_dbus_error(
      invocation, "org.freedesktop.DBus.Error.UnknownMethod", "Unknown method");
  }
}

} // namespace unity
