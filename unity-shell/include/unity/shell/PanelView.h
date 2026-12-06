#pragma once

#include <string>
#include <vector>

#include "nux/Animation.h"
#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/WaylandWindowManager.h"
#include "unity/settings/AppMenuRegistrar.h"
#include "unity/settings/SystemIndicators.h"
#include "unity/shell/BamfClient.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

// Exact Unity 7.4.5 panel/PanelStyle.cpp + PanelView.cpp + PanelMenuView.cpp
class PanelView
{
public:
  PanelView(WaylandWindowManager& wm, BamfClient& bamf, uw_compositor_t* comp);
  ~PanelView();

  void AttachServices(settings::AppMenuRegistrar* appmenu, settings::IndicatorClient* indicators);

  void Relayout(nux::Geometry const& screen_geo);
  void SetLocked(bool locked);
  void SetDashOrHudTitle(std::string const& overlay_title);
  void SetAltHeld(bool alt_held);
  void SetOpacity(float opacity);
  void SetAlwaysShowMenus(bool always_show);
  void Refresh();
  void ClosePopup();
  bool OpenIndicatorById(std::string const& id);

  bool IsPopupOpen() const { return popup_kind_ != PopupKind::NONE; }
  std::string const& OpenIndicatorId() const { return popup_indicator_id_; }
  nux::Geometry PopupGeometry() const { return popup_geo_; }
  bool HandlePointerMotion(double lx, double ly);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);
  bool HandlePointerAxis(double lx, double ly, std::uint32_t orientation, double delta, std::int32_t delta_discrete);

  static int constexpr kPanelHeight = 24;   // PanelStyle.cpp BASE_PANEL_HEIGHT = 24
  static int constexpr kButtonSize = 16;    // PanelStyle.cpp BUTTONS_SIZE = 16
  static int constexpr kButtonPadding = 1;  // PanelStyle.cpp BUTTONS_PADDING = 1

  nux::Signal<std::string const&> menu_action_triggered;
  nux::Signal<> lock_requested;

private:
  enum class PopupKind { NONE, APPMENU, INDICATOR };

  struct MenuHitBox
  {
    std::int32_t item_id = 0;
    std::string label;
    nux::Geometry rect;
  };

  struct PopupRowHitBox
  {
    std::string action_id;
    std::int32_t dbusmenu_id = 0;
    std::string label;
    bool separator = false;
    bool enabled = true;
    nux::Geometry rect;
  };

  void Render();
  void RenderPopup();
  void RenderSoundPopup(cairo_t* cr);
  void RenderNetworkPopup(cairo_t* cr);
  void RenderCalendarPopup(cairo_t* cr);
  void UpdateVolumeFromPointer(int lx);
  void OpenAppMenuPopup(MenuHitBox const& top_item, std::uint32_t wid);
  void OpenIndicatorPopup(settings::IndicatorEntry const& entry);

  WaylandWindowManager& wm_;
  BamfClient& bamf_;
  CairoSurfaceBuffer buf_;
  CairoSurfaceBuffer popup_buf_;
  settings::AppMenuRegistrar* appmenu_ = nullptr;
  settings::IndicatorClient* indicators_ = nullptr;
  nux::Geometry screen_geo_{0, 0, 1280, 800};

  bool locked_ = false;
  bool pointer_inside_ = false;
  bool alt_held_ = false;
  bool always_show_menus_ = false;
  float panel_opacity_ = 1.0f;
  float menu_alpha_ = 0.0f;
  std::string overlay_title_;

  nux::animation::AnimateValue<float> menu_fade_anim_;

  nux::Geometry close_btn_geo_;
  nux::Geometry min_btn_geo_;
  nux::Geometry max_btn_geo_;
  int hovered_btn_ = -1; // 0=close, 1=min, 2=max

  std::vector<MenuHitBox> appmenu_boxes_;
  std::vector<settings::IndicatorEntry> indicator_boxes_;

  // Active dropdown popup state (Global Menu or System Indicator)
  PopupKind popup_kind_ = PopupKind::NONE;
  std::uint32_t popup_wid_ = 0;
  std::int32_t popup_appmenu_id_ = 0;
  std::string popup_indicator_id_;
  nux::Geometry popup_geo_;
  int popup_hovered_ = -1;
  std::vector<PopupRowHitBox> popup_rows_;
  guint clock_timer_id_ = 0;
  std::string last_clock_label_;

  // Rich interactive popup controls
  bool dragging_volume_slider_ = false;
  nux::Geometry sound_mute_rect_;
  nux::Geometry sound_slider_rect_;
  nux::Geometry sound_prev_rect_;
  nux::Geometry sound_play_rect_;
  nux::Geometry sound_next_rect_;

  nux::Geometry net_wifi_toggle_rect_;
  struct WifiRowBox { std::string ssid; nux::Geometry rect; };
  std::vector<WifiRowBox> wifi_row_rects_;

  int cal_year_ = 2026;
  int cal_month_ = 0; // 0..11
  nux::Geometry cal_prev_rect_;
  nux::Geometry cal_next_rect_;
};

} // namespace shell
} // namespace unity
