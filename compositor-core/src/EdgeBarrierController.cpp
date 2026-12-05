#include "unity/EdgeBarrierController.h"

#include <algorithm>
#include <cmath>

namespace unity
{
namespace ui
{

EdgeBarrierController::EdgeBarrierController(EdgeBarrierConfig cfg)
  : cfg_(cfg)
{}

void EdgeBarrierController::ProcessPointerMotion(double lx, double ly, double dx, double dy, std::uint32_t time_ms)
{
  if (time_ms < cooldown_until_ms_)
    return;

  if (lx > 2.0)
    return;

  // Pushing left against the screen edge (dx < 0) accumulates barrier pressure
  if (dx < 0.0)
  {
    double push = (-dx) * cfg_.edge_responsiveness;
    double abs_dx = std::abs(dx);
    if (abs_dx >= cfg_.stop_velocity)
      push *= 1.5;

    // Penalize mostly-vertical dragging along the edge
    if (std::abs(dy) > abs_dx * 2.0)
      push *= 0.25;

    pressure_ += push;
    last_motion_ms_ = time_ms;

    if (pressure_ >= cfg_.reveal_pressure)
    {
      pressure_ = 0.0;
      cooldown_until_ms_ = time_ms + static_cast<std::uint32_t>(cfg_.edge_passed_disabled_ms);
      launcher_reveal_requested.emit(static_cast<int>(ly));
    }
  }
}

void EdgeBarrierController::Tick(int dt_ms)
{
  if (pressure_ <= 0.0 || dt_ms <= 0)
    return;

  double decay = (static_cast<double>(cfg_.decay_rate) * dt_ms) / 1000.0;
  pressure_ = std::max(0.0, pressure_ - decay);
}

void EdgeBarrierController::Reset()
{
  pressure_ = 0.0;
}

} // namespace ui
} // namespace unity
