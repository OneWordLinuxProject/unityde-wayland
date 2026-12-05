#include "unity/settings/GSettingsSync.h"
#include "unity/settings/I18n.h"
#include "unity/settings/SystemIndicators.h"

#include <csignal>
#include <glib.h>
#include <iostream>

namespace
{
GMainLoop* g_loop = nullptr;

void OnSig(int)
{
  if (g_loop)
    g_main_loop_quit(g_loop);
}
} // namespace

int main()
{
  unity::i18n::Init();
  unity::settings::GSettingsSync gsettings;
  gsettings.Start();

  unity::settings::PanelServiceDaemon daemon;
  if (!daemon.Start())
  {
    std::cerr << "[FAIL] unity-panel-service-wayland could not acquire session D-Bus\n";
    return 1;
  }

  gsettings.changed.connect([&](unity::settings::UnitySettingsState const&) {
    if (GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr))
    {
      g_dbus_connection_emit_signal(
        bus, nullptr, "/org/unity7wayland/PanelService",
        "org.unity7wayland.PanelService", "IndicatorsChanged", nullptr, nullptr);
      g_object_unref(bus);
    }
    daemon.changed.emit();
  });

  std::cout << "[INFO] unity-panel-service-wayland active on org.kde.StatusNotifierWatcher & org.unity7wayland.PanelService\n";
  std::cout.flush();

  g_loop = g_main_loop_new(nullptr, FALSE);
  std::signal(SIGINT, OnSig);
  std::signal(SIGTERM, OnSig);

  // Refresh clock/telemetry every 15s and notify panel
  g_timeout_add_seconds(15, +[](gpointer ud) -> gboolean {
    static_cast<unity::settings::PanelServiceDaemon*>(ud)->changed.emit();
    return G_SOURCE_CONTINUE;
  }, &daemon);

  g_main_loop_run(g_loop);
  daemon.Stop();
  g_main_loop_unref(g_loop);
  return 0;
}
