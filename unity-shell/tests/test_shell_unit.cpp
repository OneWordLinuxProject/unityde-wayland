#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#include "nux/Animation.h"
#include "unity/EdgeBarrierController.h"
#include "unity/ExpoSpreadController.h"
#include "unity/GridManager.h"
#include "unity/WaylandWindowManager.h"
#include "unity/settings/I18n.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/BamfClient.h"
#include "unity/shell/DashView.h"
#include "unity/shell/DesktopMenuView.h"
#include "unity/shell/HudView.h"
#include "unity/shell/LauncherView.h"
#include "unity/shell/LockScreenView.h"
#include "unity/shell/PanelView.h"
#include "unity/shell/RunCommandView.h"
#include "unity/shell/UnityShellController.h"
#include "unity/shell/Utf8Input.h"
#include <xkbcommon/xkbcommon-keysyms.h>

namespace
{

void TestBGHashChameleon()
{
  unity::shell::BGHash bghash;
  assert(bghash.CurrentColor() == unity::colors::Aubergine);
  assert(unity::shell::BGHash::ChameleonPalette().size() == 12);

  // Neutral grayscale should return dark slate (46,52,54) ~0.72 alpha
  nux::Color gray_match = bghash.MatchColor(nux::Color(128, 128, 128));
  assert(static_cast<int>(gray_match.red * 255.0f + 0.5f) == 46);

  // Purple wallpaper should match closest purple swatch from palette
  nux::Color purple_match = bghash.MatchColor(nux::Color(0x55, 0x10, 0x45));
  assert(purple_match.red > purple_match.green);

  // Non-animated update updates immediately
  bghash.UpdateFromColor(nux::Color(0x18, 0x3b, 0x62), false);
  assert(bghash.CurrentColor().blue > bghash.CurrentColor().red);

  // Animated 500ms transition
  bghash.UpdateFromColor(nux::Color(0x54, 0x0e, 0x44), true);
  for (int i = 0; i < 35; ++i)
    nux::animation::AnimationController::Instance()->Tick(20);
  assert(bghash.CurrentColor().red > bghash.CurrentColor().green);

  std::cout << "[PASS] TestBGHashChameleon\n";
}

void TestHudFuzzyMatcherAndView()
{
  unity::i18n::SetLanguageOverride("en_US.UTF-8");
  assert(unity::shell::HudView::ComputeFuzzyScore("save", "File > Save") >
         unity::shell::HudView::ComputeFuzzyScore("save", "Edit > Preferences"));
  assert(unity::shell::HudView::ComputeFuzzyScore("new win", "File > New Window") > 0);
  assert(unity::shell::HudView::ComputeFuzzyScore("zzzzz", "File > Save") == 0);

  unity::shell::BGHash bghash;
  unity::shell::HudView hud(bghash, nullptr);
  hud.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  hud.Show("org.gnome.TextEditor", "Text Editor");
  assert(hud.IsVisible());
  assert(hud.Results().size() <= unity::shell::HudView::kMaxResults);

  hud.SetQuery("save");
  assert(!hud.Results().empty());
  assert(hud.Results()[0].command_path.find("Save") != std::string::npos);

  bool executed = false;
  std::string cmd_str;
  hud.command_executed.connect([&](std::string const& s) {
    executed = true;
    cmd_str = s;
  });
  hud.HandleKey(0xff0d /* XKB_KEY_Return */, 0, true);
  assert(executed);
  assert(!hud.IsVisible());

  std::cout << "[PASS] TestHudFuzzyMatcherAndView\n";
}

void TestDash6ColGridAndPreview()
{
  unity::shell::BGHash bghash;
  unity::shell::DashView dash(bghash, nullptr);
  dash.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  dash.Show(unity::shell::DashView::Scope::HOME);
  assert(dash.IsVisible());
  assert(unity::shell::DashView::kColumns == 6);
  assert(unity::shell::DashView::kFadeDurationMs == 90);
  assert(unity::shell::DashView::kPreviewAnimMs == 250);

  dash.SetSearchQuery("unlikely_nonexistent_cmd_xyz");
  assert(!dash.CurrentResults().empty());
  assert(dash.CurrentResults()[0].kind == unity::shell::DashResultItem::COMMAND);

  dash.Hide();
  assert(!dash.IsVisible());

  std::cout << "[PASS] TestDash6ColGridAndPreview\n";
}

void TestLauncherAndPanelMetrics()
{
  unity::WaylandWindowManager wm(nullptr);
  unity::shell::BamfClient bamf(wm);
  unity::shell::BGHash bghash;
  unity::shell::LauncherView launcher(wm, bamf, bghash, nullptr);
  unity::shell::PanelView panel(wm, bamf, nullptr);

  assert(unity::shell::LauncherView::kIconSize == 48);
  assert(unity::shell::LauncherView::kTileSize == 54);
  assert(unity::shell::LauncherView::kWidth == 66);
  assert(unity::shell::PanelView::kPanelHeight == 24);
  assert(unity::shell::PanelView::kButtonSize == 16);

  launcher.Relayout(nux::Geometry(0, 0, 1280, 800));
  panel.Relayout(nux::Geometry(0, 0, 1280, 800));
  assert(launcher.VisibleWidth() == 66);

  launcher.ToggleAutoHide();
  for (int i = 0; i < 15; ++i)
    nux::animation::AnimationController::Instance()->Tick(20);
  assert(launcher.IsAutoHide());
  assert(launcher.VisibleWidth() == 0);

  launcher.TriggerReveal();
  for (int i = 0; i < 15; ++i)
    nux::animation::AnimationController::Instance()->Tick(20);
  assert(launcher.VisibleWidth() == 66);

  std::cout << "[PASS] TestLauncherAndPanelMetrics\n";
}

void TestLockScreenAndPamHook()
{
  setenv("UNITY_TEST_MODE", "1", 1);
  setenv("UNITY_TEST_UNLOCK_PASS", "unity7test", 1);

  unity::shell::BGHash bghash;
  unity::shell::LockScreenView lock(bghash, nullptr);
  lock.Relayout(nux::Geometry(0, 0, 1280, 800));
  assert(!lock.IsLocked());

  lock.Lock();
  assert(lock.IsLocked());

  // Wrong password keeps lock active
  assert(!unity::shell::LockScreenView::AuthenticatePam("testuser", "wrongpass"));
  assert(unity::shell::LockScreenView::AuthenticatePam("testuser", "unity7test"));

  // Simulated typing correct password unlocks
  for (char c : std::string("unity7test"))
    lock.HandleKey(static_cast<std::uint32_t>(c), 0, true);
  lock.HandleKey(0xff0d /* Return */, 0, true);
  assert(!lock.IsLocked());

  std::cout << "[PASS] TestLockScreenAndPamHook\n";
}

void TestBamfFavoritesAndDailyViews()
{
  namespace fs = std::filesystem;
  fs::path tmp = fs::temp_directory_path() / "unity7_shell_unit_tmp";
  fs::remove_all(tmp);
  fs::create_directories(tmp);

  fs::path d1 = tmp / "alpha-app.desktop";
  fs::path d2 = tmp / "beta-app.desktop";
  {
    std::ofstream s1(d1);
    s1 << "[Desktop Entry]\nType=Application\nName=Alpha\nExec=true\n";
    std::ofstream s2(d2);
    s2 << "[Desktop Entry]\nType=Application\nName=Beta\nExec=true\n";
  }

  unity::WaylandWindowManager wm(nullptr);
  unity::shell::BamfClient bamf(wm);
  bamf.SetFavorites({d1.string(), d2.string()});
  assert(bamf.IsFavorite(d1.string()));
  assert(bamf.IsFavorite(d2.string()));
  auto apps = bamf.GetLauncherApps();
  assert(apps.size() == 2);
  assert(apps[0].desktop_file == d1.string());
  assert(apps[1].desktop_file == d2.string());

  bamf.UnpinFavorite(d1.string());
  assert(!bamf.IsFavorite(d1.string()));
  assert(bamf.GetLauncherApps().size() == 1);
  bamf.PinFavorite(d1.string());
  assert(bamf.IsFavorite(d1.string()));
  assert(bamf.GetLauncherApps().size() == 2);
  assert(bamf.GetLauncherApps()[0].desktop_file == d2.string());
  assert(bamf.GetLauncherApps()[1].desktop_file == d1.string());

  bamf.ApplyLauncherEntryUpdate("application://alpha-app.desktop", 0.68, true, 12, true, true);
  auto after_badge = bamf.GetLauncherApps();
  assert(after_badge.size() == 2);
  assert(after_badge[0].desktop_file == d2.string());
  assert(after_badge[1].desktop_file == d1.string());
  assert(after_badge[1].progress_visible && after_badge[1].progress > 0.67 && after_badge[1].progress < 0.69);
  assert(after_badge[1].count_visible && after_badge[1].count == 12 && after_badge[1].urgent);

  std::string f1 = unity::shell::DesktopMenuView::CreateUniqueDesktopFolder(tmp.string());
  std::string f2 = unity::shell::DesktopMenuView::CreateUniqueDesktopFolder(tmp.string());
  assert(fs::exists(f1) && fs::exists(f2) && f1 != f2);

  unity::shell::BGHash bghash;
  unity::shell::RunCommandView run(bghash, nullptr);
  run.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  run.Show();
  assert(run.IsVisible());
  run.SetCommand("pty");
  assert(!run.Suggestions().empty() && run.Suggestions()[0] == "ptyxis");
  run.HandleKey(0xff1b /* Escape */, 0, true);
  assert(!run.IsVisible());

  fs::remove_all(tmp);
  std::cout << "[PASS] TestBamfFavoritesAndDailyViews\n";
}

void TestTurkishLocalizationAndSettingsMatch()
{
  unity::i18n::SetLanguageOverride("tr_TR.UTF-8");
  assert(unity::i18n::IsTurkish());
  assert(std::string(unity::i18n::Tr("Ubuntu Desktop")) == "Ubuntu Masaüstü");
  assert(std::string(unity::i18n::Tr("Search your computer")) == "Bilgisayarınızda arayın");
  assert(std::string(unity::i18n::Tr("Home")) == "Başlangıç");
  assert(std::string(unity::i18n::Tr("Applications")) == "Uygulamalar");
  assert(std::string(unity::i18n::Tr("Files")) == "Dosyalar");
  assert(std::string(unity::i18n::Tr("Music")) == "Müzik");
  assert(std::string(unity::i18n::Tr("Video")) == "Video");
  assert(std::string(unity::i18n::Tr("New Folder")) == "Yeni Klasör");
  assert(std::string(unity::i18n::Tr("Open in Terminal")) == "Uçbirimde Aç");
  assert(std::string(unity::i18n::Tr("Change Desktop Background...")) == "Masaüstü Arka Planını Değiştir...");
  assert(std::string(unity::i18n::Tr("System Settings")) == "Sistem Ayarları");

  // Exact Turkish date format check: 2026-12-05 Saturday 23:14 -> "5 Aralık Cumartesi, 23:14"
  std::tm tm_sat{};
  tm_sat.tm_year = 2026 - 1900;
  tm_sat.tm_mon = 11; // December
  tm_sat.tm_mday = 5;
  tm_sat.tm_wday = 6; // Saturday
  tm_sat.tm_hour = 23;
  tm_sat.tm_min = 14;
  assert(unity::i18n::FormatTopBarDateTime(tm_sat) == "5 Aralık Cumartesi, 23:14");

  unity::shell::BGHash bghash;
  unity::shell::HudView hud(bghash, nullptr);
  hud.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  hud.Show("", "");
  hud.SetQuery("kaydet");
  assert(!hud.Results().empty());
  assert(hud.Results()[0].command_path.find("Kaydet") != std::string::npos);
  hud.Hide();

  // Verify unity-control-center.desktop & unity-wayland-settings.desktop deduplicate onto one gear icon
  namespace fs = std::filesystem;
  fs::path tmp = fs::temp_directory_path() / "unity7_tr_match_tmp";
  fs::remove_all(tmp);
  fs::create_directories(tmp);
  fs::path ucc = tmp / "unity-control-center.desktop";
  fs::path uws = tmp / "unity-wayland-settings.desktop";
  {
    std::ofstream f1(ucc);
    f1 << "[Desktop Entry]\nType=Application\nName=System Settings\nIcon=preferences-system\nExec=true\n";
    std::ofstream f2(uws);
    f2 << "[Desktop Entry]\nType=Application\nName=System Settings\nName[tr]=Sistem Ayarları\nIcon=preferences-system\nExec=true\n";
  }
  unity::WaylandWindowManager wm(nullptr);
  unity::shell::BamfClient bamf(wm);
  bamf.SetFavorites({ucc.string(), uws.string()});
  assert(bamf.IsFavorite(uws.string()));
  assert(bamf.IsFavorite(ucc.string()));
  auto merged = bamf.GetLauncherApps();
  assert(merged.size() == 1);
  assert(merged[0].icon == "preferences-system");
  assert(merged[0].name == "Sistem Ayarları");
  fs::remove_all(tmp);

  unity::i18n::SetLanguageOverride("");
  std::cout << "[PASS] TestTurkishLocalizationAndSettingsMatch\n";
}

void TestWave1Utf8InputDashSearchPanelToggleAndModifiers()
{
  // 1) UTF-8 helper & Turkish Backspace safety
  std::string s = "a" + unity::shell::KeysymToUtf8(XKB_KEY_gbreve)
                + unity::shell::KeysymToUtf8(XKB_KEY_scedilla)
                + unity::shell::KeysymToUtf8(XKB_KEY_ccedilla);
  assert(s == "ağşç");
  unity::shell::PopBackUtf8(s);
  assert(s == "ağş");
  unity::shell::PopBackUtf8(s);
  assert(s == "ağ");
  unity::shell::PopBackUtf8(s);
  assert(s == "a");
  unity::shell::PopBackUtf8(s);
  assert(s.empty());

  // 2) Dash UTF-8 Turkish typing & localized .desktop search
  unity::i18n::SetLanguageOverride("tr_TR.UTF-8");
  namespace fs = std::filesystem;
  fs::path tmp_apps = fs::temp_directory_path() / "unity7_wave1_apps";
  fs::remove_all(tmp_apps);
  fs::create_directories(tmp_apps);
  {
    std::ofstream df(tmp_apps / "test-ayarlar.desktop");
    df << "[Desktop Entry]\nType=Application\nName=Settings\nName[tr]=Özel Ayarlar\n"
          "Comment[tr]=Gelişmiş yapılandırma\nExec=true\nIcon=preferences-system\n";
  }
  char const* old_extra = std::getenv("BAMF_EXTRA_APPLICATIONS_DIR");
  std::string old_extra_s = old_extra ? old_extra : "";
  setenv("BAMF_EXTRA_APPLICATIONS_DIR", tmp_apps.c_str(), 1);

  unity::shell::BGHash bghash;
  unity::shell::DashView dash(bghash, nullptr);
  dash.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  dash.RefreshLocale();
  dash.Show(unity::shell::DashView::Scope::APPLICATIONS);
  dash.HandleKey(XKB_KEY_g, 0, true);
  dash.HandleKey(XKB_KEY_e, 0, true);
  dash.HandleKey(XKB_KEY_l, 0, true);
  dash.HandleKey(XKB_KEY_i, 0, true);
  dash.HandleKey(XKB_KEY_scedilla, 0, true);
  assert(dash.SearchQuery() == "geliş");
  bool found_tr_app = false;
  for (auto const& r : dash.CurrentResults())
  {
    if (r.title == "Özel Ayarlar")
      found_tr_app = true;
  }
  assert(found_tr_app);
  dash.HandleKey(XKB_KEY_BackSpace, 0, true);
  assert(dash.SearchQuery() == "geli");
  dash.Hide();

  if (old_extra) setenv("BAMF_EXTRA_APPLICATIONS_DIR", old_extra_s.c_str(), 1);
  else unsetenv("BAMF_EXTRA_APPLICATIONS_DIR");
  fs::remove_all(tmp_apps);

  // 3) HudView & RunCommandView Turkish UTF-8 input
  unity::shell::HudView hud(bghash, nullptr);
  hud.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  hud.Show("", "");
  hud.HandleKey(XKB_KEY_a, 0, true);
  hud.HandleKey(XKB_KEY_gbreve, 0, true);
  assert(hud.Query() == "ağ");
  hud.HandleKey(XKB_KEY_BackSpace, 0, true);
  assert(hud.Query() == "a");
  hud.Hide();

  unity::shell::RunCommandView run(bghash, nullptr);
  run.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  run.Show();
  run.HandleKey(XKB_KEY_u, 0, true);
  run.HandleKey(XKB_KEY_ccedilla, 0, true);
  assert(run.Command() == "uç");
  run.HandleKey(XKB_KEY_BackSpace, 0, true);
  assert(run.Command() == "u");
  run.Hide();

  // 4) PanelView indicator toggle-close on repeat click + axis consumption
  unity::WaylandWindowManager wm(nullptr);
  unity::shell::BamfClient bamf(wm);
  unity::shell::PanelView panel(wm, bamf, nullptr);
  panel.Relayout(nux::Geometry(0, 0, 1280, 800));
  assert(!panel.IsPopupOpen());
  assert(panel.OpenIndicatorById("session"));
  assert(panel.IsPopupOpen() && panel.OpenIndicatorId() == "session");
  // Clicking session indicator box at top-right (near x=1261, y=10) should close instead of reopening
  assert(panel.HandlePointerButton(1261.0, 10.0, 272 /* BTN_LEFT */, true));
  assert(!panel.IsPopupOpen());
  assert(panel.HandlePointerAxis(640.0, 10.0, 0, -15.0, -1));

  // 5) UnityShellController CancelModifierTaps + Alt release pass-through (return false)
  unity::GridManager grid(wm, nullptr);
  unity::ExpoSpreadController expo_spread(wm, nullptr);
  unity::ui::EdgeBarrierController barriers;
  unity::shell::UnityShellController ctrl(wm, grid, expo_spread, barriers, nullptr);
  ctrl.OnOutputUpdated(nux::Geometry(0, 0, 1280, 800));
  // Super+S cancels tap -> releasing Super must NOT open Dash
  assert(ctrl.HandleKey(XKB_KEY_Super_L, 0, true));
  ctrl.CancelModifierTaps();
  assert(ctrl.HandleKey(XKB_KEY_Super_L, 0, false));
  assert(!ctrl.Dash().IsVisible());
  // Alt tap release toggles HUD AND returns false so clients get Alt release
  ctrl.HandleKey(XKB_KEY_Alt_L, 0, true);
  bool alt_rel_consumed = ctrl.HandleKey(XKB_KEY_Alt_L, 0, false);
  assert(!alt_rel_consumed);
  assert(ctrl.Hud().IsVisible());
  ctrl.Hud().Hide();

  unity::i18n::SetLanguageOverride("");
  std::cout << "[PASS] TestWave1Utf8InputDashSearchPanelToggleAndModifiers\n";
}

void TestWave2DashDedupAndPanelHoverSwitch()
{
  // 1) Dash .desktop deduplication across identical files/name+exec
  unity::i18n::SetLanguageOverride("en_US.UTF-8");
  namespace fs = std::filesystem;
  fs::path tmp_apps = fs::temp_directory_path() / "unity7_wave2_dedup";
  fs::remove_all(tmp_apps);
  fs::create_directories(tmp_apps);
  {
    std::ofstream d1(tmp_apps / "uniq-app-a.desktop");
    d1 << "[Desktop Entry]\nType=Application\nName=UniqWave2App\nExec=/usr/bin/uniq-wave2 %u\nIcon=utilities-terminal\n";
    std::ofstream d2(tmp_apps / "uniq-app-b.desktop");
    d2 << "[Desktop Entry]\nType=Application\nName=UniqWave2App\nExec=/usr/bin/uniq-wave2 %F\nIcon=utilities-terminal\n";
  }
  char const* old_extra = std::getenv("BAMF_EXTRA_APPLICATIONS_DIR");
  std::string old_extra_s = old_extra ? old_extra : "";
  setenv("BAMF_EXTRA_APPLICATIONS_DIR", tmp_apps.c_str(), 1);

  unity::shell::BGHash bghash;
  unity::shell::DashView dash(bghash, nullptr);
  dash.Relayout(nux::Geometry(0, 0, 1280, 800), 66, 24);
  dash.RefreshLocale();
  dash.Show(unity::shell::DashView::Scope::APPLICATIONS);
  dash.SetSearchQuery("uniqwave2app");
  int count = 0;
  for (auto const& r : dash.CurrentResults())
  {
    if (r.title == "UniqWave2App")
      ++count;
  }
  assert(count == 1);
  dash.Hide();

  if (old_extra) setenv("BAMF_EXTRA_APPLICATIONS_DIR", old_extra_s.c_str(), 1);
  else unsetenv("BAMF_EXTRA_APPLICATIONS_DIR");
  fs::remove_all(tmp_apps);

  // 2) PanelView smooth hover-switching from open "session" indicator to "datetime"
  unity::WaylandWindowManager wm(nullptr);
  unity::shell::BamfClient bamf(wm);
  unity::shell::PanelView panel(wm, bamf, nullptr);
  panel.Relayout(nux::Geometry(0, 0, 1280, 800));
  assert(panel.OpenIndicatorById("session"));
  assert(panel.OpenIndicatorId() == "session");
  assert(panel.HandlePointerMotion(1210.0, 10.0));
  assert(panel.IsPopupOpen() && panel.OpenIndicatorId() == "datetime");

  std::cout << "[PASS] TestWave2DashDedupAndPanelHoverSwitch\n";
}

void TestWave3PanelCloseNotSwallowedAndBamfMatch()
{
  // 1) Top panel [X] click at (12, 12) must reach PanelView and NOT be swallowed by LauncherView
  unity::WaylandWindowManager wm(nullptr);
  unity::GridManager grid(wm, nullptr);
  unity::ExpoSpreadController expo(wm, nullptr);
  unity::ui::EdgeBarrierController barriers;
  unity::shell::UnityShellController ctrl(wm, grid, expo, barriers, nullptr);
  ctrl.OnOutputUpdated(nux::Geometry(0, 0, 1280, 800));

  // Verify LauncherView itself rejects clicks inside the top 24px panel strip
  assert(!ctrl.Launcher().HandlePointerButton(12.0, 12.0, 272 /* BTN_LEFT */, true));
  assert(!ctrl.Launcher().HandlePointerButton(12.0, 12.0, 272 /* BTN_LEFT */, false));
  // And accepts clicks below panel inside launcher (e.g. BFB at 33, 57)
  assert(ctrl.Launcher().HandlePointerButton(33.0, 57.0, 272 /* BTN_LEFT */, true));
  assert(ctrl.Dash().IsVisible());
  ctrl.Dash().Hide();

  // 2) BamfClient BuildMergedApps discards stale fake XIDs when WM has no matching windows
  namespace fs = std::filesystem;
  fs::path tmp = fs::temp_directory_path() / "unity7_wave3_bamf";
  fs::remove_all(tmp);
  fs::create_directories(tmp);
  fs::path lo_df = tmp / "libreoffice-writer.desktop";
  {
    std::ofstream s(lo_df);
    s << "[Desktop Entry]\nType=Application\nName=LibreOffice Writer\nExec=libreoffice --writer %U\n"
         "StartupWMClass=libreoffice-writer\nIcon=libreoffice-writer\n";
  }
  ctrl.Bamf().SetFavorites({lo_df.string()});
  auto apps = ctrl.Bamf().GetLauncherApps();
  assert(apps.size() == 1);
  assert(!apps[0].running && apps[0].xids.empty());
  fs::remove_all(tmp);

  std::cout << "[PASS] TestWave3PanelCloseNotSwallowedAndBamfMatch\n";
}

void TestWave4StableDockOrderAndNoFakeMenu()
{
  // Verify PanelView does not create dead fallback menu popups when no live AppMenu is registered
  unity::WaylandWindowManager wm(nullptr);
  unity::shell::BamfClient bamf(wm);
  unity::shell::PanelView panel(wm, bamf, nullptr);
  panel.Relayout(nux::Geometry(0, 0, 1280, 800));
  panel.SetAlwaysShowMenus(true);
  panel.Refresh();
  panel.HandlePointerButton(40.0, 12.0, 272 /* BTN_LEFT */, true);
  assert(!panel.IsPopupOpen());

  std::cout << "[PASS] TestWave4StableDockOrderAndNoFakeMenu\n";
}

} // namespace

int main()
{
  TestBGHashChameleon();
  TestHudFuzzyMatcherAndView();
  TestDash6ColGridAndPreview();
  TestLauncherAndPanelMetrics();
  TestLockScreenAndPamHook();
  TestBamfFavoritesAndDailyViews();
  TestTurkishLocalizationAndSettingsMatch();
  TestWave1Utf8InputDashSearchPanelToggleAndModifiers();
  TestWave2DashDedupAndPanelHoverSwitch();
  TestWave3PanelCloseNotSwallowedAndBamfMatch();
  TestWave4StableDockOrderAndNoFakeMenu();
  std::cout << "ALL UNITY SHELL UNIT TESTS PASSED!\n";
  return 0;
}
