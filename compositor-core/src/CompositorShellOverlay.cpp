#include "unity/CompositorShellOverlay.h"

#include <algorithm>
#include <linux/input-event-codes.h>

namespace unity
{
namespace
{

// Exact Unity 7.4.5 constants from PanelStyle.cpp, Launcher.cpp, LauncherOptions.cpp
constexpr int kPanelHeight = 24;
constexpr int kLauncherTileSize = 54;
constexpr int kLauncherIconSize = 48;
constexpr int kLauncherPadding = 6;
constexpr int kLauncherWidth = kLauncherTileSize + kLauncherPadding * 2; // 66
constexpr int kLauncherGap = 5;
constexpr float kLauncherOpacity = 0.6667f;
constexpr int kShortAnimMs = 125; // Launcher ANIM_DURATION_SHORT

} // namespace

CompositorShellOverlay::CompositorShellOverlay(WaylandWindowManager& wm, uw_compositor_t* comp)
  : wm_(wm)
  , comp_(comp)
  , hide_anim_(kShortAnimMs)
{
  hide_anim_.SetEasingCurve(nux::animation::EasingCurve(nux::animation::EasingCurve::Type::OutQuad));
  hide_anim_.updated.connect([this](float const& val) {
    launcher_x_offset_ = val;
    int visible_w = std::max(0, kLauncherWidth + static_cast<int>(launcher_x_offset_));
    wm_.SetLauncherWidth(visible_w);
    RebuildRects();
  });

  wm_.SetPanelHeight(kPanelHeight);
  wm_.SetLauncherWidth(kLauncherWidth);
}

CompositorShellOverlay::~CompositorShellOverlay()
{
  uw_scene_rect_free(panel_bg_);
  uw_scene_rect_free(panel_shadow_);
  uw_scene_rect_free(launcher_bg_);
  uw_scene_rect_free(launcher_border_);
  for (auto* r : launcher_tiles_) uw_scene_rect_free(r);
  for (auto* r : running_pips_) uw_scene_rect_free(r);
}

void CompositorShellOverlay::Relayout(nux::Geometry const& screen_geo)
{
  screen_geo_ = screen_geo;
  RebuildRects();
}

void CompositorShellOverlay::SyncRunningWindows()
{
  RebuildRects();
}

void CompositorShellOverlay::TriggerLauncherReveal()
{
  if (!launcher_autohide_ || launcher_revealed_)
    return;
  launcher_revealed_ = true;
  hide_anim_.Stop();
  hide_anim_.SetStartValue(launcher_x_offset_).SetFinishValue(0.0f).Start();
}

void CompositorShellOverlay::ToggleLauncherHidden()
{
  launcher_autohide_ = !launcher_autohide_;
  launcher_revealed_ = !launcher_autohide_;
  hide_anim_.Stop();
  hide_anim_.SetStartValue(launcher_x_offset_)
            .SetFinishValue(launcher_revealed_ ? 0.0f : static_cast<float>(-kLauncherWidth))
            .Start();
}

void CompositorShellOverlay::SetLocked(bool locked)
{
  locked_ = locked;
  bool show = !locked;
  uw_scene_rect_set_enabled(panel_bg_, show);
  uw_scene_rect_set_enabled(panel_shadow_, show);
  uw_scene_rect_set_enabled(launcher_bg_, show);
  uw_scene_rect_set_enabled(launcher_border_, show);
  for (auto* r : launcher_tiles_) uw_scene_rect_set_enabled(r, show);
  for (auto* r : running_pips_) uw_scene_rect_set_enabled(r, show);
}

bool CompositorShellOverlay::HandlePointerMotion(double lx, double ly)
{
  if (locked_)
    return false;
  if (launcher_autohide_)
  {
    if (lx > kLauncherWidth + 16 && launcher_revealed_)
    {
      launcher_revealed_ = false;
      hide_anim_.Stop();
      hide_anim_.SetStartValue(launcher_x_offset_)
                .SetFinishValue(static_cast<float>(-kLauncherWidth))
                .Start();
    }
    else if (lx <= 2.0 && ly >= kPanelHeight && !launcher_revealed_)
    {
      TriggerLauncherReveal();
    }
  }
  return false;
}

bool CompositorShellOverlay::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (locked_ || !pressed || button != BTN_LEFT)
    return false;

  int visible_w = std::max(0, kLauncherWidth + static_cast<int>(launcher_x_offset_));
  if (visible_w > 0 && lx < visible_w && ly >= kPanelHeight)
  {
    // Bottom Expo icon click triggers Super+S Expo mode
    int expo_y = screen_geo_.height - kLauncherTileSize - kLauncherPadding;
    if (ly >= expo_y)
    {
      wm_.InitiateExpo();
      return true;
    }

    // Running window tiles (starting after static BFB tile)
    int y = kPanelHeight + kLauncherPadding;
    if (ly >= y && ly < y + kLauncherTileSize)
    {
      // BFB tile clicked -> toggle Expo for now (Dash in Mod 4)
      wm_.InitiateExpo();
      return true;
    }
    y += kLauncherTileSize + kLauncherGap;

    auto wins = wm_.GetWindowsInStackingOrder();
    for (Window id : wins)
    {
      if (ly >= y && ly < y + kLauncherTileSize)
      {
        wm_.Activate(id);
        return true;
      }
      y += kLauncherTileSize + kLauncherGap;
    }
    return true;
  }
  return false;
}

void CompositorShellOverlay::RebuildRects()
{
  if (!comp_)
    return;

  int sw = std::max(320, screen_geo_.width);
  int sh = std::max(240, screen_geo_.height);
  int lx = static_cast<int>(launcher_x_offset_);

  // Background Aubergine layer (lazy singleton rect via launcher_tiles_? Use static bg rect in panel/launcher)
  if (!panel_bg_)
  {
    // Also place full-screen Aubergine background on UW_LAYER_BACKGROUND
    uw_scene_rect_new(comp_, UW_LAYER_BACKGROUND, 0, 0, sw, sh,
                      unity::colors::Aubergine.red,
                      unity::colors::Aubergine.green,
                      unity::colors::Aubergine.blue, 1.0f);

    panel_bg_ = uw_scene_rect_new(comp_, UW_LAYER_UNITY_SHELL, 0, 0, sw, kPanelHeight,
                                  0.16f, 0.16f, 0.16f, 1.0f);
    panel_shadow_ = uw_scene_rect_new(comp_, UW_LAYER_UNITY_SHELL, 0, kPanelHeight, sw, 1,
                                      0.0f, 0.0f, 0.0f, 0.35f);
    launcher_bg_ = uw_scene_rect_new(comp_, UW_LAYER_UNITY_SHELL, lx, kPanelHeight,
                                     kLauncherWidth, sh - kPanelHeight,
                                     0.08f, 0.05f, 0.08f, kLauncherOpacity);
    launcher_border_ = uw_scene_rect_new(comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherWidth - 1,
                                         kPanelHeight, 1, sh - kPanelHeight,
                                         1.0f, 1.0f, 1.0f, 0.12f);
  }
  else
  {
    uw_scene_rect_update(panel_bg_, 0, 0, sw, kPanelHeight, 0.16f, 0.16f, 0.16f, 1.0f);
    uw_scene_rect_update(panel_shadow_, 0, kPanelHeight, sw, 1, 0.0f, 0.0f, 0.0f, 0.35f);
    uw_scene_rect_update(launcher_bg_, lx, kPanelHeight, kLauncherWidth, sh - kPanelHeight,
                         0.08f, 0.05f, 0.08f, kLauncherOpacity);
    uw_scene_rect_update(launcher_border_, lx + kLauncherWidth - 1, kPanelHeight, 1, sh - kPanelHeight,
                         1.0f, 1.0f, 1.0f, 0.12f);
  }

  for (auto* r : launcher_tiles_) uw_scene_rect_free(r);
  launcher_tiles_.clear();
  for (auto* r : running_pips_) uw_scene_rect_free(r);
  running_pips_.clear();

  // Static BFB (Ubuntu icon) tile at top of Launcher
  int y = kPanelHeight + kLauncherPadding;
  int icon_off = (kLauncherTileSize - kLauncherIconSize) / 2;
  launcher_tiles_.push_back(uw_scene_rect_new(
    comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherPadding, y,
    kLauncherTileSize, kLauncherTileSize, 1.0f, 1.0f, 1.0f, 0.18f));
  launcher_tiles_.push_back(uw_scene_rect_new(
    comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherPadding + icon_off, y + icon_off,
    kLauncherIconSize, kLauncherIconSize, 0.867f, 0.282f, 0.078f, 0.95f));
  y += kLauncherTileSize + kLauncherGap;

  // Running window tiles + left white pips (indicator pips)
  Window active = wm_.GetActiveWindow();
  for (Window id : wm_.GetWindowsInStackingOrder())
  {
    if (y + kLauncherTileSize > sh - kLauncherTileSize - kLauncherPadding * 2)
      break;
    bool is_active = (id == active);
    launcher_tiles_.push_back(uw_scene_rect_new(
      comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherPadding, y,
      kLauncherTileSize, kLauncherTileSize,
      1.0f, 1.0f, 1.0f, is_active ? 0.25f : 0.10f));
    launcher_tiles_.push_back(uw_scene_rect_new(
      comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherPadding + icon_off, y + icon_off,
      kLauncherIconSize, kLauncherIconSize,
      0.24f, 0.45f, 0.78f, 0.92f));
    // Running pip on left edge
    running_pips_.push_back(uw_scene_rect_new(
      comp_, UW_LAYER_UNITY_SHELL, lx + 1, y + kLauncherTileSize / 2 - 3,
      4, 6, 1.0f, 1.0f, 1.0f, is_active ? 1.0f : 0.65f));
    y += kLauncherTileSize + kLauncherGap;
  }

  // Bottom Workspace Switcher (Expo) tile
  int expo_y = sh - kLauncherTileSize - kLauncherPadding;
  launcher_tiles_.push_back(uw_scene_rect_new(
    comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherPadding, expo_y,
    kLauncherTileSize, kLauncherTileSize, 1.0f, 1.0f, 1.0f, 0.10f));
  launcher_tiles_.push_back(uw_scene_rect_new(
    comp_, UW_LAYER_UNITY_SHELL, lx + kLauncherPadding + icon_off, expo_y + icon_off,
    kLauncherIconSize, kLauncherIconSize, 0.35f, 0.20f, 0.45f, 0.90f));
}

} // namespace unity
