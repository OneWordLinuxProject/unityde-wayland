#pragma once

#include <cstdint>
#include <vector>

#include "nux/Animation.h"
#include "nux/Color.h"
#include "nux/Signal.h"

namespace unity
{
namespace shell
{

// Exact implementation of unity-shared/BGHash.cpp
class BGHash
{
public:
  BGHash();

  void UpdateFromColor(nux::Color const& base_color, bool animate = true);
  void OverrideColor(nux::Color const& color);
  void CyclePalette(bool animate = true);

  nux::Color CurrentColor() const { return current_color_; }
  nux::Color MatchColor(nux::Color const& base_color) const;

  static std::vector<nux::Color> const& ChameleonPalette();

  nux::Signal<nux::Color const&> color_changed;

private:
  void TransitionTo(nux::Color const& target, bool animate);

  nux::Color current_color_ = unity::colors::Aubergine;
  nux::Color override_color_ = nux::color::Transparent;
  nux::animation::AnimateValue<nux::Color> transition_animator_;
  std::size_t palette_idx_ = 0;
};

} // namespace shell
} // namespace unity
