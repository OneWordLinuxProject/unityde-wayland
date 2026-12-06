#include "unity/settings/SystemIndicators.h"
#include "unity/settings/GSettingsSync.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <pwd.h>
#include <sstream>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

namespace unity
{
namespace settings
{

namespace
{

constexpr gchar const kSniWatcherXml[] = R"XML(
<node>
  <interface name="org.kde.StatusNotifierWatcher">
    <method name="RegisterStatusNotifierItem">
      <arg name="service" type="s" direction="in"/>
    </method>
    <method name="RegisterStatusNotifierHost">
      <arg name="service" type="s" direction="in"/>
    </method>
    <property name="RegisteredStatusNotifierItems" type="as" access="read"/>
    <property name="IsStatusNotifierHostRegistered" type="b" access="read"/>
    <property name="ProtocolVersion" type="i" access="read"/>
    <signal name="StatusNotifierItemRegistered">
      <arg name="service" type="s"/>
    </signal>
    <signal name="StatusNotifierItemUnregistered">
      <arg name="service" type="s"/>
    </signal>
  </interface>
</node>
)XML";

constexpr gchar const kPanelServiceXml[] = R"XML(
<node>
  <interface name="org.unity7wayland.PanelService">
    <method name="GetIndicators">
      <arg name="indicators" type="a(ssssba(ssbb))" direction="out"/>
    </method>
    <method name="ActivateIndicatorAction">
      <arg name="indicator_id" type="s" direction="in"/>
      <arg name="action_id" type="s" direction="in"/>
      <arg name="handled" type="b" direction="out"/>
    </method>
    <signal name="IndicatorsChanged"/>
  </interface>
</node>
)XML";

std::string ReadSysFile(fs::path const& p)
{
  std::ifstream ifs(p);
  if (!ifs)
    return "";
  std::string line;
  std::getline(ifs, line);
  return line;
}

std::string BuildMonthHeader()
{
  std::time_t now = std::time(nullptr);
  std::tm tm_now{};
  localtime_r(&now, &tm_now);
  return i18n::FormatCalendarFullDate(tm_now);
}

bool RunCommandCapture(std::string const& cmd, std::string& output)
{
  FILE* fp = popen(cmd.c_str(), "r");
  if (!fp)
    return false;
  output.clear();
  char buf[512];
  while (fgets(buf, sizeof(buf), fp) != nullptr)
    output += buf;
  int rc = pclose(fp);
  return rc == 0;
}

void SpawnFirstSettingTool(std::vector<std::vector<char const*>> const& candidates)
{
  for (auto const& argv : candidates)
  {
    if (argv.empty() || !argv[0])
      continue;
    gchar* found = g_find_program_in_path(argv[0]);
    if (!found)
      continue;
    g_free(found);
    std::vector<gchar*> mut;
    for (char const* a : argv)
      mut.push_back(a ? g_strdup(a) : nullptr);
    GError* err = nullptr;
    gboolean ok = g_spawn_async(nullptr, mut.data(), nullptr, G_SPAWN_SEARCH_PATH,
                                nullptr, nullptr, nullptr, &err);
    for (gchar* p : mut)
      g_free(p);
    if (err) g_error_free(err);
    if (ok)
      return;
  }
}

} // namespace

AudioState ProbeAudioState()
{
  AudioState st;
  gchar* wpctl = g_find_program_in_path("wpctl");
  if (wpctl)
  {
    g_free(wpctl);
    std::string out;
    if (RunCommandCapture("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null", out))
    {
      // Format: "Volume: 0.72" or "Volume: 0.72 [MUTED]"
      st.muted = (out.find("MUTED") != std::string::npos);
      std::size_t colon = out.find(':');
      if (colon != std::string::npos)
      {
        double val = std::strtod(out.c_str() + colon + 1, nullptr);
        st.volume_percent = std::clamp(static_cast<int>(val * 100.0 + 0.5), 0, 150);
      }
    }
  }
  else if (gchar* pactl = g_find_program_in_path("pactl"))
  {
    g_free(pactl);
    std::string out;
    if (RunCommandCapture("pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null", out))
    {
      std::size_t pct_pos = out.find('%');
      if (pct_pos != std::string::npos && pct_pos > 0)
      {
        std::size_t start = pct_pos;
        while (start > 0 && std::isdigit(static_cast<unsigned char>(out[start - 1])))
          --start;
        if (start < pct_pos)
          st.volume_percent = std::clamp(std::atoi(out.substr(start, pct_pos - start).c_str()), 0, 150);
      }
    }
    if (RunCommandCapture("pactl get-sink-mute @DEFAULT_SINK@ 2>/dev/null", out))
      st.muted = (out.find("yes") != std::string::npos);
  }

  if (gchar* pctl = g_find_program_in_path("playerctl"))
  {
    g_free(pctl);
    std::string status;
    if (RunCommandCapture("playerctl status 2>/dev/null", status))
      st.playing = (status.find("Playing") != std::string::npos);
    std::string meta;
    if (RunCommandCapture("playerctl metadata --format '{{artist}} - {{title}}' 2>/dev/null", meta))
    {
      while (!meta.empty() && (meta.back() == '\n' || meta.back() == '\r'))
        meta.pop_back();
      if (meta == " - ")
        meta.clear();
      st.player_title = meta;
    }
  }

  return st;
}

bool SetAudioVolumePercent(int pct)
{
  pct = std::clamp(pct, 0, 100);
  if (gchar* wpctl = g_find_program_in_path("wpctl"))
  {
    g_free(wpctl);
    std::string cmd = "wpctl set-volume @DEFAULT_AUDIO_SINK@ " + std::to_string(pct) + "%";
    return g_spawn_command_line_async(cmd.c_str(), nullptr) != FALSE;
  }
  if (gchar* pactl = g_find_program_in_path("pactl"))
  {
    g_free(pactl);
    std::string cmd = "pactl set-sink-volume @DEFAULT_SINK@ " + std::to_string(pct) + "%";
    return g_spawn_command_line_async(cmd.c_str(), nullptr) != FALSE;
  }
  return false;
}

bool ToggleAudioMute()
{
  if (gchar* wpctl = g_find_program_in_path("wpctl"))
  {
    g_free(wpctl);
    return g_spawn_command_line_async("wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle", nullptr) != FALSE;
  }
  if (gchar* pactl = g_find_program_in_path("pactl"))
  {
    g_free(pactl);
    return g_spawn_command_line_async("pactl set-sink-mute @DEFAULT_SINK@ toggle", nullptr) != FALSE;
  }
  return false;
}

bool TriggerMediaControl(std::string const& cmd)
{
  gchar* pctl = g_find_program_in_path("playerctl");
  if (!pctl)
    return false;
  g_free(pctl);
  std::string line;
  if (cmd == "prev")
    line = "playerctl previous";
  else if (cmd == "next")
    line = "playerctl next";
  else
    line = "playerctl play-pause";
  return g_spawn_command_line_async(line.c_str(), nullptr) != FALSE;
}

NetworkState ProbeNetworkState()
{
  NetworkState net;
  std::error_code ec;
  for (auto const& e : fs::directory_iterator("/sys/class/net", ec))
  {
    if (ec) break;
    std::string name = e.path().filename().string();
    if (name == "lo") continue;
    if (ReadSysFile(e.path() / "operstate") == "up")
    {
      net.active_iface = name;
      break;
    }
  }

  gchar* nmcli = g_find_program_in_path("nmcli");
  if (nmcli)
  {
    g_free(nmcli);
    std::string radio;
    if (RunCommandCapture("nmcli radio wifi 2>/dev/null", radio))
      net.wifi_enabled = (radio.find("enabled") != std::string::npos);

    std::string list;
    if (net.wifi_enabled &&
        RunCommandCapture("nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list --rescan no 2>/dev/null", list))
    {
      std::istringstream iss(list);
      std::string line;
      while (std::getline(iss, line) && net.networks.size() < 6)
      {
        std::vector<std::string> cols;
        std::size_t start = 0;
        while (cols.size() < 4)
        {
          std::size_t pos = line.find(':', start);
          if (pos == std::string::npos || cols.size() == 3)
          {
            cols.push_back(line.substr(start));
            break;
          }
          cols.push_back(line.substr(start, pos - start));
          start = pos + 1;
        }
        if (cols.size() >= 3 && !cols[1].empty())
        {
          WifiNetwork w;
          w.in_use = (cols[0] == "*");
          w.ssid = cols[1];
          w.signal = std::clamp(std::atoi(cols[2].c_str()), 0, 100);
          w.secured = (cols.size() >= 4 && !cols[3].empty() && cols[3] != "--");
          net.networks.push_back(std::move(w));
        }
      }
    }
  }
  return net;
}

bool SetWifiEnabled(bool enabled)
{
  gchar* nmcli = g_find_program_in_path("nmcli");
  if (!nmcli)
    return false;
  g_free(nmcli);
  return g_spawn_command_line_async(enabled ? "nmcli radio wifi on" : "nmcli radio wifi off", nullptr) != FALSE;
}

bool ConnectWifi(std::string const& ssid)
{
  if (ssid.empty())
    return false;
  gchar* nmcli = g_find_program_in_path("nmcli");
  if (!nmcli)
    return false;
  g_free(nmcli);
  gchar* argv[] = {const_cast<gchar*>("nmcli"), const_cast<gchar*>("dev"),
                   const_cast<gchar*>("wifi"), const_cast<gchar*>("connect"),
                   const_cast<gchar*>(ssid.c_str()), nullptr};
  return g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH,
                       nullptr, nullptr, nullptr, nullptr) != FALSE;
}

std::vector<IndicatorEntry> BuildIndicatorsFromAudio(AudioState const& audio,
                                                    std::vector<std::string> const& sni_items);

std::vector<IndicatorEntry> ProbeSystemIndicators(std::vector<std::string> const& sni_items)
{
  return BuildIndicatorsFromAudio(ProbeAudioState(), sni_items);
}

// ---------- PanelServiceDaemon ----------

PanelServiceDaemon::PanelServiceDaemon() = default;

PanelServiceDaemon::~PanelServiceDaemon()
{
  Stop();
}

bool PanelServiceDaemon::Start()
{
  Stop();
  GError* err = nullptr;
  bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (!bus_)
  {
    if (err) g_error_free(err);
    return false;
  }

  sni_info_ = g_dbus_node_info_new_for_xml(kSniWatcherXml, &err);
  panel_info_ = g_dbus_node_info_new_for_xml(kPanelServiceXml, &err);
  if (!sni_info_ || !panel_info_)
  {
    if (err) g_error_free(err);
    Stop();
    return false;
  }

  static GDBusInterfaceVTable const kSniVTable = {
    &PanelServiceDaemon::OnSniMethodCall,
    +[](GDBusConnection*, gchar const*, gchar const*, gchar const*,
        gchar const* prop, GError**, gpointer ud) -> GVariant* {
      auto* self = static_cast<PanelServiceDaemon*>(ud);
      if (g_strcmp0(prop, "RegisteredStatusNotifierItems") == 0)
      {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("as"));
        for (auto const& s : self->sni_items_)
          g_variant_builder_add(&b, "s", s.c_str());
        return g_variant_builder_end(&b);
      }
      if (g_strcmp0(prop, "IsStatusNotifierHostRegistered") == 0)
        return g_variant_new_boolean(TRUE);
      if (g_strcmp0(prop, "ProtocolVersion") == 0)
        return g_variant_new_int32(0);
      return nullptr;
    },
    nullptr,
    {nullptr}
  };

  static GDBusInterfaceVTable const kPanelVTable = {
    &PanelServiceDaemon::OnPanelMethodCall, nullptr, nullptr, {nullptr}
  };

  sni_reg_id_ = g_dbus_connection_register_object(
    bus_, "/StatusNotifierWatcher", sni_info_->interfaces[0], &kSniVTable, this, nullptr, &err);
  panel_reg_id_ = g_dbus_connection_register_object(
    bus_, "/org/unity7wayland/PanelService", panel_info_->interfaces[0], &kPanelVTable, this, nullptr, &err);

  if (!sni_reg_id_ || !panel_reg_id_)
  {
    if (err) g_error_free(err);
    Stop();
    return false;
  }

  sni_own_id_ = g_bus_own_name_on_connection(
    bus_, "org.kde.StatusNotifierWatcher", G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT,
    nullptr, nullptr, nullptr, nullptr);
  panel_own_id_ = g_bus_own_name_on_connection(
    bus_, "org.unity7wayland.PanelService", G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT,
    nullptr, nullptr, nullptr, nullptr);

  return true;
}

void PanelServiceDaemon::Stop()
{
  if (sni_own_id_) { g_bus_unown_name(sni_own_id_); sni_own_id_ = 0; }
  if (panel_own_id_) { g_bus_unown_name(panel_own_id_); panel_own_id_ = 0; }
  if (bus_ && sni_reg_id_) { g_dbus_connection_unregister_object(bus_, sni_reg_id_); sni_reg_id_ = 0; }
  if (bus_ && panel_reg_id_) { g_dbus_connection_unregister_object(bus_, panel_reg_id_); panel_reg_id_ = 0; }
  if (sni_info_) { g_dbus_node_info_unref(sni_info_); sni_info_ = nullptr; }
  if (panel_info_) { g_dbus_node_info_unref(panel_info_); panel_info_ = nullptr; }
  if (bus_) { g_object_unref(bus_); bus_ = nullptr; }
}

std::vector<IndicatorEntry> PanelServiceDaemon::Snapshot() const
{
  return ProbeSystemIndicators(sni_items_);
}

void PanelServiceDaemon::RegisterSniItem(std::string const& service_or_path)
{
  if (service_or_path.empty())
    return;
  if (std::find(sni_items_.begin(), sni_items_.end(), service_or_path) == sni_items_.end())
  {
    sni_items_.push_back(service_or_path);
    if (bus_)
    {
      g_dbus_connection_emit_signal(
        bus_, nullptr, "/StatusNotifierWatcher",
        "org.kde.StatusNotifierWatcher", "StatusNotifierItemRegistered",
        g_variant_new("(s)", service_or_path.c_str()), nullptr);
      g_dbus_connection_emit_signal(
        bus_, nullptr, "/org/unity7wayland/PanelService",
        "org.unity7wayland.PanelService", "IndicatorsChanged", nullptr, nullptr);
    }
    changed.emit();
  }
}

bool PanelServiceDaemon::ActivateAction(std::string const& indicator_id, std::string const& action_id)
{
  if (indicator_id == "sound")
  {
    if (action_id == "vol_up")
      g_spawn_command_line_async("wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%+", nullptr);
    else if (action_id == "vol_down")
      g_spawn_command_line_async("wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-", nullptr);
    else if (action_id == "mute")
      ToggleAudioMute();
    else if (action_id == "settings")
      SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "sound", nullptr}});
    return true;
  }
  if (indicator_id == "network")
  {
    if (action_id == "vpn")
      SpawnFirstSettingTool({{"nm-connection-editor", nullptr}, {"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "network", nullptr}});
    else if (action_id == "settings")
      SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "network", nullptr}, {"nm-connection-editor", nullptr}});
    return true;
  }
  if (indicator_id == "power")
  {
    if (action_id == "settings")
      SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "power", nullptr}});
    return true;
  }
  if (indicator_id == "datetime")
  {
    if (action_id == "settings")
      SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "datetime", nullptr}});
    return true;
  }
  if (indicator_id == "session")
  {
    if (action_id == "settings" || action_id == "about")
    {
      std::string sb = UnitySettingsState::ResolveSettingsBinaryPath();
      char const* panel_arg = (action_id == "about") ? "--panel" : nullptr;
      char const* panel_val = (action_id == "about") ? "about" : nullptr;
      SpawnFirstSettingTool({{sb.c_str(), panel_arg, panel_val, nullptr}, {"gnome-control-center", nullptr}});
    }
    else if (action_id == "suspend")
      g_spawn_command_line_async("systemctl suspend", nullptr);
    else if (action_id == "restart")
      g_spawn_command_line_async("systemctl reboot", nullptr);
    else if (action_id == "shutdown")
      g_spawn_command_line_async("systemctl poweroff", nullptr);
    return true;
  }
  return true;
}

void PanelServiceDaemon::OnSniMethodCall(GDBusConnection*, gchar const* sender, gchar const*,
                                         gchar const*, gchar const* method, GVariant* params,
                                         GDBusMethodInvocation* inv, gpointer ud)
{
  auto* self = static_cast<PanelServiceDaemon*>(ud);
  if (g_strcmp0(method, "RegisterStatusNotifierItem") == 0)
  {
    gchar const* svc = nullptr;
    g_variant_get(params, "(&s)", &svc);
    std::string id = (svc && *svc) ? svc : (sender ? sender : "");
    self->RegisterSniItem(id);
    g_dbus_method_invocation_return_value(inv, nullptr);
  }
  else if (g_strcmp0(method, "RegisterStatusNotifierHost") == 0)
  {
    g_dbus_method_invocation_return_value(inv, nullptr);
  }
  else
  {
    g_dbus_method_invocation_return_dbus_error(
      inv, "org.freedesktop.DBus.Error.UnknownMethod", "Unknown SNI method");
  }
}

void PanelServiceDaemon::OnPanelMethodCall(GDBusConnection*, gchar const*, gchar const*,
                                           gchar const*, gchar const* method, GVariant* params,
                                           GDBusMethodInvocation* inv, gpointer ud)
{
  auto* self = static_cast<PanelServiceDaemon*>(ud);
  if (g_strcmp0(method, "GetIndicators") == 0)
  {
    auto list = self->Snapshot();
    GVariantBuilder root;
    g_variant_builder_init(&root, G_VARIANT_TYPE("a(ssssba(ssbb))"));
    for (auto const& ind : list)
    {
      GVariantBuilder items;
      g_variant_builder_init(&items, G_VARIANT_TYPE("a(ssbb)"));
      for (auto const& mi : ind.menu_items)
        g_variant_builder_add(&items, "(ssbb)", mi.id.c_str(), mi.label.c_str(), mi.separator, mi.enabled);
      g_variant_builder_add(&root, "(ssssba(ssbb))",
                            ind.id.c_str(), ind.icon_name.c_str(),
                            ind.label.c_str(), ind.tooltip.c_str(),
                            ind.is_sni, &items);
    }
    g_dbus_method_invocation_return_value(inv, g_variant_new("(a(ssssba(ssbb)))", &root));
  }
  else if (g_strcmp0(method, "ActivateIndicatorAction") == 0)
  {
    gchar const* iid = nullptr;
    gchar const* aid = nullptr;
    g_variant_get(params, "(&s&s)", &iid, &aid);
    bool ok = self->ActivateAction(iid ? iid : "", aid ? aid : "");
    g_dbus_method_invocation_return_value(inv, g_variant_new("(b)", ok));
  }
  else
  {
    g_dbus_method_invocation_return_dbus_error(
      inv, "org.freedesktop.DBus.Error.UnknownMethod", "Unknown method");
  }
}

// ---------- IndicatorClient ----------

std::vector<IndicatorEntry> BuildIndicatorsFromAudio(AudioState const& audio,
                                                    std::vector<std::string> const& sni_items)
{
  i18n::Init();
  std::vector<IndicatorEntry> out;

  for (std::size_t i = 0; i < sni_items.size(); ++i)
  {
    IndicatorEntry sni;
    sni.id = "sni:" + std::to_string(i);
    sni.icon_name = "application-x-executable";
    sni.tooltip = sni_items[i];
    sni.is_sni = true;
    sni.menu_items = {
      {"activate", sni_items[i], false, true},
      {"sep", "", true, false},
      {"dismiss", i18n::Tr("Hide Tray Item"), false, true},
    };
    out.push_back(std::move(sni));
  }

  {
    IndicatorEntry sound;
    sound.id = "sound";
    sound.icon_name = audio.DynamicIcon();
    sound.tooltip = i18n::IsTurkish()
      ? ("Ses: %" + std::to_string(audio.volume_percent))
      : ("Volume: " + std::to_string(audio.volume_percent) + "%");
    sound.menu_items = {
      {"mute", audio.muted ? i18n::Tr("Unmute") : i18n::Tr("Mute"), false, true},
      {"vol_up", i18n::Tr("Volume Up (+5%)"), false, true},
      {"vol_down", i18n::Tr("Volume Down (-5%)"), false, true},
      {"sep1", "", true, false},
      {"settings", i18n::Tr("Sound Settings..."), false, true},
    };
    out.push_back(std::move(sound));
  }

  {
    IndicatorEntry net;
    net.id = "network";
    std::string active_iface = i18n::Tr("Offline");
    std::string icon = "network-offline-symbolic";
    std::error_code ec;
    for (auto const& e : fs::directory_iterator("/sys/class/net", ec))
    {
      if (ec) break;
      std::string name = e.path().filename().string();
      if (name == "lo") continue;
      std::string state = ReadSysFile(e.path() / "operstate");
      if (state == "up")
      {
        active_iface = name + (i18n::IsTurkish() ? " (Bağlı)" : " (Connected)");
        if (name.rfind("wl", 0) == 0)
          icon = "network-wireless-signal-excellent-symbolic";
        else
          icon = "network-wired-symbolic";
        break;
      }
    }
    net.icon_name = icon;
    net.tooltip = active_iface;
    net.menu_items = {
      {"status", active_iface, false, false},
      {"sep1", "", true, false},
      {"vpn", i18n::Tr("VPN Connections"), false, true},
      {"settings", i18n::Tr("Network Settings..."), false, true},
    };
    out.push_back(std::move(net));
  }

  {
    IndicatorEntry pwr;
    pwr.id = "power";
    int cap = 100;
    std::string status = "AC Power";
    bool found_bat = false;
    std::error_code ec;
    for (auto const& e : fs::directory_iterator("/sys/class/power_supply", ec))
    {
      if (ec) break;
      std::string name = e.path().filename().string();
      if (name.rfind("BAT", 0) == 0)
      {
        std::string c = ReadSysFile(e.path() / "capacity");
        std::string s = ReadSysFile(e.path() / "status");
        if (!c.empty()) cap = std::clamp(std::atoi(c.c_str()), 0, 100);
        if (!s.empty()) status = s;
        found_bat = true;
        break;
      }
    }
    pwr.icon_name = "battery-full-symbolic";
    std::string loc_status = i18n::Tr(status.c_str());
    if (found_bat)
    {
      pwr.tooltip = i18n::IsTurkish()
        ? (std::string(i18n::Tr("Battery Status")) + ": %" + std::to_string(cap) + " (" + loc_status + ")")
        : ("Battery Status: " + std::to_string(cap) + "% (" + loc_status + ")");
    }
    else
    {
      pwr.tooltip = i18n::Tr("AC Power (100%)");
    }
    pwr.menu_items = {
      {"bat_status", pwr.tooltip, false, false},
      {"sep1", "", true, false},
      {"settings", i18n::Tr("Power Settings..."), false, true},
    };
    out.push_back(std::move(pwr));
  }

  {
    IndicatorEntry dt;
    dt.id = "datetime";
    std::time_t now = std::time(nullptr);
    std::tm tm_now{};
    localtime_r(&now, &tm_now);
    dt.label = i18n::FormatTopBarDateTime(tm_now);
    dt.tooltip = BuildMonthHeader();
    dt.menu_items = {
      {"date_hdr", dt.tooltip, false, false},
      {"sep1", "", true, false},
      {"calendar", i18n::Tr("Open Calendar"), false, true},
      {"settings", i18n::Tr("Time & Date Settings..."), false, true},
    };
    out.push_back(std::move(dt));
  }

  {
    IndicatorEntry sess;
    sess.id = "session";
    sess.icon_name = "system-shutdown-symbolic";
    std::string user = "ubuntu";
    if (struct passwd* pw = ::getpwuid(::getuid()); pw && pw->pw_name)
      user = pw->pw_name;
    sess.tooltip = (i18n::IsTurkish() ? "Oturum (" : "Session (") + user + ")";
    std::string logout_lbl = i18n::IsTurkish()
      ? ("Oturumu Kapat (" + user + ")...")
      : ("Log Out (" + user + ")...");
    sess.menu_items = {
      {"about", i18n::Tr("About This Computer"), false, true},
      {"settings", i18n::Tr("System Settings..."), false, true},
      {"sep1", "", true, false},
      {"lock", i18n::Tr("Lock Screen  (Super+L)"), false, true},
      {"logout", logout_lbl, false, true},
      {"sep2", "", true, false},
      {"suspend", i18n::Tr("Suspend"), false, true},
      {"restart", i18n::Tr("Restart..."), false, true},
      {"shutdown", i18n::Tr("Shut Down..."), false, true},
    };
    out.push_back(std::move(sess));
  }

  return out;
}

IndicatorClient::IndicatorClient()
{
  // Fast non-blocking initial entries (no popen on construction)
  entries_ = BuildIndicatorsFromAudio(audio_, {});
}

IndicatorClient::~IndicatorClient()
{
  Stop();
}

void IndicatorClient::Start()
{
  Stop();
  alive_ = std::make_shared<bool>(true);
  probe_state_ = std::make_shared<AsyncProbeState>();
  entries_ = BuildIndicatorsFromAudio(audio_, {});

  GError* err = nullptr;
  bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (!bus_)
  {
    if (err) g_error_free(err);
    return;
  }

  proxy_ = g_dbus_proxy_new_sync(
    bus_,
    static_cast<GDBusProxyFlags>(
      G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START | G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES),
    nullptr,
    "org.unity7wayland.PanelService",
    "/org/unity7wayland/PanelService",
    "org.unity7wayland.PanelService",
    nullptr,
    &err);

  if (!proxy_)
  {
    if (err) g_error_free(err);
    return;
  }

  owner_id_ = g_signal_connect(
    proxy_, "notify::g-name-owner",
    G_CALLBACK(+[](GObject*, GParamSpec*, gpointer ud) {
      static_cast<IndicatorClient*>(ud)->Refresh();
    }),
    this);

  sig_id_ = g_signal_connect(
    proxy_, "g-signal",
    G_CALLBACK(+[](GDBusProxy*, gchar*, gchar* sig_name, GVariant*, gpointer ud) {
      if (g_strcmp0(sig_name, "IndicatorsChanged") == 0)
        static_cast<IndicatorClient*>(ud)->Refresh();
    }),
    this);

  Refresh();
}

void IndicatorClient::Stop()
{
  if (alive_)
  {
    *alive_ = false;
    alive_.reset();
  }
  if (probe_state_)
  {
    probe_state_->alive = false;
    probe_state_.reset();
  }
  if (proxy_)
  {
    if (sig_id_) { g_signal_handler_disconnect(proxy_, sig_id_); sig_id_ = 0; }
    if (owner_id_) { g_signal_handler_disconnect(proxy_, owner_id_); owner_id_ = 0; }
    g_object_unref(proxy_);
    proxy_ = nullptr;
  }
  if (bus_)
  {
    g_object_unref(bus_);
    bus_ = nullptr;
  }
  service_connected_ = false;
}

void IndicatorClient::StartAsyncFetch()
{
  if (!proxy_ || !alive_)
    return;

  struct FetchCtx { IndicatorClient* self; std::shared_ptr<bool> alive; };
  auto* ctx = new FetchCtx{this, alive_};

  g_dbus_proxy_call(
    proxy_, "GetIndicators", nullptr,
    G_DBUS_CALL_FLAGS_NO_AUTO_START, 200, nullptr,
    +[](GObject* src, GAsyncResult* res, gpointer ud) {
      auto* c = static_cast<FetchCtx*>(ud);
      GError* err = nullptr;
      GVariant* ret = g_dbus_proxy_call_finish(G_DBUS_PROXY(src), res, &err);
      if (ret && *c->alive)
      {
        std::vector<IndicatorEntry> parsed;
        GVariantIter* outer = nullptr;
        g_variant_get(ret, "(a(ssssba(ssbb)))", &outer);
        gchar const* id = nullptr;
        gchar const* icon = nullptr;
        gchar const* lbl = nullptr;
        gchar const* tip = nullptr;
        gboolean is_sni = FALSE;
        GVariantIter* inner = nullptr;
        while (g_variant_iter_loop(outer, "(&s&s&s&sba(ssbb))",
                                   &id, &icon, &lbl, &tip, &is_sni, &inner))
        {
          IndicatorEntry ent;
          ent.id = id ? id : "";
          ent.icon_name = icon ? icon : "";
          ent.label = lbl ? lbl : "";
          ent.tooltip = tip ? tip : "";
          ent.is_sni = (is_sni != FALSE);
          gchar const* aid = nullptr;
          gchar const* albl = nullptr;
          gboolean sep = FALSE;
          gboolean ena = TRUE;
          while (g_variant_iter_loop(inner, "(&s&sbb)", &aid, &albl, &sep, &ena))
            ent.menu_items.push_back({aid ? aid : "", albl ? albl : "", sep != FALSE, ena != FALSE});
          parsed.push_back(std::move(ent));
        }
        g_variant_iter_free(outer);
        g_variant_unref(ret);
        c->self->entries_ = std::move(parsed);
        c->self->service_connected_ = true;
        c->self->changed.emit();
      }
      else if (err)
      {
        g_error_free(err);
      }
      delete c;
    },
    ctx);
}

void IndicatorClient::DispatchAsyncTelemetryProbe()
{
  if (!probe_state_)
    return;

  bool expected = false;
  if (!probe_state_->in_flight.compare_exchange_strong(expected, true))
  {
    probe_state_->pending.store(true);
    return;
  }

  auto state = probe_state_;
  std::thread([this, state]() {
    AudioState probed_audio = ProbeAudioState();
    NetworkState probed_net = ProbeNetworkState();
    std::vector<IndicatorEntry> probed_entries = BuildIndicatorsFromAudio(probed_audio, {});

    struct IdlePayload
    {
      IndicatorClient* self;
      std::shared_ptr<AsyncProbeState> state;
      AudioState audio;
      NetworkState net;
      std::vector<IndicatorEntry> entries;
    };

    auto* payload = new IdlePayload{
      this, state, std::move(probed_audio), std::move(probed_net), std::move(probed_entries)};

    g_idle_add(
      +[](gpointer ud) -> gboolean {
        auto* p = static_cast<IdlePayload*>(ud);
        p->state->in_flight.store(false);
        if (p->state->alive)
        {
          p->self->audio_ = std::move(p->audio);
          p->self->network_ = std::move(p->net);
          if (!p->self->service_connected_)
            p->self->entries_ = std::move(p->entries);
          for (auto& e : p->self->entries_)
          {
            if (e.id == "sound")
              e.icon_name = p->self->audio_.DynamicIcon();
          }
          p->self->changed.emit();
          if (p->state->pending.exchange(false))
            p->self->DispatchAsyncTelemetryProbe();
        }
        delete p;
        return G_SOURCE_REMOVE;
      },
      payload);
  }).detach();
}

void IndicatorClient::Refresh()
{
  // Update instant non-blocking locale labels immediately without spawning subprocesses on main thread
  if (!service_connected_)
    entries_ = BuildIndicatorsFromAudio(audio_, {});
  for (auto& e : entries_)
  {
    if (e.id == "sound")
      e.icon_name = audio_.DynamicIcon();
  }
  gchar* owner = proxy_ ? g_dbus_proxy_get_name_owner(proxy_) : nullptr;
  bool has_owner = (owner != nullptr);
  g_free(owner);
  service_connected_ = has_owner;
  changed.emit();
  if (has_owner)
    StartAsyncFetch();
  DispatchAsyncTelemetryProbe();
}

void IndicatorClient::SetVolumePercent(int pct)
{
  pct = std::clamp(pct, 0, 100);
  audio_.volume_percent = pct;
  if (pct > 0)
    audio_.muted = false;
  for (auto& e : entries_)
  {
    if (e.id == "sound")
      e.icon_name = audio_.DynamicIcon();
  }
  SetAudioVolumePercent(pct);
  changed.emit();
}

void IndicatorClient::ToggleMute()
{
  audio_.muted = !audio_.muted;
  for (auto& e : entries_)
  {
    if (e.id == "sound")
      e.icon_name = audio_.DynamicIcon();
  }
  ToggleAudioMute();
  changed.emit();
}

void IndicatorClient::MediaControl(std::string const& cmd)
{
  if (cmd == "play-pause")
    audio_.playing = !audio_.playing;
  TriggerMediaControl(cmd);
  changed.emit();
}

void IndicatorClient::SetWifi(bool enabled)
{
  network_.wifi_enabled = enabled;
  SetWifiEnabled(enabled);
  changed.emit();
}

void IndicatorClient::ConnectToWifi(std::string const& ssid)
{
  for (auto& w : network_.networks)
    w.in_use = (w.ssid == ssid);
  ConnectWifi(ssid);
  changed.emit();
}

void IndicatorClient::TriggerAction(std::string const& indicator_id, std::string const& action_id)
{
  if (indicator_id == "session")
  {
    if (action_id == "lock")
    {
      lock_requested.emit();
      return;
    }
    if (action_id == "logout")
    {
      logout_requested.emit();
      return;
    }
    if (action_id == "settings" || action_id == "about")
    {
      std::string sb = UnitySettingsState::ResolveSettingsBinaryPath();
      char const* panel_arg = (action_id == "about") ? "--panel" : nullptr;
      char const* panel_val = (action_id == "about") ? "about" : nullptr;
      SpawnFirstSettingTool({{sb.c_str(), panel_arg, panel_val, nullptr}, {"gnome-control-center", nullptr}});
      return;
    }
    if (action_id == "suspend" && !(proxy_ && service_connected_))
    {
      g_spawn_command_line_async("systemctl suspend", nullptr);
      return;
    }
    if (action_id == "restart" && !(proxy_ && service_connected_))
    {
      g_spawn_command_line_async("systemctl reboot", nullptr);
      return;
    }
    if (action_id == "shutdown" && !(proxy_ && service_connected_))
    {
      g_spawn_command_line_async("systemctl poweroff", nullptr);
      return;
    }
  }
  else if (indicator_id == "sound" && action_id == "settings")
  {
    SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "sound", nullptr}});
    return;
  }
  else if (indicator_id == "datetime" && action_id == "settings")
  {
    SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "datetime", nullptr}});
    return;
  }
  else if (indicator_id == "network" && action_id == "vpn")
  {
    SpawnFirstSettingTool({{"nm-connection-editor", nullptr}, {"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "network", nullptr}});
    return;
  }
  else if (indicator_id == "network" && action_id == "settings")
  {
    SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "network", nullptr}, {"nm-connection-editor", nullptr}});
    return;
  }
  else if (indicator_id == "power" && action_id == "settings")
  {
    SpawnFirstSettingTool({{"env", "XDG_CURRENT_DESKTOP=ubuntu:GNOME", "gnome-control-center", "power", nullptr}});
    return;
  }

  if (proxy_ && service_connected_)
  {
    g_dbus_proxy_call(
      proxy_, "ActivateIndicatorAction",
      g_variant_new("(ss)", indicator_id.c_str(), action_id.c_str()),
      G_DBUS_CALL_FLAGS_NO_AUTO_START, 150, nullptr, nullptr, nullptr);
  }
}

} // namespace settings
} // namespace unity
