#pragma once

#include <cstdint>
#include <gio/gio.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "nux/Signal.h"

namespace unity
{
namespace settings
{

struct DbusMenuItemNode
{
  std::int32_t id = 0;
  std::string label;        // mnemonic '_' stripped for display
  std::string raw_label;
  std::string type;         // "standard" or "separator"
  std::string shortcut;
  bool enabled = true;
  bool visible = true;
  std::vector<DbusMenuItemNode> children;
};

struct FlattenedHudMenuCommand
{
  std::int32_t item_id = 0;
  std::string command_path; // e.g. "File > Save As..."
};

// Implements com.canonical.AppMenu.Registrar (/com/canonical/AppMenu/Registrar)
// and queries registered applications' com.canonical.dbusmenu trees asynchronously.
class AppMenuRegistrar
{
public:
  AppMenuRegistrar();
  ~AppMenuRegistrar();

  bool Start(std::string const& bus_name = "com.canonical.AppMenu.Registrar");
  void Stop();

  bool IsRunning() const { return bus_ != nullptr && reg_id_ != 0; }
  bool HasMenuForWindow(std::uint32_t window_id) const;

  DbusMenuItemNode const* GetMenuTree(std::uint32_t window_id) const;
  std::vector<FlattenedHudMenuCommand> GetFlattenedCommands(std::uint32_t window_id) const;

  // Sends com.canonical.dbusmenu.AboutToShow or Event("clicked", ...) asynchronously
  void NotifyAboutToShow(std::uint32_t window_id, std::int32_t item_id);
  void ActivateItem(std::uint32_t window_id, std::int32_t item_id);

  // Test/local helper: manually inject or register a window menu
  void RegisterExternalMenu(std::uint32_t window_id,
                            std::string const& service,
                            std::string const& object_path);
  void UnregisterWindow(std::uint32_t window_id);

  nux::Signal<std::uint32_t /*window_id*/> menu_updated;

private:
  struct WindowMenuReg
  {
    std::uint32_t window_id = 0;
    std::string service;
    std::string object_path;
    DbusMenuItemNode root;
    bool has_tree = false;
    guint layout_sig_id = 0;
    guint name_watch_id = 0;
  };

  void FetchLayout(std::uint32_t window_id);
  static DbusMenuItemNode ParseLayoutVariant(GVariant* item_tuple);

  static void OnMethodCall(GDBusConnection* conn,
                           gchar const* sender,
                           gchar const* object_path,
                           gchar const* interface_name,
                           gchar const* method_name,
                           GVariant* parameters,
                           GDBusMethodInvocation* invocation,
                           gpointer user_data);

  GDBusConnection* bus_ = nullptr;
  GDBusNodeInfo* introspection_ = nullptr;
  guint reg_id_ = 0;
  guint own_id_ = 0;
  std::shared_ptr<bool> alive_;
  std::unordered_map<std::uint32_t, WindowMenuReg> windows_;
};

} // namespace settings
} // namespace unity
