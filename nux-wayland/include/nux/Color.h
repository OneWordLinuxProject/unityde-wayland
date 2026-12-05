#pragma once

#include <cstdint>

namespace nux
{

struct Color
{
  float red = 0.0f;
  float green = 0.0f;
  float blue = 0.0f;
  float alpha = 1.0f;

  constexpr Color() = default;

  constexpr Color(float r, float g, float b, float a = 1.0f)
    : red(r), green(g), blue(b), alpha(a)
  {}

  constexpr Color(int r, int g, int b, int a = 255)
    : red(static_cast<float>(r) / 255.0f)
    , green(static_cast<float>(g) / 255.0f)
    , blue(static_cast<float>(b) / 255.0f)
    , alpha(static_cast<float>(a) / 255.0f)
  {}

  explicit constexpr Color(std::uint32_t hex_rgb, float a = 1.0f)
    : red(static_cast<float>((hex_rgb >> 16) & 0xFF) / 255.0f)
    , green(static_cast<float>((hex_rgb >> 8) & 0xFF) / 255.0f)
    , blue(static_cast<float>(hex_rgb & 0xFF) / 255.0f)
    , alpha(a)
  {}

  constexpr bool operator==(Color const& o) const
  {
    return red == o.red && green == o.green && blue == o.blue && alpha == o.alpha;
  }

  constexpr bool operator!=(Color const& o) const { return !(*this == o); }

  constexpr Color operator+(Color const& o) const
  {
    return Color(red + o.red, green + o.green, blue + o.blue, alpha + o.alpha);
  }

  constexpr Color operator-(Color const& o) const
  {
    return Color(red - o.red, green - o.green, blue - o.blue, alpha - o.alpha);
  }

  constexpr Color operator*(double scale) const
  {
    float s = static_cast<float>(scale);
    return Color(red * s, green * s, blue * s, alpha * s);
  }
};

namespace color
{
inline constexpr Color Transparent(0.0f, 0.0f, 0.0f, 0.0f);
inline constexpr Color Black(0.0f, 0.0f, 0.0f, 1.0f);
inline constexpr Color White(1.0f, 1.0f, 1.0f, 1.0f);
} // namespace color

} // namespace nux

namespace unity
{
namespace colors
{
// Exact value from unity-shared/BGHash.h
inline constexpr nux::Color Aubergine(0x3E, 0x20, 0x60);
} // namespace colors
} // namespace unity
