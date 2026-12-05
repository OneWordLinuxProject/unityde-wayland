#pragma once

#include <vector>

#include "nux/Animation.h"
#include "unity/WaylandWindowManager.h"

namespace unity
{

// Exact Compiz plugins/expo/expo.xml.in & plugins/scale/scale.xml.in parameters
struct ExpoSpreadConfig
{
  int expo_duration_ms = 300;   // expo.xml.in: 0.3s
  int spread_spacing = 20;      // scale.xml.in: spacing = 20
  float spread_speed = 5.0f;    // scale.xml.in: speed = 5.0 -> 200ms
  int spread_title_height = 24; // Fake titlebar height during Spread
  int close_btn_size = 16;      // PanelStyle.cpp BUTTONS_SIZE = 16
};

struct SpreadSlot
{
  Window window_id = 0;
  nux::Geometry start_geo;
  nux::Geometry target_geo;
  nux::Geometry titlebar_geo;
  nux::Geometry close_button_geo;
  uw_scene_rect_t* frame_rect = nullptr;
  uw_scene_rect_t* titlebar_rect = nullptr;
  uw_scene_rect_t* close_rect = nullptr;
};

class ExpoSpreadController
{
public:
  ExpoSpreadController(WaylandWindowManager& wm, uw_compositor_t* comp);
  ~ExpoSpreadController();

  void ToggleExpo();
  void EnterExpo();
  void ExitExpo();
  bool IsExpoActive() const { return mode_ == Mode::EXPO; }

  void ToggleSpread(bool current_app_only, bool all_workspaces);
  void EnterSpread(std::vector<Window> const& windows, bool for_group);
  void ExitSpread();
  bool IsSpreadActive() const { return mode_ == Mode::SPREAD; }

  bool IsActive() const { return mode_ != Mode::NONE; }

  // Static layout helpers (unit-tested directly)
  static std::vector<nux::Geometry> ComputeExpoCellGeometries(
    nux::Geometry const& screen_geo,
    int x_offset,
    int y_top_offset,
    int h_count,
    int v_count);

  static std::vector<nux::Geometry> ComputeSpreadSlotGeometries(
    std::vector<nux::Geometry> const& orig_geos,
    nux::Geometry const& area,
    int spacing,
    int title_height);

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);

private:
  enum class Mode
  {
    NONE,
    EXPO,
    SPREAD
  };

  void UpdateAnimation(float progress);
  void ClearSceneOverlays();
  void RebuildExpoOverlays(float progress);
  void RebuildSpreadOverlays(float progress);

  WaylandWindowManager& wm_;
  uw_compositor_t* comp_;
  ExpoSpreadConfig cfg_;
  Mode mode_ = Mode::NONE;
  bool spread_for_group_ = false;

  nux::animation::AnimateValue<float> anim_;
  std::vector<SpreadSlot> spread_slots_;
  std::vector<nux::Geometry> expo_cells_;
  std::vector<uw_scene_rect_t*> expo_rects_;
  uw_scene_rect_t* backdrop_rect_ = nullptr;
  nux::Point hovered_vp_{0, 0};
};

} // namespace unity
