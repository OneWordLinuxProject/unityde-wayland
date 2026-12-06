#include "unity/shell/UnityShellController.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{
namespace shell
{

namespace
{

std::uint64_t NowMs()
{
  using namespace std::chrono;
  return static_cast<std::uint64_t>(
    duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

void SpawnFirstAvailable(std::vector<std::vector<char const*>> const& candidates)
{
  for (auto const& argv : candidates)
  {
    if (argv.empty() || !argv[0]) continue;
    gchar* found = g_find_program_in_path(argv[0]);
    if (!found) continue;
    g_free(found);
    std::vector<gchar*> mut;
    for (char const* a : argv) mut.push_back(a ? g_strdup(a) : nullptr);
    gboolean ok = g_spawn_async(nullptr, mut.data(), nullptr, G_SPAWN_SEARCH_PATH,
                                nullptr, nullptr, nullptr, nullptr);
    for (gchar* p : mut) g_free(p);
    if (ok) return;
  }
}

std::string UriToLocalPath(std::string const& uri)
{
  if (uri.empty()) return "";
  if (uri.rfind("file://", 0) == 0)
  {
    gchar* unesc = g_filename_from_uri(uri.c_str(), nullptr, nullptr);
    std::string res = unesc ? unesc : uri.substr(7);
    g_free(unesc);
    return res;
  }
  return uri;
}

void DrawWallpaperBackdrop(CairoSurfaceBuffer& buf,
                           BGHash& bghash,
                           nux::Geometry const& screen_geo,
                           std::string const& wallpaper_uri,
                           bool update_chameleon)
{
  if (screen_geo.width <= 0 || screen_geo.height <= 0)
    return;

  std::string path = UriToLocalPath(wallpaper_uri);
  std::error_code ec;
  if (!path.empty() && std::filesystem::exists(path, ec))
  {
    GError* err = nullptr;
    GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(
      path.c_str(), screen_geo.width, screen_geo.height, FALSE, &err);
    if (err) g_error_free(err);
    if (pb)
    {
      int pw = gdk_pixbuf_get_width(pb);
      int ph = gdk_pixbuf_get_height(pb);
      int nch = gdk_pixbuf_get_n_channels(pb);
      int rowstride = gdk_pixbuf_get_rowstride(pb);
      guchar const* px = gdk_pixbuf_get_pixels(pb);

      if (update_chameleon)
      {
        std::uint64_t rsum = 0, gsum = 0, bsum = 0, count = 0;
        int step_y = std::max(1, ph / 32);
        int step_x = std::max(1, pw / 32);
        for (int yy = 0; yy < ph; yy += step_y)
        {
          guchar const* row = px + yy * rowstride;
          for (int xx = 0; xx < pw; xx += step_x)
          {
            guchar const* p = row + xx * nch;
            rsum += p[0];
            gsum += p[1];
            bsum += p[2];
            ++count;
          }
        }
        if (count > 0)
        {
          bghash.UpdateFromColor(nux::Color(
            static_cast<int>(rsum / count),
            static_cast<int>(gsum / count),
            static_cast<int>(bsum / count), 255), true);
        }
      }

      cairo_t* cr = buf.BeginDraw(screen_geo.width, screen_geo.height);
      if (cr)
      {
        cairo_surface_t* img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
        unsigned char* dst = cairo_image_surface_get_data(img);
        int dst_stride = cairo_image_surface_get_stride(img);
        for (int yy = 0; yy < ph; ++yy)
        {
          guchar const* srow = px + yy * rowstride;
          std::uint32_t* drow = reinterpret_cast<std::uint32_t*>(dst + yy * dst_stride);
          for (int xx = 0; xx < pw; ++xx)
          {
            guchar const* p = srow + xx * nch;
            std::uint8_t r = p[0];
            std::uint8_t g = p[1];
            std::uint8_t b = p[2];
            drow[xx] = (0xFFu << 24) | (r << 16) | (g << 8) | b;
          }
        }
        cairo_surface_mark_dirty(img);
        cairo_set_source_surface(cr, img, 0, 0);
        cairo_paint(cr);
        cairo_surface_destroy(img);
        buf.EndDrawAndUpload(0, 0, 1.0f);
      }
      g_object_unref(pb);
      return;
    }
  }

  cairo_t* cr = buf.BeginDraw(screen_geo.width, screen_geo.height);
  if (!cr)
    return;

  draw::DrawWallpaperGradient(cr, screen_geo.width, screen_geo.height, 0, 0, bghash.CurrentColor());

  buf.EndDrawAndUpload(0, 0, 1.0f);
}

} // namespace

UnityShellController::UnityShellController(WaylandWindowManager& wm,
                                           GridManager& grid,
                                           ExpoSpreadController& expo_spread,
                                           ui::EdgeBarrierController& barriers,
                                           uw_compositor_t* comp)
  : wm_(wm)
  , grid_(grid)
  , expo_spread_(expo_spread)
  , barriers_(barriers)
  , comp_(comp)
  , bamf_(wm)
  , wallpaper_buf_(comp, UW_LAYER_BACKGROUND)
  , launcher_(wm, bamf_, bghash_, comp)
  , panel_(wm, bamf_, comp)
  , dash_(bghash_, comp)
  , hud_(bghash_, comp)
  , switcher_(wm, bamf_, bghash_, comp)
  , lockscreen_(bghash_, comp)
  , decorator_(wm, grid, comp)
  , desktop_menu_(comp)
  , run_cmd_(bghash_, comp)
{
  barriers_.launcher_reveal_requested.connect([this](int /*y*/) {
    launcher_.TriggerReveal();
  });

  bamf_.changed.connect([this]() {
    panel_.Refresh();
  });

  bamf_.favorites_changed.connect([this](std::vector<std::string> const&) {
    panel_.Refresh();
  });

  launcher_.bfb_clicked.connect([this]() {
    hud_.Hide();
    dash_.Toggle(DashView::Scope::HOME);
  });

  launcher_.expo_clicked.connect([this]() {
    dash_.Hide();
    hud_.Hide();
    expo_spread_.ToggleExpo();
  });

  launcher_.show_desktop_clicked.connect([this]() {
    wm_.ShowDesktop();
  });

  run_cmd_.visibility_changed.connect([this](bool open) {
    if (open)
    {
      dash_.Hide();
      hud_.Hide();
      desktop_menu_.Hide();
      panel_.SetDashOrHudTitle(i18n::Tr("Run a command"));
    }
    else if (!dash_.IsVisible() && !hud_.IsVisible())
    {
      panel_.SetDashOrHudTitle("");
    }
  });

  desktop_menu_.action_triggered.connect([this](std::string const&) {
    panel_.Refresh();
  });

  dash_.visibility_changed.connect([this](bool open) {
    if (open)
    {
      hud_.Hide();
      run_cmd_.Hide();
      desktop_menu_.Hide();
    }
    launcher_.SetDashOpen(open);
    panel_.SetDashOrHudTitle(open ? i18n::Tr("Dash Home") : "");
  });

  hud_.visibility_changed.connect([this](bool open) {
    if (open)
    {
      dash_.Hide();
      run_cmd_.Hide();
      desktop_menu_.Hide();
    }
    panel_.SetDashOrHudTitle(open ? i18n::Tr("HUD") : "");
  });

  hud_.command_executed.connect([this](std::string const& action) {
    Window active = wm_.GetActiveWindow();
    if (active == 0)
      return;
    if (action.rfind("wm.maximize:", 0) == 0)
      wm_.Maximize(active);
    else if (action.rfind("wm.minimize:", 0) == 0)
      wm_.Minimize(active);
    else if (action.rfind("win.close:", 0) == 0)
      wm_.Close(active);
  });

  panel_.lock_requested.connect([this]() {
    lockscreen_.Lock();
  });

  lockscreen_.lock_state_changed.connect([this](bool locked) {
    OnLockStateChanged(locked);
  });

  bghash_.color_changed.connect([this](nux::Color const&) {
    DrawWallpaperBackdrop(wallpaper_buf_, bghash_, wm_.GetScreenGeometry(), current_wallpaper_uri_, false);
  });

  panel_.AttachServices(&appmenu_, &indicators_);
  hud_.AttachAppMenu(&appmenu_);

  indicators_.lock_requested.connect([this]() { lockscreen_.Lock(); });
  indicators_.logout_requested.connect([this]() {
    if (comp_) uw_compositor_stop(comp_);
  });

  gsettings_.changed.connect([this](settings::UnitySettingsState const& st) {
    ApplyLiveSettings(st);
  });

  i18n::Init();
  gsettings_.Start();
  appmenu_.Start();
  indicators_.Start();
  bamf_.Start();

  ApplyLiveSettings(gsettings_.State());
}

UnityShellController::~UnityShellController()
{
  bamf_.Stop();
  indicators_.Stop();
  appmenu_.Stop();
  gsettings_.Stop();
}

void UnityShellController::ApplyLiveSettings(settings::UnitySettingsState const& st)
{
  launcher_.ApplySettings(st.icon_size, st.launcher_opacity, st.launcher_hide_mode != 0);
  launcher_.SetWorkspacesEnabled(st.workspaces_enabled);
  launcher_.SetShowDesktopIcon(st.show_desktop_icon);
  panel_.SetOpacity(st.panel_opacity);
  panel_.SetAlwaysShowMenus(st.always_show_menus);
  bghash_.OverrideColor(settings::UnitySettingsState::ParseColorOrTransparent(st.background_color));
  if (!st.favorites.empty())
    bamf_.SetFavorites(st.favorites);

  if (st.wallpaper_uri != current_wallpaper_uri_)
  {
    current_wallpaper_uri_ = st.wallpaper_uri;
    DrawWallpaperBackdrop(wallpaper_buf_, bghash_, wm_.GetScreenGeometry(), current_wallpaper_uri_, true);
  }

  ui::EdgeBarrierConfig bcfg = barriers_.Config();
  bcfg.reveal_pressure = st.reveal_pressure;
  bcfg.overcome_pressure = st.overcome_pressure;
  bcfg.decay_rate = st.decay_rate;
  bcfg.stop_velocity = st.stop_velocity;
  bcfg.edge_responsiveness = st.edge_responsiveness;
  barriers_.SetConfig(bcfg);

  auto sgeo = wm_.GetScreenGeometry();
  dash_.RefreshLocale();
  dash_.Relayout(sgeo, launcher_.VisibleWidth(), PanelView::kPanelHeight);
  hud_.Relayout(sgeo, launcher_.VisibleWidth(), PanelView::kPanelHeight);
  indicators_.Refresh();
  bamf_.Refresh();
  panel_.Refresh();
}

void UnityShellController::OnOutputUpdated(nux::Geometry const& screen_geo)
{
  DrawWallpaperBackdrop(wallpaper_buf_, bghash_, screen_geo, current_wallpaper_uri_, false);
  launcher_.Relayout(screen_geo);
  panel_.Relayout(screen_geo);
  dash_.Relayout(screen_geo, launcher_.VisibleWidth(), PanelView::kPanelHeight);
  hud_.Relayout(screen_geo, launcher_.VisibleWidth(), PanelView::kPanelHeight);
  switcher_.Relayout(screen_geo);
  lockscreen_.Relayout(screen_geo);
  desktop_menu_.Relayout(screen_geo, launcher_.VisibleWidth(), PanelView::kPanelHeight);
  run_cmd_.Relayout(screen_geo, launcher_.VisibleWidth(), PanelView::kPanelHeight);
  decorator_.RefreshAll();
}

void UnityShellController::OnWindowsChanged()
{
  bamf_.Refresh();
  panel_.Refresh();
  decorator_.RefreshAll();
}

void UnityShellController::OnWindowStateChanged(Window wid)
{
  bamf_.Refresh();
  panel_.Refresh();
  decorator_.UpdateWindow(wid);
}

void UnityShellController::OnWindowMetadataChanged(Window wid)
{
  panel_.Refresh();
  decorator_.UpdateWindow(wid);
}

void UnityShellController::OnWindowDestroyed(Window wid)
{
  decorator_.RemoveWindow(wid);
  bamf_.Refresh();
  panel_.Refresh();
}

void UnityShellController::OnLockStateChanged(bool locked)
{
  external_locked_ = locked && !lockscreen_.IsLocked();
  bool any_locked = locked || lockscreen_.IsLocked();
  launcher_.SetLocked(any_locked);
  panel_.SetLocked(any_locked);
  if (any_locked)
  {
    dash_.Hide();
    hud_.Hide();
    run_cmd_.Hide();
    desktop_menu_.Hide();
    switcher_.CancelAndHide();
    expo_spread_.ExitExpo();
    expo_spread_.ExitSpread();
  }
}

bool UnityShellController::HandlePointerMotion(double lx, double ly)
{
  if (lockscreen_.IsLocked())
    return true;
  if (external_locked_)
    return false;

  if (decorator_.IsInteracting() && decorator_.HandlePointerMotion(lx, ly))
    return true;
  if (desktop_menu_.IsVisible() && desktop_menu_.HandlePointerMotion(lx, ly))
    return true;
  if (run_cmd_.IsVisible() && run_cmd_.HandlePointerMotion(lx, ly))
    return true;
  if (panel_.IsPopupOpen() && panel_.HandlePointerMotion(lx, ly))
    return true;
  if (hud_.HandlePointerMotion(lx, ly))
    return true;
  if (dash_.HandlePointerMotion(lx, ly))
    return true;
  if (panel_.HandlePointerMotion(lx, ly))
    return true;
  if (launcher_.HandlePointerMotion(lx, ly))
    return true;
  decorator_.HandlePointerMotion(lx, ly);
  return false;
}

bool UnityShellController::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed, std::uint32_t time_ms)
{
  if (lockscreen_.IsLocked())
    return lockscreen_.HandlePointerButton(lx, ly, button, pressed);
  if (external_locked_)
    return false;

  if (pressed)
  {
    if (super_held_)
      super_tap_cancelled_ = true;
    if (alt_held_)
      alt_tap_cancelled_ = true;
  }

  if (decorator_.IsInteracting() && decorator_.HandlePointerButton(lx, ly, button, pressed, time_ms))
    return true;
  if (desktop_menu_.IsVisible())
  {
    if (desktop_menu_.HandlePointerButton(lx, ly, button, pressed))
      return true;
  }
  if (run_cmd_.IsVisible())
  {
    if (run_cmd_.HandlePointerButton(lx, ly, button, pressed))
      return true;
  }
  if (panel_.IsPopupOpen() && panel_.HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (launcher_.IsQuicklistOpen() && launcher_.HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (panel_.HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (launcher_.HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (hud_.HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (dash_.HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (decorator_.HandlePointerButton(lx, ly, button, pressed, time_ms))
    return true;

  // Empty desktop right-click opens Context Menu (BTN_RIGHT = 273)
  if (pressed && button == 273)
  {
    uw_window_t* hit = comp_ ? uw_compositor_window_at(comp_, lx, ly) : nullptr;
    if (!hit)
    {
      desktop_menu_.ShowAt(static_cast<int>(lx), static_cast<int>(ly));
      return true;
    }
  }
  return false;
}

void UnityShellController::CancelModifierTaps()
{
  if (super_held_)
    super_tap_cancelled_ = true;
  if (alt_held_)
    alt_tap_cancelled_ = true;
}

bool UnityShellController::HandlePointerAxis(double lx, double ly, std::uint32_t orientation,
                                             double delta, std::int32_t delta_discrete)
{
  if (lockscreen_.IsLocked())
    return true;
  if (external_locked_)
    return false;

  if (panel_.HandlePointerAxis(lx, ly, orientation, delta, delta_discrete))
    return true;
  if (desktop_menu_.IsVisible() || run_cmd_.IsVisible())
    return true;
  if (hud_.IsVisible() || dash_.IsVisible())
    return true;
  if (lx >= 0.0 && lx < launcher_.VisibleWidth() && ly >= PanelView::kPanelHeight)
    return true;
  return false;
}

bool UnityShellController::HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed)
{
  if (lockscreen_.IsLocked())
    return lockscreen_.HandleKey(keysym, modifiers, pressed);
  if (external_locked_)
    return false;

  // WLR_MODIFIER_SHIFT=1<<0, WLR_MODIFIER_CTRL=1<<2, WLR_MODIFIER_ALT=1<<3, WLR_MODIFIER_LOGO=1<<6
  bool shift = (modifiers & (1u << 0)) != 0;
  bool ctrl  = (modifiers & (1u << 2)) != 0;
  bool alt   = (modifiers & (1u << 3)) != 0;
  bool logo  = (modifiers & (1u << 6)) != 0;

  // Super tap & hold tracking (dash_tap_duration = 250ms)
  if (keysym == XKB_KEY_Super_L || keysym == XKB_KEY_Super_R)
  {
    if (pressed)
    {
      if (!super_held_)
      {
        super_held_ = true;
        super_tap_cancelled_ = false;
        super_press_ms_ = NowMs();
        if (!dash_.IsVisible() && !switcher_.IsVisible())
          launcher_.SetShortcutHintsVisible(true);
      }
    }
    else
    {
      super_held_ = false;
      launcher_.SetShortcutHintsVisible(false);
      if (switcher_.IsVisible() && switcher_using_super_)
      {
        switcher_.CommitAndHide();
        return true;
      }
      if (!super_tap_cancelled_ && (NowMs() - super_press_ms_) <= static_cast<std::uint64_t>(kSuperTapDurationMs))
      {
        dash_.Toggle(DashView::Scope::HOME);
        return true;
      }
    }
    return true;
  }

  // Alt tap & hold tracking (HUD on tap <= 250ms, panel menus while held)
  if (keysym == XKB_KEY_Alt_L || keysym == XKB_KEY_Alt_R)
  {
    if (pressed)
    {
      if (!alt_held_)
      {
        alt_held_ = true;
        alt_tap_cancelled_ = false;
        alt_press_ms_ = NowMs();
        panel_.SetAltHeld(true);
      }
    }
    else
    {
      alt_held_ = false;
      panel_.SetAltHeld(false);
      if (switcher_.IsVisible() && !switcher_using_super_)
      {
        switcher_.CommitAndHide();
        return false; // Deliver Alt release to previously focused client so Alt doesn't get stuck
      }
      if (!alt_tap_cancelled_ && (NowMs() - alt_press_ms_) <= static_cast<std::uint64_t>(kSuperTapDurationMs))
      {
        Window active = wm_.GetActiveWindow();
        std::string app_id = active ? wm_.GetWindowAppId(active) : "";
        std::string app_name = active ? wm_.GetWindowName(active) : i18n::Tr("Desktop");
        if (auto const* bapp = bamf_.GetActiveApp())
        {
          if (!bapp->name.empty())
            app_name = bapp->name;
          if (!bapp->icon.empty() && app_id.empty())
            app_id = bapp->icon;
        }
        hud_.SetActiveWindowId(static_cast<std::uint32_t>(active));
        hud_.Toggle(app_id, app_name);
        return false; // Deliver Alt release so Alt never sticks down in clients
      }
    }
    return false;
  }

  if (pressed)
  {
    if (super_held_)
      super_tap_cancelled_ = true;
    if (alt_held_)
      alt_tap_cancelled_ = true;
  }

  if (!pressed)
    return dash_.IsVisible() || hud_.IsVisible() || switcher_.IsVisible();

  // Alt+Tab / Super+Tab Switcher
  if ((alt || logo) && !ctrl && (keysym == XKB_KEY_Tab || keysym == XKB_KEY_ISO_Left_Tab))
  {
    bool forward = !shift && (keysym == XKB_KEY_Tab);
    if (switcher_.IsVisible())
    {
      switcher_.Step(forward);
    }
    else
    {
      switcher_using_super_ = logo;
      switcher_.Initiate(forward, logo);
    }
    return true;
  }

  if (switcher_.IsVisible())
  {
    if (keysym == XKB_KEY_Escape)
    {
      switcher_.CancelAndHide();
      return true;
    }
    return true;
  }

  // Lock screen: Super+L or Ctrl+Alt+L
  if ((logo && !ctrl && !alt && (keysym == XKB_KEY_l || keysym == XKB_KEY_L)) ||
      (ctrl && alt && !logo && (keysym == XKB_KEY_l || keysym == XKB_KEY_L)))
  {
    lockscreen_.Lock();
    return true;
  }

  // Show Desktop: Super+D or Ctrl+Super+D
  if (logo && !alt && (keysym == XKB_KEY_d || keysym == XKB_KEY_D))
  {
    wm_.ShowDesktop();
    return true;
  }

  // Close active window: Alt+F4
  if (alt && !ctrl && !logo && keysym == XKB_KEY_F4)
  {
    if (Window active = wm_.GetActiveWindow())
      wm_.Close(active);
    return true;
  }

  // Ctrl+Alt+T: Launch Terminal
  if (ctrl && alt && !logo && (keysym == XKB_KEY_t || keysym == XKB_KEY_T))
  {
    SpawnFirstAvailable({
      {"ptyxis", nullptr},
      {"x-terminal-emulator", nullptr},
      {"gnome-terminal", nullptr},
      {"xterm", nullptr},
    });
    return true;
  }

  // Super+E: Launch File Manager
  if (logo && !ctrl && !alt && (keysym == XKB_KEY_e || keysym == XKB_KEY_E))
  {
    std::string home = g_get_home_dir() ? g_get_home_dir() : "/";
    SpawnFirstAvailable({
      {"nautilus", home.c_str(), nullptr},
      {"xdg-open", home.c_str(), nullptr},
    });
    return true;
  }

  // Alt+F2: Run a Command glass dialog
  if (alt && !ctrl && !logo && keysym == XKB_KEY_F2)
  {
    hud_.Hide();
    dash_.Hide();
    desktop_menu_.Hide();
    run_cmd_.Toggle();
    return true;
  }

  if (run_cmd_.IsVisible())
    return run_cmd_.HandleKey(keysym, modifiers, pressed);
  if (desktop_menu_.IsVisible() && pressed && keysym == XKB_KEY_Escape)
  {
    desktop_menu_.Hide();
    return true;
  }

  // Super+H: toggle Launcher autohide
  if (logo && !ctrl && !alt && (keysym == XKB_KEY_h || keysym == XKB_KEY_H))
  {
    launcher_.ToggleAutoHide();
    return true;
  }

  // PrintScreen: Save screenshot asynchronously via grim
  if (!ctrl && !alt && !logo && keysym == XKB_KEY_Print)
  {
    char const* pic_dir = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
    std::string dir = (pic_dir && *pic_dir)
      ? std::string(pic_dir)
      : (g_get_home_dir() ? std::string(g_get_home_dir()) : "/tmp");
    g_mkdir_with_parents(dir.c_str(), 0755);

    std::time_t now_t = std::time(nullptr);
    std::tm tm_now{};
    localtime_r(&now_t, &tm_now);
    char ts_buf[64]{};
    std::strftime(ts_buf, sizeof(ts_buf), "%Y%m%d_%H%M%S", &tm_now);
    std::string prefix = i18n::IsTurkish() ? "/Ekran_Goruntusu_" : "/Screenshot_";
    std::string out_path = dir + prefix + ts_buf + ".png";

    gchar* grim_bin = g_find_program_in_path("grim");
    if (grim_bin)
    {
      gchar* argv[] = {grim_bin, const_cast<gchar*>(out_path.c_str()), nullptr};
      GError* err = nullptr;
      g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, &err);
      if (err) g_error_free(err);
      g_free(grim_bin);
    }
    return true;
  }

  // Super+1..9, 0: Launcher quick shortcuts
  if (logo && !ctrl && !alt)
  {
    if (keysym >= XKB_KEY_1 && keysym <= XKB_KEY_9)
    {
      launcher_.ActivateShortcutNumber(static_cast<int>(keysym - XKB_KEY_0));
      return true;
    }
    if (keysym == XKB_KEY_0)
    {
      launcher_.ActivateShortcutNumber(0);
      return true;
    }
  }

  if (desktop_menu_.IsVisible() && desktop_menu_.HandleKey(keysym, modifiers, pressed))
    return true;
  if (run_cmd_.IsVisible() && run_cmd_.HandleKey(keysym, modifiers, pressed))
    return true;
  if (hud_.IsVisible())
    return hud_.HandleKey(keysym, modifiers, pressed);
  if (dash_.IsVisible())
    return dash_.HandleKey(keysym, modifiers, pressed);

  return false;
}

} // namespace shell
} // namespace unity
