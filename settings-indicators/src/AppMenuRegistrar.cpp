#include "unity/settings/AppMenuRegistrar.h"

#include <ctime>
#include <iostream>

namespace unity
{
namespace settings
{

namespace
{

constexpr gchar const kRegistrarXml[] = R"XML(
<node>
  <interface name="com.canonical.AppMenu.Registrar">
    <method name="RegisterWindow">
      <arg name="windowId" type="u" direction="in"/>
      <arg name="menuObjectPath" type="o" direction="in"/>
    </method>
    <method name="UnregisterWindow">
      <arg name="windowId" type="u" direction="in"/>
    </method>
    <method name="GetMenuForWindow">
      <arg name="windowId" type="u" direction="in"/>
      <arg name="service" type="s" direction="out"/>
      <arg name="menuObjectPath" type="o" direction="out"/>
    </method>
    <method name="GetMenus">
      <arg name="menus" type="a(uso)" direction="out"/>
    </method>
    <signal name="WindowRegistered">
      <arg name="windowId" type="u"/>
      <arg name="service" type="s"/>
      <arg name="menuObjectPath" type="o"/>
    </signal>
    <signal name="WindowUnregistered">
      <arg name="windowId" type="u"/>
    </signal>
  </interface>
</node>
)XML";

std::string StripMnemonic(std::string const& raw)
{
  std::string out;
  out.reserve(raw.size());
  for (std::size_t i = 0; i < raw.size(); ++i)
  {
    if (raw[i] == '_' && i + 1 < raw.size())
    {
      if (raw[i + 1] == '_')
      {
        out.push_back('_');
        ++i;
      }
      continue;
    }
    out.push_back(raw[i]);
  }
  return out;
}

void FlattenRecursive(DbusMenuItemNode const& node,
                      std::string const& prefix,
                      std::vector<FlattenedHudMenuCommand>& out)
{
  for (auto const& child : node.children)
  {
    if (!child.visible || child.type == "separator" || child.label.empty())
      continue;
    std::string path = prefix.empty() ? child.label : (prefix + " > " + child.label);
    if (child.children.empty())
    {
      if (child.enabled)
        out.push_back(FlattenedHudMenuCommand{child.id, path});
    }
    else
    {
      FlattenRecursive(child, path, out);
    }
  }
}

} // namespace

AppMenuRegistrar::AppMenuRegistrar() = default;

AppMenuRegistrar::~AppMenuRegistrar()
{
  Stop();
}

bool AppMenuRegistrar::Start(std::string const& bus_name)
{
  Stop();
  alive_ = std::make_shared<bool>(true);

  GError* err = nullptr;
  bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (!bus_)
  {
    if (err) g_error_free(err);
    return false;
  }

  introspection_ = g_dbus_node_info_new_for_xml(kRegistrarXml, &err);
  if (!introspection_)
  {
    if (err) g_error_free(err);
    Stop();
    return false;
  }

  static GDBusInterfaceVTable const kVTable = {
    &AppMenuRegistrar::OnMethodCall,
    nullptr,
    nullptr,
    {nullptr}
  };

  reg_id_ = g_dbus_connection_register_object(
    bus_,
    "/com/canonical/AppMenu/Registrar",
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

  own_id_ = g_bus_own_name_on_connection(
    bus_,
    bus_name.c_str(),
    G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT,
    nullptr, nullptr, nullptr, nullptr);

  return true;
}

void AppMenuRegistrar::Stop()
{
  if (alive_)
  {
    *alive_ = false;
    alive_.reset();
  }
  for (auto& [wid, reg] : windows_)
  {
    if (bus_ && reg.layout_sig_id)
      g_dbus_connection_signal_unsubscribe(bus_, reg.layout_sig_id);
    if (reg.name_watch_id)
      g_bus_unwatch_name(reg.name_watch_id);
  }
  windows_.clear();

  if (own_id_)
  {
    g_bus_unown_name(own_id_);
    own_id_ = 0;
  }
  if (bus_ && reg_id_)
  {
    g_dbus_connection_unregister_object(bus_, reg_id_);
    reg_id_ = 0;
  }
  if (introspection_)
  {
    g_dbus_node_info_unref(introspection_);
    introspection_ = nullptr;
  }
  if (bus_)
  {
    g_object_unref(bus_);
    bus_ = nullptr;
  }
}

void AppMenuRegistrar::RegisterExternalMenu(std::uint32_t window_id,
                                            std::string const& service,
                                            std::string const& object_path)
{
  auto it = windows_.find(window_id);
  if (it != windows_.end())
  {
    if (bus_ && it->second.layout_sig_id)
      g_dbus_connection_signal_unsubscribe(bus_, it->second.layout_sig_id);
    if (it->second.name_watch_id)
      g_bus_unwatch_name(it->second.name_watch_id);
  }

  WindowMenuReg& reg = windows_[window_id];
  reg.window_id = window_id;
  reg.service = service;
  reg.object_path = object_path;
  reg.has_tree = false;

  if (bus_)
  {
    struct SigCtx
    {
      AppMenuRegistrar* self;
      std::shared_ptr<bool> alive;
      std::uint32_t wid;
    };

    auto* sctx = new SigCtx{this, alive_, window_id};
    reg.layout_sig_id = g_dbus_connection_signal_subscribe(
      bus_,
      service.c_str(),
      "com.canonical.dbusmenu",
      "LayoutUpdated",
      object_path.c_str(),
      nullptr,
      G_DBUS_SIGNAL_FLAGS_NONE,
      +[](GDBusConnection*, gchar const*, gchar const*, gchar const*,
          gchar const*, GVariant*, gpointer ud) {
        auto* sc = static_cast<SigCtx*>(ud);
        if (*sc->alive)
          sc->self->FetchLayout(sc->wid);
      },
      sctx,
      +[](gpointer ud) { delete static_cast<SigCtx*>(ud); });

    auto* wctx = new SigCtx{this, alive_, window_id};
    reg.name_watch_id = g_bus_watch_name_on_connection(
      bus_,
      service.c_str(),
      G_BUS_NAME_WATCHER_FLAGS_NONE,
      nullptr,
      +[](GDBusConnection*, gchar const*, gpointer ud) {
        auto* wc = static_cast<SigCtx*>(ud);
        if (*wc->alive)
          wc->self->UnregisterWindow(wc->wid);
      },
      wctx,
      +[](gpointer ud) { delete static_cast<SigCtx*>(ud); });

    g_dbus_connection_emit_signal(
      bus_, nullptr, "/com/canonical/AppMenu/Registrar",
      "com.canonical.AppMenu.Registrar", "WindowRegistered",
      g_variant_new("(uso)", window_id, service.c_str(), object_path.c_str()),
      nullptr);

    FetchLayout(window_id);
  }
}

void AppMenuRegistrar::UnregisterWindow(std::uint32_t window_id)
{
  auto it = windows_.find(window_id);
  if (it == windows_.end())
    return;

  if (bus_ && it->second.layout_sig_id)
    g_dbus_connection_signal_unsubscribe(bus_, it->second.layout_sig_id);
  if (it->second.name_watch_id)
    g_bus_unwatch_name(it->second.name_watch_id);
  windows_.erase(it);

  if (bus_)
  {
    g_dbus_connection_emit_signal(
      bus_, nullptr, "/com/canonical/AppMenu/Registrar",
      "com.canonical.AppMenu.Registrar", "WindowUnregistered",
      g_variant_new("(u)", window_id), nullptr);
  }
  menu_updated.emit(window_id);
}

DbusMenuItemNode AppMenuRegistrar::ParseLayoutVariant(GVariant* item_tuple)
{
  DbusMenuItemNode node;
  if (!item_tuple)
    return node;

  gint32 id = 0;
  GVariant* props = nullptr;
  GVariant* children_var = nullptr;
  g_variant_get(item_tuple, "(i@a{sv}@av)", &id, &props, &children_var);
  node.id = id;

  if (props)
  {
    GVariantIter it;
    gchar const* key = nullptr;
    GVariant* val = nullptr;
    g_variant_iter_init(&it, props);
    while (g_variant_iter_next(&it, "{&sv}", &key, &val))
    {
      if (g_strcmp0(key, "label") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_STRING))
      {
        node.raw_label = g_variant_get_string(val, nullptr);
        node.label = StripMnemonic(node.raw_label);
      }
      else if (g_strcmp0(key, "type") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_STRING))
      {
        node.type = g_variant_get_string(val, nullptr);
      }
      else if (g_strcmp0(key, "enabled") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_BOOLEAN))
      {
        node.enabled = g_variant_get_boolean(val);
      }
      else if (g_strcmp0(key, "visible") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_BOOLEAN))
      {
        node.visible = g_variant_get_boolean(val);
      }
      g_variant_unref(val);
    }
    g_variant_unref(props);
  }

  if (children_var)
  {
    GVariantIter cit;
    GVariant* child_boxed = nullptr;
    g_variant_iter_init(&cit, children_var);
    while (g_variant_iter_next(&cit, "v", &child_boxed))
    {
      node.children.push_back(ParseLayoutVariant(child_boxed));
      g_variant_unref(child_boxed);
    }
    g_variant_unref(children_var);
  }

  return node;
}

void AppMenuRegistrar::FetchLayout(std::uint32_t window_id)
{
  if (!bus_)
    return;
  auto it = windows_.find(window_id);
  if (it == windows_.end())
    return;

  struct FetchCtx
  {
    AppMenuRegistrar* self;
    std::shared_ptr<bool> alive;
    std::uint32_t wid;
  };

  auto* ctx = new FetchCtx{this, alive_, window_id};
  GVariantBuilder props_builder;
  g_variant_builder_init(&props_builder, G_VARIANT_TYPE("as"));

  g_dbus_connection_call(
    bus_,
    it->second.service.c_str(),
    it->second.object_path.c_str(),
    "com.canonical.dbusmenu",
    "GetLayout",
    g_variant_new("(iias)", 0, -1, &props_builder),
    G_VARIANT_TYPE("(u(ia{sv}av))"),
    G_DBUS_CALL_FLAGS_NO_AUTO_START,
    300,
    nullptr,
    +[](GObject* src, GAsyncResult* res, gpointer ud) {
      auto* c = static_cast<FetchCtx*>(ud);
      GError* err = nullptr;
      GVariant* ret = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, &err);
      if (ret && *c->alive)
      {
        guint32 revision = 0;
        GVariant* layout_tuple = nullptr;
        g_variant_get(ret, "(u@(ia{sv}av))", &revision, &layout_tuple);
        if (layout_tuple)
        {
          if (auto wit = c->self->windows_.find(c->wid); wit != c->self->windows_.end())
          {
            wit->second.root = ParseLayoutVariant(layout_tuple);
            wit->second.has_tree = true;
            c->self->menu_updated.emit(c->wid);
          }
          g_variant_unref(layout_tuple);
        }
        g_variant_unref(ret);
      }
      else if (err)
      {
        g_error_free(err);
      }
      delete c;
    },
    ctx);
}

bool AppMenuRegistrar::HasMenuForWindow(std::uint32_t window_id) const
{
  auto it = windows_.find(window_id);
  return it != windows_.end() && it->second.has_tree && !it->second.root.children.empty();
}

DbusMenuItemNode const* AppMenuRegistrar::GetMenuTree(std::uint32_t window_id) const
{
  auto it = windows_.find(window_id);
  if (it == windows_.end() || !it->second.has_tree)
    return nullptr;
  return &it->second.root;
}

std::vector<FlattenedHudMenuCommand> AppMenuRegistrar::GetFlattenedCommands(std::uint32_t window_id) const
{
  std::vector<FlattenedHudMenuCommand> out;
  auto const* root = GetMenuTree(window_id);
  if (root)
    FlattenRecursive(*root, "", out);
  return out;
}

void AppMenuRegistrar::NotifyAboutToShow(std::uint32_t window_id, std::int32_t item_id)
{
  if (!bus_)
    return;
  auto it = windows_.find(window_id);
  if (it == windows_.end())
    return;

  g_dbus_connection_call(
    bus_, it->second.service.c_str(), it->second.object_path.c_str(),
    "com.canonical.dbusmenu", "AboutToShow",
    g_variant_new("(i)", item_id), G_VARIANT_TYPE("(b)"),
    G_DBUS_CALL_FLAGS_NO_AUTO_START, 150, nullptr, nullptr, nullptr);
}

void AppMenuRegistrar::ActivateItem(std::uint32_t window_id, std::int32_t item_id)
{
  if (!bus_)
    return;
  auto it = windows_.find(window_id);
  if (it == windows_.end())
    return;

  guint32 ts = static_cast<guint32>(std::time(nullptr));
  g_dbus_connection_call(
    bus_, it->second.service.c_str(), it->second.object_path.c_str(),
    "com.canonical.dbusmenu", "Event",
    g_variant_new("(isvu)", item_id, "clicked", g_variant_new_string(""), ts),
    nullptr,
    G_DBUS_CALL_FLAGS_NO_AUTO_START, 150, nullptr, nullptr, nullptr);
}

void AppMenuRegistrar::OnMethodCall(GDBusConnection* /*conn*/,
                                    gchar const* sender,
                                    gchar const* /*object_path*/,
                                    gchar const* /*interface_name*/,
                                    gchar const* method_name,
                                    GVariant* parameters,
                                    GDBusMethodInvocation* invocation,
                                    gpointer user_data)
{
  auto* self = static_cast<AppMenuRegistrar*>(user_data);

  if (g_strcmp0(method_name, "RegisterWindow") == 0)
  {
    guint32 wid = 0;
    gchar const* obj_path = nullptr;
    g_variant_get(parameters, "(u&o)", &wid, &obj_path);
    self->RegisterExternalMenu(wid, sender ? sender : "", obj_path ? obj_path : "/");
    g_dbus_method_invocation_return_value(invocation, nullptr);
  }
  else if (g_strcmp0(method_name, "UnregisterWindow") == 0)
  {
    guint32 wid = 0;
    g_variant_get(parameters, "(u)", &wid);
    self->UnregisterWindow(wid);
    g_dbus_method_invocation_return_value(invocation, nullptr);
  }
  else if (g_strcmp0(method_name, "GetMenuForWindow") == 0)
  {
    guint32 wid = 0;
    g_variant_get(parameters, "(u)", &wid);
    auto it = self->windows_.find(wid);
    if (it != self->windows_.end())
    {
      g_dbus_method_invocation_return_value(
        invocation,
        g_variant_new("(so)", it->second.service.c_str(), it->second.object_path.c_str()));
    }
    else
    {
      g_dbus_method_invocation_return_value(invocation, g_variant_new("(so)", "", "/"));
    }
  }
  else if (g_strcmp0(method_name, "GetMenus") == 0)
  {
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a(uso)"));
    for (auto const& [wid, reg] : self->windows_)
      g_variant_builder_add(&b, "(uso)", wid, reg.service.c_str(), reg.object_path.c_str());
    g_dbus_method_invocation_return_value(invocation, g_variant_new("(a(uso))", &b));
  }
  else
  {
    g_dbus_method_invocation_return_dbus_error(
      invocation, "org.freedesktop.DBus.Error.UnknownMethod", "Unknown method");
  }
}

} // namespace settings
} // namespace unity
