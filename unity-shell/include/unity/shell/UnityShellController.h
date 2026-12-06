#pragma once

#include <cstdint>
#include <memory>

#include "unity/EdgeBarrierController.h"
#include "unity/ExpoSpreadController.h"
#include "unity/GridManager.h"
#include "unity/WaylandWindowManager.h"
#include "unity/settings/AppMenuRegistrar.h"
#include "unity/settings/GSettingsSync.h"
#include "unity/settings/SystemIndicators.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/BamfClient.h"
#include "unity/shell/DashView.h"
#include "unity/shell/DesktopMenuView.h"
#include "unity/shell/HudView.h"
#include "unity/shell/LauncherView.h"
#include "unity/shell/LockScreenView.h"
#include "unity/shell/PanelView.h"
#include "unity/shell/RunCommandView.h"
#include "unity/shell/SwitcherView.h"
#include "unity/shell/WindowDecorator.h"
#include "unity/wlr_bridge.h"

namespace unity
{
namespace shell
{

class UnityShellController
{
public:
  UnityShellController(WaylandWindowManager& wm,
                       GridManager& grid,
                       ExpoSpreadController& expo_spread,
                       ui::EdgeBarrierController& barriers,
                       uw_compositor_t* comp);
  ~UnityShellController();

  void OnOutputUpdated(nux::Geometry const& screen_geo);
  void OnWindowsChanged();
  void OnWindowStateChanged(Window wid);
  void OnWindowMetadataChanged(Window wid);
  void OnWindowDestroyed(Window wid);
  void OnLockStateChanged(bool external_locked);

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed, std::uint32_t time_ms = 0);
  bool HandlePointerAxis(double lx, double ly, std::uint32_t orientation, double delta, std::int32_t delta_discrete);
  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);
  void CancelModifierTaps();

  LauncherView& Launcher() { return launcher_; }
  PanelView& Panel() { return panel_; }
  DashView& Dash() { return dash_; }
  HudView& Hud() { return hud_; }
  SwitcherView& Switcher() { return switcher_; }
  LockScreenView& LockScreen() { return lockscreen_; }
  WindowDecorator& Decorator() { return decorator_; }
  DesktopMenuView& DesktopMenu() { return desktop_menu_; }
  RunCommandView& RunCommand() { return run_cmd_; }
  BGHash& BackgroundHash() { return bghash_; }
  BamfClient& Bamf() { return bamf_; }
  settings::GSettingsSync& Settings() { return gsettings_; }
  settings::AppMenuRegistrar& AppMenu() { return appmenu_; }
  settings::IndicatorClient& Indicators() { return indicators_; }

private:
  void ApplyLiveSettings(settings::UnitySettingsState const& st);

  WaylandWindowManager& wm_;
  GridManager& grid_;
  ExpoSpreadController& expo_spread_;
  ui::EdgeBarrierController& barriers_;
  uw_compositor_t* comp_;

  settings::GSettingsSync gsettings_;
  settings::AppMenuRegistrar appmenu_;
  settings::IndicatorClient indicators_;

  BGHash bghash_;
  BamfClient bamf_;
  CairoSurfaceBuffer wallpaper_buf_;
  LauncherView launcher_;
  PanelView panel_;
  DashView dash_;
  HudView hud_;
  SwitcherView switcher_;
  LockScreenView lockscreen_;
  WindowDecorator decorator_;
  DesktopMenuView desktop_menu_;
  RunCommandView run_cmd_;

  // Super & Alt single-tap detection (dash_tap_duration = 250ms)
  bool super_held_ = false;
  bool super_tap_cancelled_ = false;
  std::uint64_t super_press_ms_ = 0;

  bool alt_held_ = false;
  bool alt_tap_cancelled_ = false;
  std::uint64_t alt_press_ms_ = 0;

  bool switcher_using_super_ = false;
  bool external_locked_ = false;
  std::string current_wallpaper_uri_;

  static int constexpr kSuperTapDurationMs = 250; // LauncherOptions.cpp super_tap_duration = 250
};

} // namespace shell
} // namespace unity
