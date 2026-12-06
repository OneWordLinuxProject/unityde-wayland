#pragma once

#include <atomic>
#include <cstdint>
#include <gio/gio.h>
#include <memory>
#include <string>
#include <vector>

#include "nux/Geometry.h"
#include "nux/Signal.h"

namespace unity
{
namespace settings
{

struct IndicatorActionItem
{
  std::string id;
  std::string label;
  bool separator = false;
  bool enabled = true;
};

struct AudioState
{
  int volume_percent = 70;
  bool muted = false;
  std::string player_title;
  bool playing = false;

  std::string DynamicIcon() const
  {
    if (muted || volume_percent <= 0)
      return "audio-volume-muted-symbolic";
    if (volume_percent <= 33)
      return "audio-volume-low-symbolic";
    if (volume_percent <= 66)
      return "audio-volume-medium-symbolic";
    return "audio-volume-high-symbolic";
  }
};

struct WifiNetwork
{
  std::string ssid;
  int signal = 0;
  bool in_use = false;
  bool secured = false;
};

struct NetworkState
{
  bool wifi_enabled = true;
  std::string active_iface;
  std::vector<WifiNetwork> networks;
};

struct IndicatorEntry
{
  std::string id;          // "sound", "network", "power", "datetime", "session", or "sni:<name>"
  std::string icon_name;
  std::string label;
  std::string tooltip;
  bool is_sni = false;
  nux::Geometry hit_rect;
  std::vector<IndicatorActionItem> menu_items;
};

// Reads live Linux/sysfs + PipeWire/Pulse + NetworkManager + local time telemetry
AudioState ProbeAudioState();
bool SetAudioVolumePercent(int pct);
bool ToggleAudioMute();
bool TriggerMediaControl(std::string const& cmd);
NetworkState ProbeNetworkState();
bool SetWifiEnabled(bool enabled);
bool ConnectWifi(std::string const& ssid);
std::vector<IndicatorEntry> ProbeSystemIndicators(std::vector<std::string> const& sni_items);

// Hosts org.kde.StatusNotifierWatcher and org.unity7wayland.PanelService on session D-Bus
class PanelServiceDaemon
{
public:
  PanelServiceDaemon();
  ~PanelServiceDaemon();

  bool Start();
  void Stop();

  std::vector<IndicatorEntry> Snapshot() const;
  std::vector<std::string> RegisteredSniItems() const { return sni_items_; }

  void RegisterSniItem(std::string const& service_or_path);
  bool ActivateAction(std::string const& indicator_id, std::string const& action_id);

  nux::Signal<> changed;

private:
  static void OnSniMethodCall(GDBusConnection* conn,
                              gchar const* sender,
                              gchar const* object_path,
                              gchar const* interface_name,
                              gchar const* method_name,
                              GVariant* parameters,
                              GDBusMethodInvocation* invocation,
                              gpointer user_data);

  static void OnPanelMethodCall(GDBusConnection* conn,
                                gchar const* sender,
                                gchar const* object_path,
                                gchar const* interface_name,
                                gchar const* method_name,
                                GVariant* parameters,
                                GDBusMethodInvocation* invocation,
                                gpointer user_data);

  GDBusConnection* bus_ = nullptr;
  GDBusNodeInfo* sni_info_ = nullptr;
  GDBusNodeInfo* panel_info_ = nullptr;
  guint sni_reg_id_ = 0;
  guint sni_own_id_ = 0;
  guint panel_reg_id_ = 0;
  guint panel_own_id_ = 0;
  std::vector<std::string> sni_items_;
};

// Client consumed by PanelView (merges live telemetry & org.unity7wayland.PanelService SNIs)
class IndicatorClient
{
public:
  IndicatorClient();
  ~IndicatorClient();

  void Start();
  void Stop();
  void Refresh();

  std::vector<IndicatorEntry> const& Entries() const { return entries_; }
  AudioState const& Audio() const { return audio_; }
  NetworkState const& Network() const { return network_; }
  bool IsServiceConnected() const { return service_connected_; }

  void TriggerAction(std::string const& indicator_id, std::string const& action_id);
  void SetVolumePercent(int pct);
  void ToggleMute();
  void MediaControl(std::string const& cmd);
  void SetWifi(bool enabled);
  void ConnectToWifi(std::string const& ssid);

  nux::Signal<> changed;
  nux::Signal<> lock_requested;
  nux::Signal<> logout_requested;

private:
  struct AsyncProbeState
  {
    bool alive = true;
    std::atomic<bool> in_flight{false};
    std::atomic<bool> pending{false};
  };

  void StartAsyncFetch();
  void DispatchAsyncTelemetryProbe();

  GDBusConnection* bus_ = nullptr;
  GDBusProxy* proxy_ = nullptr;
  gulong sig_id_ = 0;
  gulong owner_id_ = 0;
  std::shared_ptr<bool> alive_;
  std::shared_ptr<AsyncProbeState> probe_state_;
  bool service_connected_ = false;
  std::vector<IndicatorEntry> entries_;
  AudioState audio_;
  NetworkState network_;
};

} // namespace settings
} // namespace unity
