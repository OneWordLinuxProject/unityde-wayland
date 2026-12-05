#pragma once

#include <vector>

#include "nux/Animation.h"
#include "unity/WaylandWindowManager.h"
#include "unity/wlr_bridge.h"

namespace unity
{

// Built-in Unity 7.4.5 visual chrome inside UW_LAYER_UNITY_SHELL:
// Top Panel (24px) + Left Launcher (66px, 0.6667 opacity, 54px tiles, 48px icons)
class CompositorShellOverlay
{
public:
  CompositorShellOverlay(WaylandWindowManager& wm, uw_compositor_t* comp);
  ~CompositorShellOverlay();

  void Relayout(nux::Geometry const& screen_geo);
  void SyncRunningWindows();
  void TriggerLauncherReveal();
  void ToggleLauncherHidden();
  void SetLocked(bool locked);

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);

private:
  void RebuildRects();

  WaylandWindowManager& wm_;
  uw_compositor_t* comp_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};

  bool launcher_autohide_ = false;
  bool launcher_revealed_ = true;
  bool locked_ = false;
  float launcher_x_offset_ = 0.0f;

  nux::animation::AnimateValue<float> hide_anim_;

  // Top panel rects
  uw_scene_rect_t* panel_bg_ = nullptr;
  uw_scene_rect_t* panel_shadow_ = nullptr;

  // Launcher rects
  uw_scene_rect_t* launcher_bg_ = nullptr;
  uw_scene_rect_t* launcher_border_ = nullptr;
  std::vector<uw_scene_rect_t*> launcher_tiles_;
  std::vector<uw_scene_rect_t*> running_pips_;
};

} // namespace unity
