#pragma once

#include <string>
#include <vector>

#include "nux/Animation.h"
#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/settings/AppMenuRegistrar.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

struct HudMenuEntry
{
  std::string command_path; // e.g. "File > New Window"
  std::string action_id;
  std::string app_id;
  std::uint32_t window_id = 0;
  std::int32_t dbusmenu_item_id = 0;
  int score = 0;
  std::vector<std::pair<std::size_t, std::size_t>> match_highlights;
  nux::Geometry hit_rect;
};

// Exact Unity 7.4.5 hud/HudController.cpp + hud/HudView.cpp
class HudView
{
public:
  HudView(BGHash& bghash, uw_compositor_t* comp);
  ~HudView() = default;

  void AttachAppMenu(settings::AppMenuRegistrar* appmenu) { appmenu_ = appmenu; }
  void SetActiveWindowId(std::uint32_t wid) { active_window_id_ = wid; }
  void Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height);
  void Show(std::string const& active_app_id, std::string const& active_app_name);
  void Hide();
  void Toggle(std::string const& active_app_id, std::string const& active_app_name);

  bool IsVisible() const { return visible_; }
  void SetQuery(std::string const& q);
  std::string const& Query() const { return query_; }
  std::vector<HudMenuEntry> const& Results() const { return results_; }

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);

  // Fuzzy subsequence/token matcher matching Unity HUD behavior
  static int ComputeFuzzyScore(std::string const& query, std::string const& candidate);

  static int constexpr kDefaultWidth = 960;   // HudView.cpp DEFAULT_WIDTH = 960_em
  static int constexpr kDefaultHeight = 276;  // HudView.cpp DEFAULT_HEIGHT = 276_em
  static int constexpr kFadeDurationMs = 90;  // HudController.cpp FADE_DURATION = 90
  static int constexpr kMaxResults = 6;       // UnityCore/Hud.cpp request_number_of_results = 6

  nux::Signal<std::string const&> command_executed;
  nux::Signal<bool> visibility_changed;

private:
  void PopulateMenuTreeForApp(std::string const& app_id, std::string const& app_name);
  void RebuildMatches();
  void ExecuteSelected();
  void Render();

  BGHash& bghash_;
  CairoSurfaceBuffer buf_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};
  nux::Geometry hud_geo_;
  int launcher_w_ = 66;
  int panel_h_ = 24;

  bool visible_ = false;
  float anim_progress_ = 0.0f;
  std::string active_app_id_;
  std::string active_app_name_;
  std::uint32_t active_window_id_ = 0;
  settings::AppMenuRegistrar* appmenu_ = nullptr;
  std::string query_;
  int selected_idx_ = 0;

  nux::animation::AnimateValue<float> anim_;
  std::vector<HudMenuEntry> menu_tree_;
  std::vector<HudMenuEntry> results_;
};

} // namespace shell
} // namespace unity
