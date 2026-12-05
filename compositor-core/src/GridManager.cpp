#include "unity/GridManager.h"

#include <cmath>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{

GridManager::GridManager(WaylandWindowManager& wm, uw_compositor_t* comp)
  : wm_(wm)
  , comp_(comp)
{}

GridManager::~GridManager()
{
  HidePreview();
}

nux::Geometry GridManager::ComputeSlotGeometry(GridSlot slot, nux::Geometry const& wa)
{
  int half_w = wa.width / 2;
  int rem_w = wa.width - half_w;
  int half_h = wa.height / 2;
  int rem_h = wa.height - half_h;

  switch (slot)
  {
    case GridSlot::LEFT:
      return nux::Geometry(wa.x, wa.y, half_w, wa.height);
    case GridSlot::RIGHT:
      return nux::Geometry(wa.x + half_w, wa.y, rem_w, wa.height);
    case GridSlot::TOP:
      return nux::Geometry(wa.x, wa.y, wa.width, half_h);
    case GridSlot::BOTTOM:
      return nux::Geometry(wa.x, wa.y + half_h, wa.width, rem_h);
    case GridSlot::TOP_LEFT:
      return nux::Geometry(wa.x, wa.y, half_w, half_h);
    case GridSlot::TOP_RIGHT:
      return nux::Geometry(wa.x + half_w, wa.y, rem_w, half_h);
    case GridSlot::BOTTOM_LEFT:
      return nux::Geometry(wa.x, wa.y + half_h, half_w, rem_h);
    case GridSlot::BOTTOM_RIGHT:
      return nux::Geometry(wa.x + half_w, wa.y + half_h, rem_w, rem_h);
    case GridSlot::CENTER:
    case GridSlot::MAXIMIZE:
      return wa;
    case GridSlot::NONE:
    default:
      return {};
  }
}

GridSlot GridManager::SlotFromKey(std::uint32_t keysym, std::uint32_t modifiers)
{
  // WLR_MODIFIER_CTRL = 1<<2, WLR_MODIFIER_ALT = 1<<3, WLR_MODIFIER_LOGO = 1<<6
  bool ctrl = (modifiers & (1u << 2)) != 0;
  bool alt  = (modifiers & (1u << 3)) != 0;
  bool logo = (modifiers & (1u << 6)) != 0;

  if (ctrl && alt)
  {
    switch (keysym)
    {
      case XKB_KEY_KP_1: case XKB_KEY_KP_End:       return GridSlot::BOTTOM_LEFT;
      case XKB_KEY_KP_2: case XKB_KEY_KP_Down:      return GridSlot::BOTTOM;
      case XKB_KEY_KP_3: case XKB_KEY_KP_Page_Down: return GridSlot::BOTTOM_RIGHT;
      case XKB_KEY_KP_4: case XKB_KEY_KP_Left:      return GridSlot::LEFT;
      case XKB_KEY_KP_5: case XKB_KEY_KP_Begin:     return GridSlot::CENTER;
      case XKB_KEY_KP_6: case XKB_KEY_KP_Right:     return GridSlot::RIGHT;
      case XKB_KEY_KP_7: case XKB_KEY_KP_Home:      return GridSlot::TOP_LEFT;
      case XKB_KEY_KP_8: case XKB_KEY_KP_Up:        return GridSlot::TOP;
      case XKB_KEY_KP_9: case XKB_KEY_KP_Page_Up:   return GridSlot::TOP_RIGHT;
      default: break;
    }
  }

  if (ctrl && logo)
  {
    switch (keysym)
    {
      case XKB_KEY_Left:  return GridSlot::LEFT;
      case XKB_KEY_Right: return GridSlot::RIGHT;
      case XKB_KEY_Up:    return GridSlot::MAXIMIZE;
      case XKB_KEY_Down:  return GridSlot::BOTTOM;
      default: break;
    }
  }

  return GridSlot::NONE;
}

GridSlot GridManager::SlotFromPointerEdge(int px, int py,
                                          nux::Geometry const& screen_geo,
                                          GridConfig const& cfg)
{
  bool near_top    = py <= (screen_geo.y + cfg.top_edge_threshold);
  bool near_bottom = py >= (screen_geo.y + screen_geo.height - cfg.bottom_edge_threshold);
  bool near_left   = px <= (screen_geo.x + cfg.left_edge_threshold);
  bool near_right  = px >= (screen_geo.x + screen_geo.width - cfg.right_edge_threshold);

  if (near_left && near_top)     return GridSlot::TOP_LEFT;
  if (near_right && near_top)    return GridSlot::TOP_RIGHT;
  if (near_left && near_bottom)  return GridSlot::BOTTOM_LEFT;
  if (near_right && near_bottom) return GridSlot::BOTTOM_RIGHT;
  if (near_top)                  return GridSlot::MAXIMIZE;
  if (near_left)                 return GridSlot::LEFT;
  if (near_right)                return GridSlot::RIGHT;
  return GridSlot::NONE;
}

bool GridManager::ApplySlot(Window window_id, GridSlot slot)
{
  if (window_id == 0 || slot == GridSlot::NONE)
    return false;

  auto* h = wm_.LookupHandle(window_id);
  if (!h)
    return false;

  if (slot == GridSlot::MAXIMIZE || slot == GridSlot::CENTER)
  {
    wm_.Maximize(window_id);
    return true;
  }

  if (uw_window_is_maximized(h))
    uw_window_set_maximized(h, false);

  std::uint32_t edges = UW_EDGE_NONE;
  if (slot == GridSlot::LEFT || slot == GridSlot::TOP_LEFT || slot == GridSlot::BOTTOM_LEFT)
    edges |= UW_EDGE_LEFT;
  if (slot == GridSlot::RIGHT || slot == GridSlot::TOP_RIGHT || slot == GridSlot::BOTTOM_RIGHT)
    edges |= UW_EDGE_RIGHT;
  if (slot == GridSlot::TOP || slot == GridSlot::TOP_LEFT || slot == GridSlot::TOP_RIGHT)
    edges |= UW_EDGE_TOP;
  if (slot == GridSlot::BOTTOM || slot == GridSlot::BOTTOM_LEFT || slot == GridSlot::BOTTOM_RIGHT)
    edges |= UW_EDGE_BOTTOM;

  uw_window_set_tiled(h, edges);
  nux::Geometry wa = wm_.GetWorkAreaGeometry(window_id);
  nux::Geometry target = ComputeSlotGeometry(slot, wa);
  wm_.MoveResizeWindow(window_id, target);
  return true;
}

bool GridManager::HandleKeyShortcut(std::uint32_t keysym, std::uint32_t modifiers)
{
  GridSlot slot = SlotFromKey(keysym, modifiers);
  if (slot == GridSlot::NONE)
    return false;

  Window active = wm_.GetActiveWindow();
  if (active == 0)
    return false;

  // Ctrl+Super+Down restores if currently maximized
  bool ctrl = (modifiers & (1u << 2)) != 0;
  bool logo = (modifiers & (1u << 6)) != 0;
  if (ctrl && logo && keysym == XKB_KEY_Down && wm_.IsWindowMaximized(active))
  {
    wm_.Restore(active);
    return true;
  }

  return ApplySlot(active, slot);
}

void GridManager::BeginWindowDrag(Window window_id, int start_x, int start_y)
{
  if (window_id == 0)
    return;
  dragging_window_ = window_id;
  drag_start_x_ = start_x;
  drag_start_y_ = start_y;
  drag_orig_geo_ = wm_.GetWindowGeometry(window_id);
  snapped_off_ = !wm_.IsWindowMaximized(window_id);
  pending_slot_ = GridSlot::NONE;
}

void GridManager::UpdateWindowDrag(int pointer_x, int pointer_y)
{
  if (dragging_window_ == 0)
    return;

  int dx = pointer_x - drag_start_x_;
  int dy = pointer_y - drag_start_y_;

  if (!snapped_off_)
  {
    if (std::hypot(dx, dy) < cfg_.snapoff_threshold)
      return;
    snapped_off_ = true;
    wm_.Restore(dragging_window_);
    drag_orig_geo_ = wm_.GetWindowSavedGeometry(dragging_window_);
    drag_orig_geo_.x = pointer_x - drag_orig_geo_.width / 2;
    drag_orig_geo_.y = pointer_y - 12;
  }

  if (auto* h = wm_.LookupHandle(dragging_window_))
  {
    uw_window_move(h, drag_orig_geo_.x + dx, drag_orig_geo_.y + dy);
  }

  pending_slot_ = SlotFromPointerEdge(pointer_x, pointer_y, wm_.GetScreenGeometry(), cfg_);
  if (pending_slot_ != GridSlot::NONE)
  {
    ShowPreview(ComputeSlotGeometry(pending_slot_, wm_.GetWorkAreaGeometry(dragging_window_)));
  }
  else
  {
    HidePreview();
  }
}

void GridManager::EndWindowDrag()
{
  if (dragging_window_ == 0)
    return;

  Window win = dragging_window_;
  GridSlot slot = pending_slot_;
  dragging_window_ = 0;
  pending_slot_ = GridSlot::NONE;
  HidePreview();

  if (slot != GridSlot::NONE)
  {
    ApplySlot(win, slot);
  }
}

void GridManager::ShowPreview(nux::Geometry const& geo)
{
  if (!comp_)
    return;
  // Unity orange translucent preview rect (0xDD4814 @ alpha 0.35)
  if (!preview_rect_)
  {
    preview_rect_ = uw_scene_rect_new(comp_, UW_LAYER_UNITY_SHELL,
                                      geo.x, geo.y, geo.width, geo.height,
                                      0.867f, 0.282f, 0.078f, 0.35f);
  }
  else
  {
    uw_scene_rect_update(preview_rect_, geo.x, geo.y, geo.width, geo.height,
                         0.867f, 0.282f, 0.078f, 0.35f);
    uw_scene_rect_set_enabled(preview_rect_, true);
  }
}

void GridManager::HidePreview()
{
  if (preview_rect_)
  {
    uw_scene_rect_free(preview_rect_);
    preview_rect_ = nullptr;
  }
}

} // namespace unity
