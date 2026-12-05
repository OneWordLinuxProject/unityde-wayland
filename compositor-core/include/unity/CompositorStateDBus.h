#pragma once

#include <gio/gio.h>

#include "unity/WaylandWindowManager.h"

namespace unity
{

// Lightweight session D-Bus bridge exposing PID and stacking order
// for Wayland toplevels to bamfdaemon-wayland.
class CompositorStateDBus
{
public:
  explicit CompositorStateDBus(WaylandWindowManager& wm);
  ~CompositorStateDBus();

  bool Start();
  void Stop();
  void Pump();

  void NotifyStackingChanged();
  void NotifyWindowChanged(Window id);

private:
  static void OnMethodCall(GDBusConnection* conn,
                           gchar const* sender,
                           gchar const* object_path,
                           gchar const* interface_name,
                           gchar const* method_name,
                           GVariant* parameters,
                           GDBusMethodInvocation* invocation,
                           gpointer user_data);

  GVariant* BuildToplevelsVariant() const;
  GVariant* BuildStackingVariant() const;

  WaylandWindowManager& wm_;
  GDBusConnection* conn_ = nullptr;
  GDBusNodeInfo* introspection_ = nullptr;
  guint reg_id_ = 0;
  guint name_owner_id_ = 0;
};

} // namespace unity
