#pragma once

#include <cstdint>

#include "unity/WaylandWindowManager.h"

namespace unity
{

enum class GridSlot
{
  NONE = 0,
  TOP_LEFT,     // KP_7
  TOP,          // KP_8
  TOP_RIGHT,    // KP_9
  LEFT,         // KP_4 / Ctrl+Super+Left
  CENTER,       // KP_5 (Maximize)
  RIGHT,        // KP_6 / Ctrl+Super+Right
  BOTTOM_LEFT,  // KP_1
  BOTTOM,       // KP_2 / Ctrl+Super+Down
  BOTTOM_RIGHT, // KP_3
  MAXIMIZE,     // Ctrl+Super+Up
};

// Exact Compiz plugins/grid/grid.xml.in thresholds
struct GridConfig
{
  int top_edge_threshold = 15;
  int bottom_edge_threshold = 15;
  int left_edge_threshold = 15;
  int right_edge_threshold = 15;
  int snapoff_threshold = 50;
};

class GridManager
{
public:
  explicit GridManager(WaylandWindowManager& wm, uw_compositor_t* comp);
  ~GridManager();

  static nux::Geometry ComputeSlotGeometry(GridSlot slot, nux::Geometry const& workarea);
  static GridSlot SlotFromKey(std::uint32_t keysym, std::uint32_t modifiers);
  static GridSlot SlotFromPointerEdge(int px, int py,
                                      nux::Geometry const& screen_geo,
                                      GridConfig const& cfg = {});

  bool ApplySlot(Window window_id, GridSlot slot);
  bool HandleKeyShortcut(std::uint32_t keysym, std::uint32_t modifiers);

  // Interactive drag-to-edge preview & snap
  void BeginWindowDrag(Window window_id, int start_x, int start_y);
  void UpdateWindowDrag(int pointer_x, int pointer_y);
  void EndWindowDrag();
  bool IsDragging() const { return dragging_window_ != 0; }

private:
  void ShowPreview(nux::Geometry const& geo);
  void HidePreview();

  WaylandWindowManager& wm_;
  uw_compositor_t* comp_;
  GridConfig cfg_;

  Window dragging_window_ = 0;
  int drag_start_x_ = 0;
  int drag_start_y_ = 0;
  nux::Geometry drag_orig_geo_;
  bool snapped_off_ = false;
  GridSlot pending_slot_ = GridSlot::NONE;
  uw_scene_rect_t* preview_rect_ = nullptr;
};

} // namespace unity
