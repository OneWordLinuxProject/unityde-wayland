#pragma once

#include <algorithm>

namespace nux
{

struct Point
{
  int x = 0;
  int y = 0;

  constexpr Point() = default;
  constexpr Point(int px, int py) : x(px), y(py) {}

  constexpr bool operator==(Point const& other) const = default;
};

struct Size
{
  int width = 0;
  int height = 0;

  constexpr Size() = default;
  constexpr Size(int w, int h) : width(w), height(h) {}

  constexpr bool operator==(Size const& other) const = default;
};

struct Geometry
{
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;

  constexpr Geometry() = default;
  constexpr Geometry(int gx, int gy, int gw, int gh)
    : x(gx), y(gy), width(gw), height(gh)
  {}

  constexpr bool operator==(Geometry const& other) const = default;

  constexpr bool IsNull() const { return width <= 0 || height <= 0; }

  constexpr bool IsInside(Point const& pt) const
  {
    return pt.x >= x && pt.x < (x + width) && pt.y >= y && pt.y < (y + height);
  }

  constexpr Geometry GetExpand(int dx, int dy) const
  {
    return Geometry(x - dx, y - dy, std::max(0, width + 2 * dx), std::max(0, height + 2 * dy));
  }
};

} // namespace nux
