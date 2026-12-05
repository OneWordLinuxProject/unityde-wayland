#pragma once

#include <cstdint>

#include "nux/Signal.h"

namespace unity
{
namespace ui
{

// Exact Unity 7.4.5 unityshell.xml.in Edge Barrier parameters
struct EdgeBarrierConfig
{
  int reveal_pressure = 20;
  int overcome_pressure = 20;
  int decay_rate = 15;
  int stop_velocity = 65;
  int edge_passed_disabled_ms = 1000;
  float edge_responsiveness = 2.0f;
};

class EdgeBarrierController
{
public:
  explicit EdgeBarrierController(EdgeBarrierConfig cfg = {});

  void SetConfig(EdgeBarrierConfig const& cfg) { cfg_ = cfg; }
  EdgeBarrierConfig const& Config() const { return cfg_; }

  // Feed pointer samples at edge (x <= 1) and frame ticks (dt_ms)
  void ProcessPointerMotion(double lx, double ly, double dx, double dy, std::uint32_t time_ms);
  void Tick(int dt_ms);
  void Reset();

  double CurrentPressure() const { return pressure_; }

  nux::Signal<int /*y*/> launcher_reveal_requested;

private:
  EdgeBarrierConfig cfg_;
  double pressure_ = 0.0;
  std::uint32_t last_motion_ms_ = 0;
  std::uint32_t cooldown_until_ms_ = 0;
};

} // namespace ui
} // namespace unity
