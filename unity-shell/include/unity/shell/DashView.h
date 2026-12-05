#pragma once

#include <string>
#include <vector>

#include "nux/Animation.h"
#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

struct DashResultItem
{
  enum Kind { APPLICATION, FILE, COMMAND } kind = APPLICATION;
  std::string title;
  std::string subtitle;
  std::string icon;
  std::string uri_or_exec;
  std::string desktop_file;
  nux::Geometry hit_rect;
};

// Exact Unity 7.4.5 dash/DashView.cpp + DashController.cpp + dash-widgets.json
class DashView
{
public:
  DashView(BGHash& bghash, uw_compositor_t* comp);
  ~DashView() = default;

  enum class Scope { HOME = 0, APPLICATIONS = 1, FILES = 2, MUSIC = 3, VIDEOS = 4 };
  static int constexpr kScopeCount = 5;

  void RefreshLocale();

  void Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height);
  void Show(Scope initial_scope = Scope::HOME);
  void Hide();
  void Toggle(Scope initial_scope = Scope::HOME);

  bool IsVisible() const { return visible_; }
  std::string const& SearchQuery() const { return query_; }
  std::vector<DashResultItem> const& CurrentResults() const { return results_; }
  bool IsPreviewOpen() const { return preview_open_; }

  void SetSearchQuery(std::string const& q);
  void SetScope(Scope s);

  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);

  static int constexpr kFadeDurationMs = 90;       // DashController.cpp FADE_DURATION = 90
  static int constexpr kPreviewAnimMs = 250;       // DashView.cpp PREVIEW_ANIMATION_LENGTH = 250
  static int constexpr kColumns = 6;               // DASH_TILE_HORIZONTAL_COUNT = 6
  static int constexpr kBlurRadius = 3;            // BackgroundEffectHelper.cpp BLUR_RADIUS = 3
  static int constexpr kInnerCornerRadius = 5;     // OverlayRenderer.cpp INNER_CORNER_RADIUS = 5

  nux::Signal<bool> visibility_changed;
  nux::Signal<std::string const&> item_launched;

private:
  void IndexCatalog();
  void RebuildResults();
  void LaunchItem(DashResultItem const& item);
  void Render();

  BGHash& bghash_;
  CairoSurfaceBuffer buf_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};
  nux::Geometry dash_geo_;
  int launcher_w_ = 66;
  int panel_h_ = 24;

  bool visible_ = false;
  float opacity_ = 0.0f;
  Scope scope_ = Scope::HOME;
  std::string query_;
  int selected_idx_ = 0;

  bool preview_open_ = false;
  float preview_progress_ = 0.0f;
  DashResultItem preview_item_;

  nux::animation::AnimateValue<float> fade_anim_;
  nux::animation::AnimateValue<float> preview_anim_;

  std::vector<DashResultItem> app_catalog_;
  std::vector<DashResultItem> file_catalog_;
  std::vector<DashResultItem> results_;
  std::vector<nux::Geometry> scope_tabs_rects_;
};

} // namespace shell
} // namespace unity
