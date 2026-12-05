#pragma once

#include <string>
#include <vector>

#include "nux/Animation.h"
#include "nux/Geometry.h"
#include "unity/WaylandWindowManager.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/BamfClient.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

// Exact Unity 7.4.5 launcher/SwitcherView.cpp (150px tile, 128px icon, 250ms animation)
class SwitcherView
{
public:
  SwitcherView(WaylandWindowManager& wm, BamfClient& bamf, BGHash& bghash, uw_compositor_t* comp);
  ~SwitcherView() = default;

  void Relayout(nux::Geometry const& screen_geo);
  void Initiate(bool forward, bool all_workspaces);
  void Step(bool forward);
  void CommitAndHide();
  void CancelAndHide();

  bool IsVisible() const { return visible_; }

  static int constexpr kTileSize = 150;       // SwitcherView.cpp TILE_SIZE = 150_em
  static int constexpr kIconSize = 128;       // SwitcherView.cpp ICON_SIZE = 128_em
  static int constexpr kBorderSize = 50;      // SwitcherView.cpp BORDER_SIZE = 50_em
  static int constexpr kFlatSpacing = 20;     // SwitcherView.cpp FLAT_SPACING = 20_em
  static int constexpr kAnimLengthMs = 250;   // SwitcherView.cpp ANIMATION_LENGTH = 250

private:
  struct SwitcherItem
  {
    Window window_id = 0;
    std::string title;
    std::string icon;
  };

  void Render();

  WaylandWindowManager& wm_;
  BamfClient& bamf_;
  BGHash& bghash_;
  CairoSurfaceBuffer buf_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};

  bool visible_ = false;
  float opacity_ = 0.0f;
  int selected_idx_ = 0;
  nux::animation::AnimateValue<float> anim_;
  std::vector<SwitcherItem> items_;
};

} // namespace shell
} // namespace unity
