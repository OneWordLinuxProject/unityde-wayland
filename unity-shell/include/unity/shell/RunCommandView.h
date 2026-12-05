#pragma once

#include <string>
#include <vector>

#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

// Unity 7.4.5 Alt+F2 Run a Command glass dialog
class RunCommandView
{
public:
  RunCommandView(BGHash& bghash, uw_compositor_t* comp);
  ~RunCommandView() = default;

  void Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height);
  void Show();
  void Hide();
  void Toggle();
  bool IsVisible() const { return visible_; }

  void SetCommand(std::string const& cmd);
  std::string const& Command() const { return command_; }
  std::vector<std::string> const& Suggestions() const { return filtered_; }
  std::vector<std::string> const& History() const { return history_; }

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);

  nux::Geometry DialogGeometry() const { return dialog_geo_; }

  nux::Signal<std::string const&> command_launched;
  nux::Signal<bool> visibility_changed;

private:
  void RebuildSuggestions();
  void ExecuteCurrent(std::string const& cmd);
  void Render();

  BGHash& bghash_;
  CairoSurfaceBuffer buf_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};
  int launcher_w_ = 66;
  int panel_h_ = 24;
  nux::Geometry dialog_geo_;
  bool visible_ = false;
  std::string command_;
  int selected_idx_ = 0;

  std::vector<std::string> history_;
  std::vector<std::string> filtered_;
  std::vector<nux::Geometry> item_rects_;
};

} // namespace shell
} // namespace unity
