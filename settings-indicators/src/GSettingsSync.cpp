#include "unity/settings/GSettingsSync.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace unity
{
namespace settings
{

namespace
{

std::string ResolveFavoriteEntry(std::string const& uri)
{
  std::string rel = uri;
  constexpr char const kAppPrefix[] = "application://";
  if (rel.rfind(kAppPrefix, 0) == 0)
    rel = rel.substr(sizeof(kAppPrefix) - 1);
  else if (rel.find("://") != std::string::npos)
    return ""; // unity:// special entries handled explicitly

  if (!rel.empty() && rel.front() == '/')
  {
    std::error_code ec;
    if (fs::exists(rel, ec))
      return rel;
    rel = fs::path(rel).filename().string();
  }

  std::vector<std::string> search_dirs;
  if (char const* extra = std::getenv("BAMF_EXTRA_APPLICATIONS_DIR"); extra && *extra)
    search_dirs.emplace_back(extra);
#ifdef UNITY_WAYLAND_SETTINGS_DESKTOP
  search_dirs.push_back(fs::path(UNITY_WAYLAND_SETTINGS_DESKTOP).parent_path().string());
#endif
  if (char const* data_home = g_get_user_data_dir(); data_home && *data_home)
    search_dirs.push_back(std::string(data_home) + "/applications");
  search_dirs.emplace_back("/usr/local/share/applications");
  search_dirs.emplace_back("/usr/share/applications");

  std::vector<std::string> candidate_names = {rel};
  if (rel == "unity-control-center.desktop" || rel == "unity-wayland-settings.desktop")
  {
    candidate_names = {"unity-wayland-settings.desktop", "unity-control-center.desktop"};
  }

  for (auto const& name : candidate_names)
  {
    for (auto const& dir : search_dirs)
    {
      fs::path p = fs::path(dir) / name;
      std::error_code ec;
      if (fs::exists(p, ec))
        return p.string();
    }
  }
  return "";
}

int HexVal(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return 0;
}

int HexByte(char hi, char lo)
{
  return (HexVal(hi) << 4) | HexVal(lo);
}

} // namespace

nux::Color UnitySettingsState::ParseColorOrTransparent(std::string const& spec)
{
  if (spec.empty() || spec == "auto" || spec == "chameleon")
    return nux::color::Transparent;

  std::string hex = spec;
  if (hex.front() == '#')
    hex.erase(hex.begin());

  if (hex.size() == 6)
  {
    int r = HexByte(hex[0], hex[1]);
    int g = HexByte(hex[2], hex[3]);
    int b = HexByte(hex[4], hex[5]);
    return nux::Color(r, g, b, 255);
  }
  if (hex.size() == 8)
  {
    int r = HexByte(hex[0], hex[1]);
    int g = HexByte(hex[2], hex[3]);
    int b = HexByte(hex[4], hex[5]);
    int a = HexByte(hex[6], hex[7]);
    if (a == 0)
      return nux::color::Transparent;
    return nux::Color(r, g, b, a);
  }
  return nux::color::Transparent;
}

std::string UnitySettingsState::ResolveSettingsBinaryPath()
{
#ifdef UNITY_WAYLAND_SETTINGS_BIN
  {
    std::error_code ec;
    if (fs::exists(UNITY_WAYLAND_SETTINGS_BIN, ec))
      return UNITY_WAYLAND_SETTINGS_BIN;
  }
#endif
  if (gchar* p = g_find_program_in_path("unity-wayland-settings"))
  {
    std::string s(p);
    g_free(p);
    return s;
  }
  return "unity-control-center";
}

GSettingsSync::GSettingsSync() = default;

GSettingsSync::~GSettingsSync()
{
  Stop();
}

bool GSettingsSync::Start(std::string const& schema_dir_override)
{
  Stop();

  std::vector<std::string> candidate_dirs;
  if (!schema_dir_override.empty())
    candidate_dirs.push_back(schema_dir_override);
  if (char const* uenv_dir = std::getenv("UNITY_GSETTINGS_SCHEMA_DIR"); uenv_dir && *uenv_dir)
    candidate_dirs.emplace_back(uenv_dir);
  if (char const* env_dir = std::getenv("GSETTINGS_SCHEMA_DIR"); env_dir && *env_dir)
    candidate_dirs.emplace_back(env_dir);
  candidate_dirs.emplace_back("/usr/local/share/unity7-wayland/schemas");
#ifdef UNITY_GSETTINGS_SCHEMA_DIR
  candidate_dirs.emplace_back(UNITY_GSETTINGS_SCHEMA_DIR);
#endif

  GSettingsSchemaSource* def_src = g_settings_schema_source_get_default();
  for (auto const& dir : candidate_dirs)
  {
    std::error_code ec;
    if (!fs::exists(fs::path(dir) / "gschemas.compiled", ec))
      continue;
    GError* err = nullptr;
    schema_source_ = g_settings_schema_source_new_from_directory(
      dir.c_str(), def_src, FALSE, &err);
    if (schema_source_)
      break;
    if (err) g_error_free(err);
  }
  if (!schema_source_ && def_src)
    schema_source_ = g_settings_schema_source_ref(def_src);

  if (!schema_source_)
    return false;

  auto open_schema = [this](char const* schema_id, char const* path,
                            gulong& sig_id) -> GSettings* {
    GSettingsSchema* schema = g_settings_schema_source_lookup(schema_source_, schema_id, TRUE);
    if (!schema)
      return nullptr;
    GSettings* gs = path ? g_settings_new_full(schema, nullptr, path)
                         : g_settings_new_full(schema, nullptr, nullptr);
    g_settings_schema_unref(schema);
    if (gs)
      sig_id = g_signal_connect(gs, "changed", G_CALLBACK(&GSettingsSync::OnSettingChanged), this);
    return gs;
  };

  unity_settings_      = open_schema("com.canonical.Unity", nullptr, sig_unity_);
  launcher_settings_   = open_schema("com.canonical.Unity.Launcher", nullptr, sig_launcher_);
  interface_settings_  = open_schema("com.canonical.Unity.Interface", nullptr, sig_iface_);
  unityshell_settings_ = open_schema("org.compiz.unityshell",
                                     "/org/compiz/profiles/unity/plugins/unityshell/",
                                     sig_shell_);

  if (def_src)
  {
    auto open_sys_schema = [this, def_src](char const* schema_id, gulong& sig_id) -> GSettings* {
      GSettingsSchema* schema = g_settings_schema_source_lookup(def_src, schema_id, TRUE);
      if (!schema)
        return nullptr;
      GSettings* gs = g_settings_new_full(schema, nullptr, nullptr);
      g_settings_schema_unref(schema);
      if (gs)
        sig_id = g_signal_connect(gs, "changed", G_CALLBACK(&GSettingsSync::OnSettingChanged), this);
      return gs;
    };
    bg_settings_ = open_sys_schema("org.gnome.desktop.background", sig_bg_);
    gnome_iface_settings_ = open_sys_schema("org.gnome.desktop.interface", sig_gnome_iface_);
    gnome_locale_settings_ = open_sys_schema("org.gnome.system.locale", sig_gnome_locale_);
  }

  Reload();
  return unityshell_settings_ != nullptr;
}

void GSettingsSync::Stop()
{
  auto close_gs = [](GSettings*& gs, gulong& sig) {
    if (gs)
    {
      if (sig)
      {
        g_signal_handler_disconnect(gs, sig);
        sig = 0;
      }
      g_object_unref(gs);
      gs = nullptr;
    }
  };

  close_gs(unity_settings_, sig_unity_);
  close_gs(launcher_settings_, sig_launcher_);
  close_gs(interface_settings_, sig_iface_);
  close_gs(unityshell_settings_, sig_shell_);
  close_gs(bg_settings_, sig_bg_);
  close_gs(gnome_iface_settings_, sig_gnome_iface_);
  close_gs(gnome_locale_settings_, sig_gnome_locale_);

  if (schema_source_)
  {
    g_settings_schema_source_unref(schema_source_);
    schema_source_ = nullptr;
  }
}

void GSettingsSync::OnSettingChanged(GSettings* /*settings*/, gchar* /*key*/, gpointer user_data)
{
  auto* self = static_cast<GSettingsSync*>(user_data);
  self->Reload();
  self->changed.emit(self->state_);
}

void GSettingsSync::Reload()
{
  if (unityshell_settings_)
  {
    state_.icon_size = std::clamp(
      g_settings_get_int(unityshell_settings_, "icon-size"), 24, 64);
    state_.launcher_opacity = std::clamp(
      static_cast<float>(g_settings_get_double(unityshell_settings_, "launcher-opacity")),
      0.0f, 1.0f);
    state_.panel_opacity = std::clamp(
      static_cast<float>(g_settings_get_double(unityshell_settings_, "panel-opacity")),
      0.0f, 1.0f);
    state_.launcher_hide_mode = std::clamp(
      g_settings_get_int(unityshell_settings_, "launcher-hide-mode"), 0, 1);

    if (gchar* bg = g_settings_get_string(unityshell_settings_, "background-color"))
    {
      state_.background_color = bg;
      g_free(bg);
    }
    state_.dash_blur_mode = g_settings_get_int(unityshell_settings_, "dash-blur-experimental");
    state_.dash_tap_duration = g_settings_get_int(unityshell_settings_, "dash-tap-duration");
    state_.automaximize_value = g_settings_get_int(unityshell_settings_, "automaximize-value");
    state_.shortcut_overlay = g_settings_get_boolean(unityshell_settings_, "shortcut-overlay");
    state_.reveal_pressure = g_settings_get_int(unityshell_settings_, "reveal-pressure");
    state_.overcome_pressure = g_settings_get_int(unityshell_settings_, "overcome-pressure");
    state_.decay_rate = g_settings_get_int(unityshell_settings_, "decay-rate");
    state_.stop_velocity = g_settings_get_int(unityshell_settings_, "stop-velocity");
    state_.edge_responsiveness = static_cast<float>(
      g_settings_get_double(unityshell_settings_, "edge-responsiveness"));
  }

  if (unity_settings_)
  {
    state_.always_show_menus = g_settings_get_boolean(unity_settings_, "always-show-menus");
    state_.integrated_menus = g_settings_get_boolean(unity_settings_, "integrated-menus");
  }

  if (interface_settings_)
  {
    state_.text_scale_factor = g_settings_get_double(interface_settings_, "text-scale-factor");
    GSettingsSchema* sc = nullptr;
    g_object_get(interface_settings_, "settings-schema", &sc, nullptr);
    if (sc && g_settings_schema_has_key(sc, "ui-language"))
    {
      if (gchar* ul = g_settings_get_string(interface_settings_, "ui-language"))
      {
        state_.ui_language = ul;
        g_free(ul);
      }
    }
    if (sc)
      g_settings_schema_unref(sc);
  }

  if (gnome_locale_settings_)
  {
    GSettingsSchema* sc = nullptr;
    g_object_get(gnome_locale_settings_, "settings-schema", &sc, nullptr);
    if (sc && g_settings_schema_has_key(sc, "region"))
    {
      if (gchar* reg = g_settings_get_string(gnome_locale_settings_, "region"))
      {
        state_.system_region = reg;
        g_free(reg);
      }
    }
    if (sc)
      g_settings_schema_unref(sc);
  }

  i18n::SetSystemRegionHint(state_.system_region);
  i18n::SetLanguageOverride(state_.ui_language);

  if (launcher_settings_)
  {
    gchar** favs = g_settings_get_strv(launcher_settings_, "favorites");
    std::vector<std::string> resolved;
    bool has_expo = false;
    bool has_show_desktop = false;
    for (int i = 0; favs && favs[i]; ++i)
    {
      if (g_strcmp0(favs[i], "unity://expo-icon") == 0)
        has_expo = true;
      else if (g_strcmp0(favs[i], "unity://desktop-icon") == 0)
        has_show_desktop = true;
      std::string path = ResolveFavoriteEntry(favs[i]);
      if (!path.empty())
        resolved.push_back(std::move(path));
    }
    g_strfreev(favs);
    state_.workspaces_enabled = has_expo;
    state_.show_desktop_icon = has_show_desktop;
    if (!resolved.empty())
      state_.favorites = std::move(resolved);
  }

  if (bg_settings_)
  {
    if (gchar* uri = g_settings_get_string(bg_settings_, "picture-uri"))
    {
      state_.wallpaper_uri = uri;
      g_free(uri);
    }
  }

  if (gnome_iface_settings_)
  {
    if (gchar* theme = g_settings_get_string(gnome_iface_settings_, "gtk-theme"))
    {
      state_.gtk_theme = theme;
      g_free(theme);
    }
  }
}

} // namespace settings
} // namespace unity
