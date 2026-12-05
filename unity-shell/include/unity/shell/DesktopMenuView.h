#pragma once

#include <string>
#include <vector>

#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

struct DesktopMenuItem
{
  std::string id;
  std::string label;
  bool separator_before = false;
  nux::Geometry hit_rect;
};

class DesktopMenuView
{
public:
  explicit DesktopMenuView(uw_compositor_t* comp);
  ~DesktopMenuView() = default;

  void Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height);
  void ShowAt(int lx, int ly);
  void Hide();
  bool IsVisible() const { return visible_; }

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);

  std::vector<DesktopMenuItem> const& Items() const { return items_; }
  nux::Geometry MenuGeometry() const { return menu_geo_; }

  static std::string CreateUniqueDesktopFolder(std::string const& base_dir = "");

  nux::Signal<std::string const&> action_triggered;

private:
  void ActivateItem(std::string const& id);
  void Render();

  CairoSurfaceBuffer buf_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};
  int launcher_w_ = 66;
  int panel_h_ = 24;
  nux::Geometry menu_geo_;
  bool visible_ = false;
  int hovered_idx_ = -1;
  std::vector<DesktopMenuItem> items_;
};

} // namespace shell
} // namespace unity
