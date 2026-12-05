#include <cassert>
#include <cstdlib>
#include <iostream>
#include <libdbusmenu-glib/dbusmenu-glib.h>

#include "unity/settings/AppMenuRegistrar.h"
#include "unity/settings/GSettingsSync.h"
#include "unity/settings/I18n.h"
#include "unity/settings/SystemIndicators.h"

namespace
{

void TestGSettingsSyncLive()
{
  setenv("GSETTINGS_BACKEND", "memory", 1);

  unity::settings::GSettingsSync sync;
  bool ok = sync.Start(UNITY_GSETTINGS_SCHEMA_DIR);
  assert(ok);
  assert(sync.IsActive());
  assert(sync.State().icon_size == 48);
  assert(sync.State().launcher_hide_mode == 0);

  bool signal_fired = false;
  int seen_icon_size = 0;
  float seen_opacity = 0.0f;
  sync.changed.connect([&](unity::settings::UnitySettingsState const& st) {
    signal_fired = true;
    seen_icon_size = st.icon_size;
    seen_opacity = st.launcher_opacity;
  });

  GError* err = nullptr;
  GSettingsSchemaSource* src = g_settings_schema_source_new_from_directory(
    UNITY_GSETTINGS_SCHEMA_DIR, g_settings_schema_source_get_default(), FALSE, &err);
  assert(src != nullptr);
  GSettingsSchema* schema = g_settings_schema_source_lookup(src, "org.compiz.unityshell", TRUE);
  assert(schema != nullptr);
  GSettings* gs = g_settings_new_full(schema, nullptr, "/org/compiz/profiles/unity/plugins/unityshell/");
  g_settings_schema_unref(schema);

  g_settings_set_int(gs, "icon-size", 36);
  g_settings_set_double(gs, "launcher-opacity", 0.45);
  g_settings_set_int(gs, "launcher-hide-mode", 1);
  g_settings_set_string(gs, "background-color", "#2c0d46ff");

  while (g_main_context_pending(nullptr))
    g_main_context_iteration(nullptr, FALSE);

  assert(signal_fired);
  assert(seen_icon_size == 36);
  assert(seen_opacity > 0.44f && seen_opacity < 0.46f);
  assert(sync.State().launcher_hide_mode == 1);

  nux::Color parsed = unity::settings::UnitySettingsState::ParseColorOrTransparent(
    sync.State().background_color);
  assert(parsed != nux::color::Transparent);
  assert(static_cast<int>(parsed.red * 255.0f + 0.5f) == 0x2c);

  g_object_unref(gs);
  g_settings_schema_source_unref(src);
  std::cout << "[PASS] TestGSettingsSyncLive\n";
}

void TestSystemTelemetryProbe()
{
  auto list = unity::settings::ProbeSystemIndicators({"org.test.SniItem"});
  bool has_sni = false, has_sound = false, has_net = false, has_pwr = false, has_dt = false, has_sess = false;
  for (auto const& e : list)
  {
    if (e.id == "sni:0") has_sni = true;
    if (e.id == "sound") has_sound = true;
    if (e.id == "network") has_net = true;
    if (e.id == "power") has_pwr = true;
    if (e.id == "datetime") has_dt = true;
    if (e.id == "session") has_sess = true;
  }
  assert(has_sni && has_sound && has_net && has_pwr && has_dt && has_sess);
  std::cout << "[PASS] TestSystemTelemetryProbe\n";
}

void TestAudioAndNetworkHelpers()
{
  unity::settings::AudioState a;
  a.muted = true;
  a.volume_percent = 80;
  assert(a.DynamicIcon() == "audio-volume-muted-symbolic");
  a.muted = false;
  a.volume_percent = 20;
  assert(a.DynamicIcon() == "audio-volume-low-symbolic");
  a.volume_percent = 50;
  assert(a.DynamicIcon() == "audio-volume-medium-symbolic");
  a.volume_percent = 90;
  assert(a.DynamicIcon() == "audio-volume-high-symbolic");

  auto probed_audio = unity::settings::ProbeAudioState();
  assert(probed_audio.volume_percent >= 0 && probed_audio.volume_percent <= 150);
  auto probed_net = unity::settings::ProbeNetworkState();
  (void)probed_net;

  unity::settings::UnitySettingsState st;
  assert(st.workspaces_enabled);
  assert(!st.show_desktop_icon);
  assert(!unity::settings::UnitySettingsState::ResolveSettingsBinaryPath().empty());
  std::cout << "[PASS] TestAudioAndNetworkHelpers\n";
}

void TestTurkishIndicatorsAndLocaleSync()
{
  unity::i18n::SetLanguageOverride("tr_TR.UTF-8");
  assert(unity::i18n::IsTurkish());
  auto tr_list = unity::settings::ProbeSystemIndicators({});
  bool found_tr_session = false;
  bool found_tr_sound = false;
  for (auto const& e : tr_list)
  {
    if (e.id == "sound")
    {
      for (auto const& mi : e.menu_items)
      {
        if (mi.id == "settings" && mi.label == "Ses Ayarları...")
          found_tr_sound = true;
      }
    }
    if (e.id == "session")
    {
      for (auto const& mi : e.menu_items)
      {
        if (mi.id == "shutdown" && mi.label == "Bilgisayarı Kapat...")
          found_tr_session = true;
      }
    }
  }
  assert(found_tr_sound && found_tr_session);
  unity::i18n::SetLanguageOverride("");
  std::cout << "[PASS] TestTurkishIndicatorsAndLocaleSync\n";
}

} // namespace

int main()
{
  TestGSettingsSyncLive();
  TestSystemTelemetryProbe();
  TestAudioAndNetworkHelpers();
  TestTurkishIndicatorsAndLocaleSync();
  std::cout << "ALL SETTINGS & INDICATORS UNIT TESTS PASSED\n";
  return 0;
}
