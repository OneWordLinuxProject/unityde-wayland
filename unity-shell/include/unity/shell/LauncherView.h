#pragma once

#include <string>
#include <vector>

#include "nux/Animation.h"
#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/WaylandWindowManager.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/BamfClient.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

// Exact Unity 7.4.5 launcher/Launcher.cpp + LauncherOptions.cpp + QuicklistView.cpp + ShortcutView.cpp
class LauncherView
{
public:
  LauncherView(WaylandWindowManager& wm, BamfClient& bamf, BGHash& bghash, uw_compositor_t* comp);
  ~LauncherView() = default;

  void Relayout(nux::Geometry const& screen_geo);
  void SetLocked(bool locked);
  void SetDashOpen(bool open);
  void SetShortcutHintsVisible(bool visible);
  void ToggleAutoHide();
  void TriggerReveal();
  void ApplySettings(int icon_size, float opacity, bool autohide);
  void SetWorkspacesEnabled(bool enabled);
  void SetShowDesktopIcon(bool enabled);

  bool IsAutoHide() const { return autohide_; }
  int IconSize() const { return icon_size_; }
  float Opacity() const { return opacity_; }
  bool IsShortcutHintsVisible() const { return shortcuts_visible_; }
  bool IsQuicklistOpen() const { return quicklist_open_; }
  int VisibleWidth() const;

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool ActivateShortcutNumber(int num_1_to_0); // Super+1..9, 0
  bool GetAppTileCenter(std::string const& desktop_substr, int& out_x, int& out_y) const;

  static int constexpr kIconSize = 48;         // DEFAULT_ICON_SIZE = 48_em
  static int constexpr kTileSize = 54;         // tile_size = 54
  static int constexpr kPadding = 6;           // ICON_PADDING = 6_em
  static int constexpr kWidth = 66;            // 54 + 6*2
  static int constexpr kIconGap = 5;           // SPACE_BETWEEN_ICONS = 5_em
  static float constexpr kOpacity = 0.6667f;   // unityshell.xml.in
  static float constexpr kBacklight = 0.9f;    // BACKLIGHT_STRENGTH = 0.9f

  nux::Signal<> bfb_clicked;
  nux::Signal<> expo_clicked;
  nux::Signal<> show_desktop_clicked;
  nux::Signal<> redraw_requested;

private:
  struct TileHitBox
  {
    enum Kind { BFB, APP, EXPO, SHOW_DESKTOP, TRASH } kind = APP;
    nux::Geometry rect;
    BamfAppInfo app;
    int shortcut_num = 0; // 1..9, 0(=10)
  };

  struct QuicklistItem
  {
    std::string label;
    enum Action { ACTIVATE, DESKTOP_ACTION, SEPARATOR, TOGGLE_PIN, QUIT_APP } action = ACTIVATE;
    std::string exec_cmd;
    nux::Geometry rect;
  };

  void RenderLauncher();
  void RenderQuicklist();
  void RenderShortcutHintsOverlay();
  void OpenQuicklistForApp(BamfAppInfo const& app, int anchor_y);
  void CloseQuicklist();
  void LaunchDesktopFile(std::string const& desktop_file);
  void ActivateOrLaunchApp(BamfAppInfo const& app);

  WaylandWindowManager& wm_;
  BamfClient& bamf_;
  BGHash& bghash_;
  uw_compositor_t* comp_;

  CairoSurfaceBuffer launcher_buf_;
  CairoSurfaceBuffer quicklist_buf_;
  CairoSurfaceBuffer shortcuts_buf_;

  nux::Geometry screen_geo_{0, 0, 1280, 800};
  std::vector<TileHitBox> tiles_;

  bool autohide_ = false;
  bool revealed_ = true;
  bool dash_open_ = false;
  bool locked_ = false;
  bool shortcuts_visible_ = false;
  bool workspaces_enabled_ = true;
  bool show_desktop_icon_ = false;
  int icon_size_ = kIconSize;
  int tile_size_ = kTileSize;
  int width_ = kWidth;
  float opacity_ = kOpacity;
  int hovered_tile_idx_ = -1;
  float x_offset_ = 0.0f;
  nux::animation::AnimateValue<float> hide_anim_;

  // Right-click Quicklist state (QuicklistView.cpp metrics)
  bool quicklist_open_ = false;
  BamfAppInfo quicklist_app_;
  nux::Geometry quicklist_geo_;
  std::vector<QuicklistItem> quicklist_items_;
  int quicklist_hovered_ = -1;
};

} // namespace shell
} // namespace unity
