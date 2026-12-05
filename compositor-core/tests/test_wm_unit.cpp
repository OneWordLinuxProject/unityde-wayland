#include "unity/EdgeBarrierController.h"
#include "unity/ExpoSpreadController.h"
#include "unity/GridManager.h"

#include <cassert>
#include <iostream>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace
{

void TestGridMath()
{
  nux::Geometry wa(66, 24, 1214, 776); // 1280x800 minus 66px launcher & 24px panel

  auto left = unity::GridManager::ComputeSlotGeometry(unity::GridSlot::LEFT, wa);
  assert(left.x == 66 && left.y == 24 && left.width == 607 && left.height == 776);

  auto right = unity::GridManager::ComputeSlotGeometry(unity::GridSlot::RIGHT, wa);
  assert(right.x == 66 + 607 && right.y == 24 && right.width == 607 && right.height == 776);

  auto tl = unity::GridManager::ComputeSlotGeometry(unity::GridSlot::TOP_LEFT, wa);
  assert(tl.x == 66 && tl.y == 24 && tl.width == 607 && tl.height == 388);

  auto br = unity::GridManager::ComputeSlotGeometry(unity::GridSlot::BOTTOM_RIGHT, wa);
  assert(br.x == 66 + 607 && br.y == 24 + 388 && br.width == 607 && br.height == 388);

  auto maxg = unity::GridManager::ComputeSlotGeometry(unity::GridSlot::MAXIMIZE, wa);
  assert(maxg == wa);

  // Key shortcut mapping: Ctrl+Alt+KP_1..9 & Ctrl+Super+Arrows
  std::uint32_t ctrl_alt = (1u << 2) | (1u << 3);
  std::uint32_t ctrl_super = (1u << 2) | (1u << 6);
  assert(unity::GridManager::SlotFromKey(XKB_KEY_KP_7, ctrl_alt) == unity::GridSlot::TOP_LEFT);
  assert(unity::GridManager::SlotFromKey(XKB_KEY_KP_5, ctrl_alt) == unity::GridSlot::CENTER);
  assert(unity::GridManager::SlotFromKey(XKB_KEY_KP_3, ctrl_alt) == unity::GridSlot::BOTTOM_RIGHT);
  assert(unity::GridManager::SlotFromKey(XKB_KEY_Left, ctrl_super) == unity::GridSlot::LEFT);
  assert(unity::GridManager::SlotFromKey(XKB_KEY_Up, ctrl_super) == unity::GridSlot::MAXIMIZE);

  // Edge drag thresholds (top_edge_threshold=15, right_edge_threshold=15)
  nux::Geometry scr(0, 0, 1280, 800);
  assert(unity::GridManager::SlotFromPointerEdge(640, 5, scr) == unity::GridSlot::MAXIMIZE);
  assert(unity::GridManager::SlotFromPointerEdge(1275, 400, scr) == unity::GridSlot::RIGHT);
  assert(unity::GridManager::SlotFromPointerEdge(10, 10, scr) == unity::GridSlot::TOP_LEFT);
  assert(unity::GridManager::SlotFromPointerEdge(400, 400, scr) == unity::GridSlot::NONE);

  std::cout << "[PASS] GridManager slot math, shortcuts, and edge thresholds verified.\n";
}

void TestEdgeBarrier()
{
  unity::ui::EdgeBarrierController barrier;
  int reveals = 0;
  barrier.launcher_reveal_requested.connect([&](int) { ++reveals; });

  // Slow nudge (< reveal_pressure 20) decays over time
  barrier.ProcessPointerMotion(0.0, 200.0, -4.0, 0.0, 100);
  assert(barrier.CurrentPressure() > 0.0 && reveals == 0);
  barrier.Tick(1000); // decay_rate=15 -> drains 15 units
  assert(barrier.CurrentPressure() == 0.0);

  // Strong push against left edge triggers reveal
  barrier.ProcessPointerMotion(0.0, 200.0, -12.0, 0.0, 200);
  assert(reveals == 1);

  // Cooldown prevents re-trigger within edge_passed_disabled_ms (1000ms)
  barrier.ProcessPointerMotion(0.0, 200.0, -30.0, 0.0, 500);
  assert(reveals == 1);

  barrier.ProcessPointerMotion(0.0, 200.0, -30.0, 0.0, 1300);
  assert(reveals == 2);

  std::cout << "[PASS] EdgeBarrierController pressure, decay, and cooldown verified.\n";
}

void TestExpoSpreadLayout()
{
  nux::Geometry scr(0, 0, 1280, 800);
  auto cells = unity::ExpoSpreadController::ComputeExpoCellGeometries(scr, 66, 24, 2, 2);
  assert(cells.size() == 4);
  // All 4 workspace thumbnails must stay to the right of Launcher (x >= 66) and below Panel (y >= 24)
  for (auto const& c : cells)
  {
    assert(c.x >= 66);
    assert(c.y >= 24);
    assert(c.width > 100 && c.height > 100);
  }
  assert(cells[0].x < cells[1].x);
  assert(cells[0].y < cells[2].y);

  // Spread slot layout with spacing = 20
  nux::Geometry wa(66, 24, 1214, 776);
  std::vector<nux::Geometry> origs = {
    {100, 50, 800, 600},
    {200, 80, 700, 500},
    {300, 100, 600, 400},
  };
  auto slots = unity::ExpoSpreadController::ComputeSpreadSlotGeometries(origs, wa, 20, 24);
  assert(slots.size() == 3);
  for (auto const& s : slots)
  {
    assert(s.x >= wa.x + 20);
    assert(s.y >= wa.y + 20 + 24);
    assert(s.width > 0 && s.height > 0);
  }

  std::cout << "[PASS] Expo (2x2 + x_offset) & Spread (spacing=20) layouts verified.\n";
}

} // namespace

int main()
{
  TestGridMath();
  TestEdgeBarrier();
  TestExpoSpreadLayout();
  std::cout << "ALL WM UNIT TESTS PASSED\n";
  return 0;
}
