#include "unity/shell/BGHash.h"

#include <algorithm>
#include <cmath>

namespace unity
{
namespace shell
{
namespace
{

// Exact TRANSITION_DURATION = 500 from unity-shared/BGHash.cpp
constexpr int kTransitionDurationMs = 500;

float HueOf(nux::Color const& c)
{
  float mx = std::max({c.red, c.green, c.blue});
  float mn = std::min({c.red, c.green, c.blue});
  float d = mx - mn;
  if (d < 1e-5f)
    return 0.0f;
  float h = 0.0f;
  if (mx == c.red)
    h = std::fmod((c.green - c.blue) / d, 6.0f);
  else if (mx == c.green)
    h = (c.blue - c.red) / d + 2.0f;
  else
    h = (c.red - c.green) / d + 4.0f;
  h /= 6.0f;
  if (h < 0.0f)
    h += 1.0f;
  return h;
}

float SatOf(nux::Color const& c)
{
  float mx = std::max({c.red, c.green, c.blue});
  float mn = std::min({c.red, c.green, c.blue});
  return (mx < 1e-5f) ? 0.0f : (mx - mn) / mx;
}

} // namespace

std::vector<nux::Color> const& BGHash::ChameleonPalette()
{
  // Exact 12 palette hex values from unity-shared/BGHash.cpp lines 113-118
  static std::vector<nux::Color> const kPalette = {
    nux::Color(0x540e44u, 0.72f),
    nux::Color(0x6e0b2au, 0.72f),
    nux::Color(0x841617u, 0.72f),
    nux::Color(0x84371bu, 0.72f),
    nux::Color(0x864d20u, 0.72f),
    nux::Color(0x857f31u, 0.72f),
    nux::Color(0x1d6331u, 0.72f),
    nux::Color(0x11582eu, 0.72f),
    nux::Color(0x0e5955u, 0.72f),
    nux::Color(0x192b59u, 0.72f),
    nux::Color(0x1b134cu, 0.72f),
    nux::Color(0x2c0d46u, 0.72f),
  };
  return kPalette;
}

BGHash::BGHash()
  : transition_animator_(kTransitionDurationMs)
{
  transition_animator_.SetEasingCurve(
    nux::animation::EasingCurve(nux::animation::EasingCurve::Type::InOutQuad));
  transition_animator_.updated.connect([this](nux::Color const& c) {
    current_color_ = c;
    color_changed.emit(current_color_);
  });
}

nux::Color BGHash::MatchColor(nux::Color const& base_color) const
{
  if (SatOf(base_color) < 0.08f)
  {
    // Grayscale fallback from BGHash.cpp line 108
    return nux::Color(46, 52, 54, static_cast<int>(0.72f * 255));
  }

  float base_h = HueOf(base_color);
  float closest = 200.0f;
  nux::Color chosen = unity::colors::Aubergine;

  for (auto const& c : ChameleonPalette())
  {
    float diff = std::fabs(base_h - HueOf(c));
    if (diff < closest)
    {
      closest = diff;
      chosen = c;
    }
  }
  chosen.alpha = 0.72f;
  return chosen;
}

void BGHash::UpdateFromColor(nux::Color const& base_color, bool animate)
{
  if (override_color_.alpha > 0.0f)
  {
    TransitionTo(override_color_, animate);
    return;
  }
  TransitionTo(MatchColor(base_color), animate);
}

void BGHash::OverrideColor(nux::Color const& color)
{
  override_color_ = color;
  TransitionTo(override_color_, true);
}

void BGHash::CyclePalette(bool animate)
{
  auto const& pal = ChameleonPalette();
  palette_idx_ = (palette_idx_ + 1) % pal.size();
  TransitionTo(pal[palette_idx_], animate);
}

void BGHash::TransitionTo(nux::Color const& target, bool animate)
{
  transition_animator_.Stop();
  if (!animate)
  {
    current_color_ = target;
    color_changed.emit(current_color_);
    return;
  }
  transition_animator_.SetStartValue(current_color_)
                      .SetFinishValue(target)
                      .SetDuration(kTransitionDurationMs)
                      .Start();
}

} // namespace shell
} // namespace unity
