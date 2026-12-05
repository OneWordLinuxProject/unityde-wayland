#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#include "nux/Animation.h"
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
  std::cout << "ALL UNITY SHELL UNIT TESTS PASSED!\n";
  return 0;
}
