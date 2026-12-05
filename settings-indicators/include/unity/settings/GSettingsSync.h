#pragma once

#include <gio/gio.h>
#include <string>
#include <vector>

#include "nux/Color.h"
#include "nux/Signal.h"

namespace unity
{
namespace settings
{

struct UnitySettingsState
{
  int icon_size = 48;                // 32..64 (unityshell.xml.in default 48)
  float launcher_opacity = 0.6667f;  // 0.0..1.0 (unityshell.xml.in default 0.6667)
  float panel_opacity = 1.0f;        // 0.0..1.0 (unityshell.xml.in default 1.0)
  int launcher_hide_mode = 0;        // 0 = Never, 1 = Autohide
  std::string background_color = "#00000000"; // alpha=0 -> Chameleon auto
  int dash_blur_mode = 2;            // 0 = No, 1 = Static, 2 = Active
  int dash_tap_duration = 250;
  int automaximize_value = 75;
  bool shortcut_overlay = true;

  int reveal_pressure = 20;
  int overcome_pressure = 20;
  int decay_rate = 15;
  int stop_velocity = 65;
  float edge_responsiveness = 2.0f;

  bool always_show_menus = false;
  bool integrated_menus = false;
  double text_scale_factor = 1.0;

  std::string wallpaper_uri;
  std::string gtk_theme = "Ambiance";
  std::string ui_language;
  std::string system_region;
  bool workspaces_enabled = true;
  bool show_desktop_icon = false;

  std::vector<std::string> favorites;

  // Parses background_color (#RRGGBBAA or #AARRGGBB or #RRGGBB); returns Transparent if Chameleon auto
  static nux::Color ParseColorOrTransparent(std::string const& spec);
  static std::string ResolveSettingsBinaryPath();
};

// Live GSettings listener for com.canonical.Unity* & org.compiz.unityshell
class GSettingsSync
{
public:
  GSettingsSync();
  ~GSettingsSync();

  bool Start(std::string const& schema_dir_override = "");
  void Stop();
  void Reload();

  UnitySettingsState const& State() const { return state_; }
  bool IsActive() const { return unityshell_settings_ != nullptr; }

  nux::Signal<UnitySettingsState const&> changed;

private:
  static void OnSettingChanged(GSettings* settings, gchar* key, gpointer user_data);

  GSettingsSchemaSource* schema_source_ = nullptr;
  GSettings* unity_settings_ = nullptr;
  GSettings* launcher_settings_ = nullptr;
  GSettings* interface_settings_ = nullptr;
  GSettings* unityshell_settings_ = nullptr;
  GSettings* bg_settings_ = nullptr;
  GSettings* gnome_iface_settings_ = nullptr;
  GSettings* gnome_locale_settings_ = nullptr;

  gulong sig_unity_ = 0;
  gulong sig_launcher_ = 0;
  gulong sig_iface_ = 0;
  gulong sig_shell_ = 0;
  gulong sig_bg_ = 0;
  gulong sig_gnome_iface_ = 0;
  gulong sig_gnome_locale_ = 0;

  UnitySettingsState state_;
};

} // namespace settings
} // namespace unity
