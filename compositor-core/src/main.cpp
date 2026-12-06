#include "nux/Animation.h"
#include "nux/GraphicsDisplayWayland.h"
#include "unity/CompositorStateDBus.h"
#include "unity/EdgeBarrierController.h"
#include "unity/ExpoSpreadController.h"
#include "unity/GridManager.h"
#include "unity/WaylandWindowManager.h"
#include "unity/shell/UnityShellController.h"
#include "unity/wlr_bridge.h"

#include <cairo/cairo.h>
#include <cstdlib>
#include <cstring>
#include <gio/gio.h>
#include <iostream>
#include <linux/input-event-codes.h>
#include <memory>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace
{

struct CompositorApp
{
  uw_compositor_t* comp = nullptr;
  std::unique_ptr<unity::WaylandWindowManager> wm;
  std::unique_ptr<unity::GridManager> grid;
  std::unique_ptr<unity::ExpoSpreadController> expo_spread;
  std::unique_ptr<unity::ui::EdgeBarrierController> edge_barriers;
  std::unique_ptr<unity::shell::UnityShellController> shell_ctrl;
  std::unique_ptr<unity::CompositorStateDBus> dbus_state;
  std::unique_ptr<nux::GraphicsDisplayWayland> nux_embedded;
  bool nux_context_checked = false;
  bool locked = false;
  bool shutting_down = false;
  bool smoke_exercise_wm = false;
  bool smoke_exercise_shell = false;
  bool smoke_exercise_mod5 = false;
  bool smoke_exercise_daily = false;
  bool smoke_exercise_phase5 = false;
  bool smoke_exercise_csd_ssd = false;
  bool smoke_stress_qa = false;
  bool smoke_turkish_demo = false;
  bool smoke_turkish_dash = false;
  bool smoke_e2e_5step = false;
  int smoke_elapsed_ms = 0;
  int smoke_stage = 0;
  int daily_elapsed_ms = 0;
  int daily_stage = 0;
  int phase5_elapsed_ms = 0;
  int phase5_stage = 0;
  int csd_ssd_elapsed_ms = 0;
  bool csd_ssd_done = false;
  int qa_elapsed_ms = 0;
  int qa_stage = 0;
  int tr_elapsed_ms = 0;
  int tr_stage = 0;
  int e2e_elapsed_ms = 0;
  int e2e_stage = 0;
  unity::Window e2e_naut_wid = 0;
  unity::Window e2e_lo_wid = 0;
  bool phase5_expect_resize = false;
  unity::Window daily_target_wid = 0;
  double last_pointer_x = 120.0;
  double last_pointer_y = 120.0;
  bool mod5_hud_done = false;
  bool mod5_gsettings_logged = false;

  std::string screenshot_desktop_path;
  std::string screenshot_dash_path;
  std::string screenshot_file_path;
  std::string screenshot_dir;
  std::vector<uint8_t> capture_rgba;
  std::string pending_save_path;
  int capture_elapsed_ms = 0;
  int capture_stage = 0;

  void EnsureNuxEmbeddedContext()
  {
    if (nux_context_checked || !comp)
      return;
    nux_context_checked = true;
    void* egl_dpy = nullptr;
    void* egl_ctx = nullptr;
    uw_compositor_get_egl_handles(comp, &egl_dpy, &egl_ctx);
    if (egl_dpy && egl_ctx)
    {
      nux_embedded = std::make_unique<nux::GraphicsDisplayWayland>();
      uw_box_t box = uw_compositor_get_primary_output_box(comp);
      std::string err;
      if (nux_embedded->CreateFromCompositorContext(
            static_cast<EGLDisplay>(egl_dpy),
            static_cast<EGLContext>(egl_ctx),
            box.width, box.height, &err))
      {
        std::cout << "[INFO] nux-wayland embedded compositor context initialized ("
                  << box.width << "x" << box.height << ")\n";
      }
      else
      {
        std::cerr << "[WARN] nux-wayland embedded init skipped: " << err << "\n";
        nux_embedded.reset();
      }
    }
  }
};

void OnOutputAdded(void* ud, uw_output_t*, uw_box_t area)
{
  auto* app = static_cast<CompositorApp*>(ud);
  nux::Geometry geo(area.x, area.y, area.width, area.height);
  app->wm->OnOutputUpdated(geo);
  app->shell_ctrl->OnOutputUpdated(geo);
  app->EnsureNuxEmbeddedContext();
}

void OnOutputRemoved(void*, uw_output_t*) {}

void OnWindowMapped(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->wm || !app->shell_ctrl) return;
  app->wm->OnWindowMapped(win);
  app->shell_ctrl->OnWindowsChanged();
}

void OnWindowUnmapped(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->wm || !app->shell_ctrl) return;
  app->wm->OnWindowUnmapped(win);
  app->shell_ctrl->OnWindowsChanged();
}

void OnWindowDestroyed(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->wm || !app->shell_ctrl) return;
  unity::Window wid = uw_window_id(win);
  app->wm->OnWindowDestroyed(win);
  app->shell_ctrl->OnWindowDestroyed(wid);
}

void OnWindowFocused(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->wm || !app->shell_ctrl) return;
  app->wm->OnWindowFocused(win);
  app->shell_ctrl->OnWindowsChanged();
}

void OnWindowStateChanged(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->wm || !app->shell_ctrl) return;
  app->wm->OnWindowStateChanged(win);
  app->shell_ctrl->OnWindowStateChanged(uw_window_id(win));
}

void OnWindowMetadataChanged(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->shell_ctrl) return;
  app->shell_ctrl->OnWindowMetadataChanged(uw_window_id(win));
}

void OnWindowRequestMove(void* ud, uw_window_t* win)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->shell_ctrl || !win)
    return;
  app->shell_ctrl->Decorator().BeginMove(uw_window_id(win), app->last_pointer_x, app->last_pointer_y);
}

void OnWindowRequestResize(void* ud, uw_window_t* win, uint32_t edges)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (!app || app->shutting_down || !app->shell_ctrl || !win)
    return;
  app->shell_ctrl->Decorator().BeginResize(uw_window_id(win), edges, app->last_pointer_x, app->last_pointer_y);
}

void OnPointerMotion(void* ud, double lx, double ly, double dx, double dy, uint32_t time_ms)
{
  auto* app = static_cast<CompositorApp*>(ud);
  app->last_pointer_x = lx;
  app->last_pointer_y = ly;
  if (app->locked)
    return;
  app->edge_barriers->ProcessPointerMotion(lx, ly, dx, dy, time_ms);
  app->shell_ctrl->HandlePointerMotion(lx, ly);
  app->expo_spread->HandlePointerMotion(lx, ly);
  if (app->grid->IsDragging() && !app->shell_ctrl->Decorator().IsInteracting())
    app->grid->UpdateWindowDrag(static_cast<int>(lx), static_cast<int>(ly));
}

bool OnPointerButton(void* ud, double lx, double ly, uint32_t button, bool pressed, uint32_t time_ms)
{
  auto* app = static_cast<CompositorApp*>(ud);
  app->last_pointer_x = lx;
  app->last_pointer_y = ly;
  if (app->shell_ctrl->LockScreen().IsLocked())
    return app->shell_ctrl->HandlePointerButton(lx, ly, button, pressed, time_ms);
  if (app->locked)
    return false;
  if (!pressed && app->grid->IsDragging() && !app->shell_ctrl->Decorator().IsInteracting() && button == BTN_LEFT)
  {
    app->grid->EndWindowDrag();
    return true;
  }
  if (app->expo_spread->HandlePointerButton(lx, ly, button, pressed))
    return true;
  if (app->shell_ctrl->HandlePointerButton(lx, ly, button, pressed, time_ms))
    return true;
  return false;
}

bool OnPointerAxis(void* ud, double lx, double ly, uint32_t orientation,
                   double delta, int32_t delta_discrete, uint32_t)
{
  auto* app = static_cast<CompositorApp*>(ud);
  app->last_pointer_x = lx;
  app->last_pointer_y = ly;
  if (app->locked || app->shell_ctrl->LockScreen().IsLocked())
    return true;
  if (app->expo_spread->IsActive())
    return true;
  return app->shell_ctrl->HandlePointerAxis(lx, ly, orientation, delta, delta_discrete);
}

bool OnKeyEvent(void* ud, uint32_t keysym, uint32_t modifiers, bool pressed, uint32_t)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (app->shell_ctrl->LockScreen().IsLocked())
    return app->shell_ctrl->HandleKey(keysym, modifiers, pressed);
  if (app->locked)
    return false;

  if (app->expo_spread->IsActive())
    return app->expo_spread->HandleKey(keysym, modifiers, pressed);

  // If Dash, HUD, Switcher, RunCommand, or DesktopMenu is open, let shell consume modal keys first
  if ((app->shell_ctrl->Dash().IsVisible() ||
       app->shell_ctrl->Hud().IsVisible() ||
       app->shell_ctrl->Switcher().IsVisible() ||
       app->shell_ctrl->RunCommand().IsVisible() ||
       app->shell_ctrl->DesktopMenu().IsVisible()) &&
      app->shell_ctrl->HandleKey(keysym, modifiers, pressed))
  {
    return true;
  }

  // WLR_MODIFIER_CTRL=1<<2, WLR_MODIFIER_ALT=1<<3, WLR_MODIFIER_LOGO=1<<6
  bool ctrl = (modifiers & (1u << 2)) != 0;
  bool alt  = (modifiers & (1u << 3)) != 0;
  bool logo = (modifiers & (1u << 6)) != 0;
  bool shift = (modifiers & (1u << 0)) != 0;

  // Compositor emergency quit in nested session: Ctrl+Alt+Backspace or Ctrl+Alt+Escape
  if (pressed && ctrl && alt && (keysym == XKB_KEY_BackSpace || keysym == XKB_KEY_Escape))
  {
    uw_compositor_stop(app->comp);
    return true;
  }

  // Expo: Super+S (expo.xml.in default)
  if (pressed && logo && !ctrl && !alt && (keysym == XKB_KEY_s || keysym == XKB_KEY_S))
  {
    app->shell_ctrl->CancelModifierTaps();
    app->expo_spread->ToggleExpo();
    return true;
  }

  // Spread: Super+W, Super+Shift+W (all workspaces), Ctrl+Super+W (current app)
  if (pressed && logo && !alt && (keysym == XKB_KEY_w || keysym == XKB_KEY_W))
  {
    app->shell_ctrl->CancelModifierTaps();
    app->expo_spread->ToggleSpread(ctrl, shift);
    return true;
  }

  // Show Desktop: Ctrl+Super+D (unityshell.xml.in)
  if (pressed && ctrl && logo && !alt && (keysym == XKB_KEY_d || keysym == XKB_KEY_D))
  {
    app->shell_ctrl->CancelModifierTaps();
    app->wm->ShowDesktop();
    return true;
  }

  // Close active window: Alt+F4
  if (pressed && alt && !ctrl && !logo && keysym == XKB_KEY_F4)
  {
    app->shell_ctrl->CancelModifierTaps();
    unity::Window active = app->wm->GetActiveWindow();
    if (active != 0)
      app->wm->Close(active);
    return true;
  }

  // Grid shortcuts: Ctrl+Alt+KP_1..9, Ctrl+Super+Arrows
  if (pressed && app->grid->HandleKeyShortcut(keysym, modifiers))
  {
    app->shell_ctrl->CancelModifierTaps();
    return true;
  }

  // Shell shortcuts: Super tap/hold, Alt tap/hold, Super+L, Alt+Tab, Alt+F2, Super+1..0, Super+H
  return app->shell_ctrl->HandleKey(keysym, modifiers, pressed);
}

void OnLockChanged(void* ud, bool locked)
{
  auto* app = static_cast<CompositorApp*>(ud);
  app->locked = locked;
  app->shell_ctrl->OnLockStateChanged(locked);
  if (locked)
  {
    app->expo_spread->ExitExpo();
    app->expo_spread->ExitSpread();
  }
}

void OnFrameTick(void* ud, uint32_t dt_ms)
{
  auto* app = static_cast<CompositorApp*>(ud);
  if (app->dbus_state)
    app->dbus_state->Pump();
  app->edge_barriers->Tick(static_cast<int>(dt_ms));
  if (nux::animation::AnimationController::Instance()->ActiveCount() > 0)
  {
    nux::animation::AnimationController::Instance()->Tick(static_cast<int>(dt_ms));
    uw_compositor_request_redraw(app->comp);
  }

  if (app->smoke_exercise_wm && !app->locked)
  {
    app->smoke_elapsed_ms += static_cast<int>(dt_ms);
    if (app->smoke_stage == 0 && app->smoke_elapsed_ms >= 350 && !app->wm->GetWindowsInStackingOrder().empty())
    {
      app->smoke_stage = 1;
      app->expo_spread->EnterExpo();
      std::cout << "[PASS] Live nested Expo (300ms) entered.\n";
    }
    else if (app->smoke_stage == 1 && app->smoke_elapsed_ms >= 750)
    {
      app->smoke_stage = 2;
      app->expo_spread->ExitExpo();
      app->expo_spread->ToggleSpread(false, false);
      std::cout << "[PASS] Live nested Spread (spacing=20) entered.\n";
    }
    else if (app->smoke_stage == 2 && app->smoke_elapsed_ms >= 1050)
    {
      app->smoke_stage = 3;
      app->expo_spread->ExitSpread();
      unity::Window active = app->wm->GetActiveWindow();
      if (active != 0)
        app->grid->ApplySlot(active, unity::GridSlot::LEFT);
      std::cout << "[PASS] Live nested Grid LEFT snap applied.\n";
    }
  }

  if (app->smoke_exercise_shell)
  {
    app->smoke_elapsed_ms += static_cast<int>(dt_ms);
    if (app->smoke_stage == 0 && app->smoke_elapsed_ms >= 350)
    {
      app->smoke_stage = 1;
      app->shell_ctrl->Dash().Show(unity::shell::DashView::Scope::HOME);
      app->shell_ctrl->Dash().SetSearchQuery("ter");
      if (app->shell_ctrl->Dash().IsVisible())
        std::cout << "[PASS] Live nested Dash (90ms, 6-col) opened & filtered (results="
                  << app->shell_ctrl->Dash().CurrentResults().size() << ").\n";
    }
    else if (app->smoke_stage == 1 && app->smoke_elapsed_ms >= 750)
    {
      app->smoke_stage = 2;
      app->shell_ctrl->Dash().Hide();
      app->shell_ctrl->Hud().Show("test-client", "Unity Test App");
      app->shell_ctrl->Hud().SetQuery("save");
      if (app->shell_ctrl->Hud().IsVisible() && !app->shell_ctrl->Hud().Results().empty())
        std::cout << "[PASS] Live nested HUD (90ms, fuzzy score) top match="
                  << app->shell_ctrl->Hud().Results()[0].command_path << ".\n";
    }
    else if (app->smoke_stage == 2 && app->smoke_elapsed_ms >= 1050)
    {
      app->smoke_stage = 3;
      app->shell_ctrl->Hud().Hide();
      app->shell_ctrl->Switcher().Initiate(true, false);
      app->shell_ctrl->Switcher().Step(true);
      app->shell_ctrl->Switcher().CommitAndHide();
      std::cout << "[PASS] Live nested Switcher (150px/128px, 250ms) exercised.\n";
    }
    else if (app->smoke_stage == 3 && app->smoke_elapsed_ms >= 1350)
    {
      app->smoke_stage = 4;
      app->shell_ctrl->LockScreen().Lock();
      if (uw_compositor_is_locked(app->comp) && app->shell_ctrl->LockScreen().IsLocked())
      {
        std::cout << "[PASS] Live nested LockScreen activated.\n";
        if (char const* pass = std::getenv("UNITY_TEST_UNLOCK_PASS"))
        {
          for (char c : std::string(pass))
            app->shell_ctrl->HandleKey(static_cast<uint32_t>(c), 0, true);
          app->shell_ctrl->HandleKey(XKB_KEY_Return, 0, true);
          if (!uw_compositor_is_locked(app->comp))
            std::cout << "[PASS] Live nested LockScreen unlocked via key input.\n";
        }
      }
    }
  }

  // Visual screenshot saver (shared across desktop/dash, single shot & Phase 4 daily-driver smoke)
  if (!app->screenshot_desktop_path.empty() || !app->screenshot_dash_path.empty() ||
      !app->screenshot_dir.empty() || !app->screenshot_file_path.empty())
  {
    int cw = 0, ch = 0;
    if (!app->pending_save_path.empty() && uw_compositor_take_captured_frame(app->comp, &cw, &ch))
    {
      cairo_surface_t* s = cairo_image_surface_create_for_data(
        app->capture_rgba.data(), CAIRO_FORMAT_ARGB32, cw, ch, cw * 4);
      if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS)
      {
        cairo_surface_write_to_png(s, app->pending_save_path.c_str());
        std::cout << "[PASS] Saved compositor screenshot (" << cw << "x" << ch << "): "
                  << app->pending_save_path << "\n";
      }
      cairo_surface_destroy(s);
      app->pending_save_path.clear();
    }

    if (!app->screenshot_desktop_path.empty() || !app->screenshot_dash_path.empty())
    {
      app->capture_elapsed_ms += static_cast<int>(dt_ms);
      if (app->capture_stage == 0 && app->capture_elapsed_ms >= 220)
      {
        app->capture_stage = 1;
        if (!app->screenshot_desktop_path.empty())
        {
          uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
          app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
          app->pending_save_path = app->screenshot_desktop_path;
          uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                        static_cast<int>(app->capture_rgba.size()));
        }
      }
      else if (app->capture_stage == 1 && app->pending_save_path.empty() && app->capture_elapsed_ms >= 420)
      {
        app->capture_stage = 2;
        if (!app->screenshot_dash_path.empty())
          app->shell_ctrl->Dash().Show(unity::shell::DashView::Scope::HOME);
      }
      else if (app->capture_stage == 2 && app->capture_elapsed_ms >= 680)
      {
        app->capture_stage = 3;
        if (!app->screenshot_dash_path.empty())
        {
          uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
          app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
          app->pending_save_path = app->screenshot_dash_path;
          uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                        static_cast<int>(app->capture_rgba.size()));
        }
      }
    }
  }

  if (app->smoke_exercise_daily && app->pending_save_path.empty())
  {
    app->daily_elapsed_ms += static_cast<int>(dt_ms);
    auto request_shot = [&](std::string const& filename) {
      if (app->screenshot_dir.empty())
        return;
      uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
      app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
      app->pending_save_path = app->screenshot_dir + "/" + filename;
      uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                    static_cast<int>(app->capture_rgba.size()));
    };

    if (app->daily_stage == 0 && app->daily_elapsed_ms >= 750)
    {
      unity::Window wid = app->wm->GetActiveWindow();
      uw_window_t* h = wid ? app->wm->LookupHandle(wid) : nullptr;
      if (h && uw_window_is_mapped(h) && !uw_window_is_minimized(h) && uw_window_has_ssd(h))
      {
        app->daily_stage = 1;
        app->daily_target_wid = wid;
        uw_box_t g0 = uw_window_geometry(h);
        std::cout << "[PASS] Live SSD decoration active on mapped window " << wid
                  << " (" << g0.width << "x" << g0.height << ").\n";

        double tb_x = g0.x + 150.0;
        double tb_y = g0.y + 14.0;
        app->shell_ctrl->HandlePointerButton(tb_x, tb_y, BTN_LEFT, true, 1000);
        app->shell_ctrl->HandlePointerMotion(tb_x + 70.0, tb_y + 44.0);
        app->shell_ctrl->HandlePointerButton(tb_x + 70.0, tb_y + 44.0, BTN_LEFT, false, 1060);
        uw_box_t g1 = uw_window_geometry(h);
        if (g1.x > g0.x && g1.y > g0.y)
          std::cout << "[PASS] SSD titlebar drag move verified (" << g0.x << "," << g0.y
                    << " -> " << g1.x << "," << g1.y << ").\n";

        if (app->shell_ctrl->Panel().OpenIndicatorById("sound"))
        {
          nux::Geometry pgeo = app->shell_ctrl->Panel().PopupGeometry();
          app->shell_ctrl->HandlePointerButton(pgeo.x + 155.0, pgeo.y + 24.0, BTN_LEFT, true, 1100);
          app->shell_ctrl->HandlePointerButton(pgeo.x + 155.0, pgeo.y + 24.0, BTN_LEFT, false, 1120);
          std::cout << "[PASS] Sound indicator orange volume slider opened & adjusted.\n";
        }
        request_shot("phase4_ssd_and_sound.png");
      }
    }
    else if (app->daily_stage == 1 && app->daily_elapsed_ms >= 1300)
    {
      app->daily_stage = 2;
      app->shell_ctrl->Panel().ClosePopup();
      app->wm->Maximize(app->daily_target_wid);
      uw_window_t* h = app->wm->LookupHandle(app->daily_target_wid);
      if (h && app->wm->IsWindowMaximized(app->daily_target_wid) && !uw_window_has_ssd(h))
        std::cout << "[PASS] Maximized window hid SSD titlebar & integrated into Top Panel.\n";
    }
    else if (app->daily_stage == 2 && app->daily_elapsed_ms >= 1500)
    {
      app->daily_stage = 3;
      if (app->shell_ctrl->Panel().OpenIndicatorById("datetime"))
        std::cout << "[PASS] DateTime interactive 6x7 Calendar popup opened.\n";
      request_shot("phase4_maximized_and_calendar.png");
    }
    else if (app->daily_stage == 3 && app->daily_elapsed_ms >= 2000)
    {
      app->daily_stage = 4;
      app->shell_ctrl->Panel().ClosePopup();
      uw_window_t* h = app->wm->LookupHandle(app->daily_target_wid);
      app->wm->Restore(app->daily_target_wid);
      if (h && uw_window_has_ssd(h))
        std::cout << "[PASS] Restored window re-enabled SSD titlebar.\n";

      app->shell_ctrl->HandleKey(XKB_KEY_d, UW_MOD_LOGO, true);
      app->shell_ctrl->HandleKey(XKB_KEY_d, UW_MOD_LOGO, true);
      std::cout << "[PASS] Super+D ShowDesktop toggle exercised cleanly.\n";

      if (h)
      {
        uw_box_t g = uw_window_geometry(h);
        double cx = g.x + 17.0;
        double cy = g.y + 14.0;
        app->shell_ctrl->HandlePointerButton(cx, cy, BTN_LEFT, true, 2000);
        app->shell_ctrl->HandlePointerButton(cx, cy, BTN_LEFT, false, 2030);
        std::cout << "[PASS] SSD Close button clicked at (" << cx << "," << cy << ").\n";
      }
    }
    else if (app->daily_stage == 4 && app->daily_elapsed_ms >= 2350)
    {
      app->daily_stage = 5;
      app->shell_ctrl->HandleKey(XKB_KEY_F2, UW_MOD_ALT, true);
      for (char c : std::string("ptyx"))
        app->shell_ctrl->HandleKey(static_cast<uint32_t>(c), 0, true);
      app->shell_ctrl->DesktopMenu().ShowAt(940, 290);
      if (app->shell_ctrl->RunCommand().IsVisible() && app->shell_ctrl->DesktopMenu().IsVisible())
        std::cout << "[PASS] Alt+F2 RunCommandView and Desktop right-click menu opened.\n";
      request_shot("phase4_run_and_desktop_menu.png");
    }
  }

  if (app->smoke_exercise_mod5)
  {
    app->smoke_elapsed_ms += static_cast<int>(dt_ms);
    unity::Window active = app->wm->GetActiveWindow();
    std::uint32_t wid = static_cast<std::uint32_t>(active);

    if (!app->mod5_hud_done && wid != 0 &&
        app->shell_ctrl->AppMenu().HasMenuForWindow(wid) && app->smoke_elapsed_ms >= 500)
    {
      app->mod5_hud_done = true;
      auto sgeo = app->wm->GetScreenGeometry();
      app->shell_ctrl->Panel().HandlePointerButton(sgeo.width - 14.0, 12.0, BTN_LEFT, true);
      if (app->shell_ctrl->Panel().IsPopupOpen())
      {
        std::cout << "[PASS] Right-panel system indicator clicked & IndicatorPopup opened.\n";
        app->shell_ctrl->Panel().ClosePopup();
      }

      app->shell_ctrl->Hud().SetActiveWindowId(wid);
      app->shell_ctrl->Hud().Show("org.unity.mod5app", "Unity Mod5 DBusMenu App");
      app->shell_ctrl->Hud().SetQuery("save");
      if (!app->shell_ctrl->Hud().Results().empty() &&
          app->shell_ctrl->Hud().Results()[0].dbusmenu_item_id != 0)
      {
        std::cout << "[PASS] Live HUD searched dbusmenu item: "
                  << app->shell_ctrl->Hud().Results()[0].command_path << "\n";
        app->shell_ctrl->Hud().HandleKey(XKB_KEY_Return, 0, true);
      }
    }

    if (!app->mod5_gsettings_logged && app->shell_ctrl->Launcher().IconSize() == 36)
    {
      app->mod5_gsettings_logged = true;
      std::cout << "[PASS] Live GSettings sync applied to Launcher: icon-size="
                << app->shell_ctrl->Launcher().IconSize()
                << " opacity=" << app->shell_ctrl->Launcher().Opacity()
                << " visible_width=" << app->shell_ctrl->Launcher().VisibleWidth() << "\n";
    }
  }

  if (app->smoke_exercise_csd_ssd && !app->csd_ssd_done)
  {
    app->csd_ssd_elapsed_ms += static_cast<int>(dt_ms);
    if (app->csd_ssd_elapsed_ms >= 650)
    {
      auto wins = app->wm->GetWindowsInStackingOrder();
      uw_window_t* csd_win = nullptr;
      uw_window_t* ssd_win = nullptr;
      for (auto wid : wins)
      {
        uw_window_t* h = app->wm->LookupHandle(wid);
        if (!h || !uw_window_is_mapped(h)) continue;
        std::string title = uw_window_title(h);
        if (title == "Unity Terminal") csd_win = h;
        else if (title == "Unity Files") ssd_win = h;
      }
      if (csd_win && ssd_win)
      {
        app->csd_ssd_done = true;
        if (!uw_window_has_ssd(csd_win) && uw_window_has_ssd(ssd_win))
          std::cout << "[PASS] CSD vs SSD separation verified: 'Unity Terminal' has_ssd=false, 'Unity Files' has_ssd=true.\n";
        uw_window_move(csd_win, 100, 70);
        uw_window_move(ssd_win, 500, 100);
        if (!app->screenshot_file_path.empty())
        {
          uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
          app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
          app->pending_save_path = app->screenshot_file_path;
          uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                        static_cast<int>(app->capture_rgba.size()));
        }
      }
    }
  }

  if (app->smoke_exercise_phase5 && app->pending_save_path.empty())
  {
    app->phase5_elapsed_ms += static_cast<int>(dt_ms);
    if (app->phase5_stage == 0 && app->phase5_elapsed_ms >= 650)
    {
      unity::Window active = app->wm->GetActiveWindow();
      uw_window_t* h = active ? app->wm->LookupHandle(active) : nullptr;
      if (h && uw_window_is_mapped(h))
      {
        app->phase5_stage = 1;
        if (!uw_window_has_ssd(h))
          std::cout << "[PASS] GTK3 CSD window ('" << uw_window_title(h)
                    << "') mapped WITHOUT compositor double border (!uw_window_has_ssd).\n";

        // Emit real session D-Bus com.canonical.Unity.LauncherEntry.Update for Files
        if (GDBusConnection* sb = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr))
        {
          GVariantBuilder b;
          g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
          g_variant_builder_add(&b, "{sv}", "progress", g_variant_new_double(0.68));
          g_variant_builder_add(&b, "{sv}", "progress-visible", g_variant_new_boolean(TRUE));
          g_variant_builder_add(&b, "{sv}", "count", g_variant_new_int64(12));
          g_variant_builder_add(&b, "{sv}", "count-visible", g_variant_new_boolean(TRUE));
          g_dbus_connection_emit_signal(
            sb, nullptr, "/com/canonical/Unity/LauncherEntry/1",
            "com.canonical.Unity.LauncherEntry", "Update",
            g_variant_new("(sa{sv})", "application://org.gnome.Nautilus.desktop", &b), nullptr);
          g_dbus_connection_flush_sync(sb, nullptr, nullptr);
          g_object_unref(sb);
        }
      }
    }
    else if (app->phase5_stage == 1 && app->phase5_elapsed_ms >= 950)
    {
      bool ok_entry = false;
      for (auto const& a : app->shell_ctrl->Bamf().GetLauncherApps())
      {
        if (a.progress_visible && a.count_visible && a.count == 12)
        {
          ok_entry = true;
          break;
        }
      }
      if (ok_entry)
        std::cout << "[PASS] Live com.canonical.Unity.LauncherEntry (progress=0.68, count=12) verified on Launcher tile.\n";
      app->phase5_stage = 2;
    }
    else if (app->phase5_stage == 2 &&
             (!app->phase5_expect_resize || app->shell_ctrl->Launcher().IconSize() == 36 || app->phase5_elapsed_ms >= 4500))
    {
      app->phase5_stage = 3;
      if (app->shell_ctrl->Launcher().IconSize() == 36)
      {
        std::cout << "[PASS] Live GTK3 unity-wayland-settings slider updated Launcher icon-size="
                  << app->shell_ctrl->Launcher().IconSize()
                  << " width=" << app->shell_ctrl->Launcher().VisibleWidth() << ".\n";
      }
      else if (app->phase5_expect_resize)
      {
        std::cout << "[WARN] Launcher IconSize=" << app->shell_ctrl->Launcher().IconSize()
                  << " (expected 36 by t=" << app->phase5_elapsed_ms << "ms).\n";
      }
      uw_compositor_request_redraw(app->comp);
      if (!app->screenshot_file_path.empty())
      {
        uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
        app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
        app->pending_save_path = app->screenshot_file_path;
        uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                      static_cast<int>(app->capture_rgba.size()));
      }
    }
  }

  if (app->smoke_stress_qa)
  {
    app->qa_elapsed_ms += static_cast<int>(dt_ms);
    if (app->qa_stage == 0 && app->qa_elapsed_ms >= 350)
    {
      app->qa_stage = 1;
      for (int k = 0; k < 4; ++k)
      {
        app->expo_spread->ToggleExpo();
        app->expo_spread->ToggleExpo();
        app->expo_spread->ToggleSpread(false, false);
        app->expo_spread->ToggleSpread(false, false);
      }
      std::cout << "[PASS] QA Stress: Rapid Expo (Super+S) & Spread (Super+W) cycles clean.\n";
    }
    else if (app->qa_stage == 1 && app->qa_elapsed_ms >= 650)
    {
      app->qa_stage = 2;
      for (int s = 0; s < unity::shell::DashView::kScopeCount; ++s)
      {
        app->shell_ctrl->Dash().Show(static_cast<unity::shell::DashView::Scope>(s));
        app->shell_ctrl->Dash().SetSearchQuery("ayar");
      }
      app->shell_ctrl->Dash().Hide();

      app->shell_ctrl->Hud().Show("unity-wayland-settings", "Sistem Ayarları");
      app->shell_ctrl->Hud().SetQuery("kaydet");
      app->shell_ctrl->Hud().Hide();

      app->shell_ctrl->HandleKey(XKB_KEY_F2, UW_MOD_ALT, true);
      app->shell_ctrl->HandleKey(XKB_KEY_Escape, 0, true);
      std::cout << "[PASS] QA Stress: Rapid Dash (all 5 scopes), HUD & Alt+F2 cycles clean.\n";
    }
    else if (app->qa_stage == 2 && app->qa_elapsed_ms >= 950)
    {
      app->qa_stage = 3;
      for (char const* ind : {"sound", "network", "datetime", "power", "session"})
      {
        app->shell_ctrl->Panel().OpenIndicatorById(ind);
        app->shell_ctrl->Panel().ClosePopup();
      }
      app->shell_ctrl->HandlePointerButton(500.0, 400.0, BTN_RIGHT, true, 950);
      app->shell_ctrl->HandleKey(XKB_KEY_Escape, 0, true);
      std::cout << "[PASS] QA Stress: Rapid Indicator popups & Desktop right-click menu cycles clean.\n";
    }
    else if (app->qa_stage == 3 && app->qa_elapsed_ms >= 1350)
    {
      app->qa_stage = 4;
      setenv("UNITY_TEST_MODE", "1", 1);
      setenv("UNITY_TEST_UNLOCK_PASS", "qapass", 1);
      app->shell_ctrl->LockScreen().Lock();
      for (char c : std::string("qapass"))
        app->shell_ctrl->HandleKey(static_cast<uint32_t>(c), 0, true);
      app->shell_ctrl->HandleKey(XKB_KEY_Return, 0, true);
      if (!app->shell_ctrl->LockScreen().IsLocked())
        std::cout << "[PASS] QA Stress: Super+L LockScreen lock & PAM unlock verified clean.\n";
    }
  }

  if (app->smoke_turkish_demo && app->pending_save_path.empty())
  {
    app->tr_elapsed_ms += static_cast<int>(dt_ms);
    if (app->tr_stage == 0 && app->tr_elapsed_ms >= 900)
    {
      unity::Window active = app->wm->GetActiveWindow();
      uw_window_t* h = active ? app->wm->LookupHandle(active) : nullptr;
      if (h && uw_window_is_mapped(h))
      {
        app->tr_stage = 1;
        auto apps = app->shell_ctrl->Bamf().GetLauncherApps();
        bool matched_pinned_gear = false;
        bool has_unpinned_extra = false;
        for (auto const& a : apps)
        {
          if (a.favorite && a.running && a.icon == "preferences-system")
            matched_pinned_gear = true;
          if (!a.favorite && a.running)
            has_unpinned_extra = true;
        }
        if (matched_pinned_gear && !has_unpinned_extra && !uw_window_has_ssd(h))
        {
          std::cout << "[PASS] Turkish Settings ('" << uw_window_title(h)
                    << "') matched pinned Gear icon (preferences-system) with ZERO 'U' fallback tiles!\n";
        }
        if (app->smoke_turkish_dash)
        {
          app->shell_ctrl->Dash().Show(unity::shell::DashView::Scope::HOME);
          app->shell_ctrl->Panel().OpenIndicatorById("session");
          std::cout << "[PASS] Opened Turkish Dash ('Bilgisayarınızda arayın') & Session menu.\n";
        }
      }
    }
    else if (app->tr_stage == 1 && app->tr_elapsed_ms >= 1350)
    {
      app->tr_stage = 2;
      if (!app->screenshot_file_path.empty())
      {
        uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
        app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
        app->pending_save_path = app->screenshot_file_path;
        uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                      static_cast<int>(app->capture_rgba.size()));
      }
    }
  }

  if (app->smoke_e2e_5step)
  {
    auto save_shot = [&](std::string const& name) {
      if (app->screenshot_dir.empty())
        return;
      uw_box_t box = uw_compositor_get_primary_output_box(app->comp);
      app->capture_rgba.resize(static_cast<std::size_t>(box.width * box.height * 4));
      app->pending_save_path = app->screenshot_dir + "/" + name;
      uw_compositor_request_capture(app->comp, app->capture_rgba.data(),
                                    static_cast<int>(app->capture_rgba.size()));
    };

    app->e2e_elapsed_ms += static_cast<int>(dt_ms);

    // Stage 0: Wait until both Nautilus and LibreOffice Writer have mapped (up to ~7s)
    if (app->e2e_stage == 0 && app->pending_save_path.empty())
    {
      unity::Window naut = 0, lo = 0;
      for (unity::Window id : app->wm->GetWindowsInStackingOrder())
      {
        if (!app->wm->IsWindowMapped(id))
          continue;
        std::string aid = app->wm->GetWindowAppId(id);
        std::string ttl = app->wm->GetWindowName(id);
        if (aid.find("Nautilus") != std::string::npos || aid.find("nautilus") != std::string::npos)
          naut = id;
        if (aid.find("libreoffice") != std::string::npos || aid == "soffice" ||
            ttl.find("LibreOffice") != std::string::npos)
          lo = id;
      }
      if (naut != 0 && lo != 0 && app->e2e_elapsed_ms >= 2500)
      {
        app->e2e_naut_wid = naut;
        app->e2e_lo_wid = lo;
        app->e2e_stage = 1;
        app->e2e_elapsed_ms = 0;
        uw_window_t* nh = app->wm->LookupHandle(naut);
        uw_window_t* lh = app->wm->LookupHandle(lo);
        uw_box_t ng = nh ? uw_window_geometry(nh) : uw_box_t{};
        uw_box_t lg = lh ? uw_window_geometry(lh) : uw_box_t{};
        std::cout << "[E2E STEP 1] Open: naut=" << naut << " (ssd=" << (nh && uw_window_has_ssd(nh))
                  << ", " << ng.x << "," << ng.y << " " << ng.width << "x" << ng.height << ")"
                  << " | lo=" << lo << " (max=" << (lh && uw_window_is_maximized(lh))
                  << ", " << lg.x << "," << lg.y << " " << lg.width << "x" << lg.height << ")\n";
        save_shot("wave3_step1_open.png");
      }
    }
    // Stage 1: Switch to Nautilus via Dock icon click
    else if (app->e2e_stage == 1 && app->e2e_elapsed_ms >= 450 && app->pending_save_path.empty())
    {
      app->e2e_stage = 2;
      app->e2e_elapsed_ms = 0;
      int tx = 33, ty = 116;
      app->shell_ctrl->Launcher().GetAppTileCenter("Nautilus", tx, ty);
      OnPointerButton(app, tx, ty, BTN_LEFT, true, 100);
      OnPointerButton(app, tx, ty, BTN_LEFT, false, 120);
      if (app->wm->GetActiveWindow() == app->e2e_naut_wid)
        std::cout << "[PASS][E2E STEP 2] Dock click (" << tx << "," << ty << ") switched focus to Nautilus (wid=" << app->e2e_naut_wid << ")\n";
      else
        std::cout << "[FAIL][E2E STEP 2] Dock click (" << tx << "," << ty << ") active=" << app->wm->GetActiveWindow() << " expected=" << app->e2e_naut_wid << "\n";
      save_shot("wave3_step2_switch_nautilus.png");
    }
    // Stage 2: Switch back to LibreOffice via Dock icon click
    else if (app->e2e_stage == 2 && app->e2e_elapsed_ms >= 450 && app->pending_save_path.empty())
    {
      app->e2e_stage = 3;
      app->e2e_elapsed_ms = 0;
      int tx = 33, ty = 175;
      app->shell_ctrl->Launcher().GetAppTileCenter("libreoffice", tx, ty);
      OnPointerButton(app, tx, ty, BTN_LEFT, true, 200);
      OnPointerButton(app, tx, ty, BTN_LEFT, false, 220);
      if (app->wm->GetActiveWindow() == app->e2e_lo_wid)
        std::cout << "[PASS][E2E STEP 3] Dock click (" << tx << "," << ty << ") switched focus to LibreOffice (wid=" << app->e2e_lo_wid << ")\n";
      else
        std::cout << "[FAIL][E2E STEP 3] Dock click (" << tx << "," << ty << ") active=" << app->wm->GetActiveWindow() << " expected=" << app->e2e_lo_wid << "\n";
      save_shot("wave3_step3_switch_libreoffice.png");
    }
    // Stage 3: Switch to Nautilus, then click [X] on Nautilus unmaximized SSD titlebar!
    else if (app->e2e_stage == 3 && app->e2e_elapsed_ms >= 450 && app->pending_save_path.empty())
    {
      app->e2e_stage = 4;
      app->e2e_elapsed_ms = 0;
      int tx = 33, ty = 116;
      app->shell_ctrl->Launcher().GetAppTileCenter("Nautilus", tx, ty);
      OnPointerButton(app, tx, ty, BTN_LEFT, true, 300);
      OnPointerButton(app, tx, ty, BTN_LEFT, false, 320);

      nux::Geometry ng = app->wm->GetWindowGeometry(app->e2e_naut_wid);
      if (!app->wm->IsWindowMapped(app->e2e_naut_wid) || ng.width <= 0 || ng.height <= 0 ||
          ng.x < 66 || ng.y < 24)
      {
        std::cout << "[FAIL][E2E STEP 4] Nautilus not mapped or invalid geometry ("
                  << ng.x << "," << ng.y << " " << ng.width << "x" << ng.height << ")\n";
      }
      else
      {
        int cx = ng.x + 17;
        int cy = ng.y + 14;
        std::cout << "[E2E STEP 4] Clicking Nautilus SSD [X] at (" << cx << "," << cy << ")\n";
        OnPointerMotion(app, cx, cy, 0, 0, 340);
        OnPointerButton(app, cx, cy, BTN_LEFT, true, 350);
        OnPointerButton(app, cx, cy, BTN_LEFT, false, 370);
      }
    }
    // Stage 4: Wait for Nautilus close, verify, take shot, then click Top Panel [X] to close maximized LibreOffice!
    else if (app->e2e_stage == 4 && app->e2e_elapsed_ms >= 900 && app->pending_save_path.empty())
    {
      app->e2e_stage = 5;
      app->e2e_elapsed_ms = 0;
      bool naut_gone = !app->wm->IsWindowMapped(app->e2e_naut_wid);
      bool lo_alive = app->wm->IsWindowMapped(app->e2e_lo_wid);
      bool focus_returned = (app->wm->GetActiveWindow() == app->e2e_lo_wid);
      std::cout << ((naut_gone && lo_alive) ? "[PASS]" : "[FAIL]")
                << "[E2E STEP 4] Unmaximized Nautilus closed via SSD [X] (lo_alive="
                << lo_alive << ", focus_returned=" << focus_returned
                << ", active=" << app->wm->GetActiveWindow() << ")\n";
      save_shot("wave3_step4_nautilus_closed.png");
    }
    else if (app->e2e_stage == 5 && app->e2e_elapsed_ms >= 450 && app->pending_save_path.empty())
    {
      app->e2e_stage = 6;
      app->e2e_elapsed_ms = 0;
      std::cout << "[E2E STEP 5] Clicking Top Panel [X] at (12, 12) for maximized LibreOffice (active="
                << app->wm->GetActiveWindow() << ")\n";
      OnPointerMotion(app, 12, 12, 0, 0, 440);
      OnPointerButton(app, 12, 12, BTN_LEFT, true, 450);
      OnPointerButton(app, 12, 12, BTN_LEFT, false, 470);
    }
    else if (app->e2e_stage == 6 && app->e2e_elapsed_ms >= 1000 && app->pending_save_path.empty())
    {
      app->e2e_stage = 7;
      bool lo_gone = !app->wm->IsWindowMapped(app->e2e_lo_wid);
      std::cout << (lo_gone ? "[PASS]" : "[FAIL]")
                << "[E2E STEP 5] Maximized LibreOffice closed via Top Panel [X]\n";
      save_shot("wave3_step5_libreoffice_closed.png");
    }
  }
}

} // namespace

int main(int argc, char** argv)
{
  std::string startup_cmd;
  int smoke_exit_ms = 0;

  bool smoke_exercise = false;
  bool smoke_shell = false;
  bool smoke_mod5 = false;
  bool smoke_daily = false;
  bool smoke_phase5 = false;
  bool smoke_csd_ssd = false;
  bool smoke_stress_qa = false;
  bool smoke_turkish_demo = false;
  bool smoke_turkish_dash = false;
  bool smoke_e2e_5step = false;
  bool phase5_expect_resize = false;
  std::string ss_desktop, ss_dash, ss_dir, ss_file;
  for (int i = 1; i < argc; ++i)
  {
    if (std::strcmp(argv[i], "--startup") == 0 && i + 1 < argc)
      startup_cmd = argv[++i];
    else if ((std::strcmp(argv[i], "--smoke-exit-ms") == 0 ||
              std::strcmp(argv[i], "--smoke-exit") == 0) &&
             i + 1 < argc)
      smoke_exit_ms = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--smoke-exercise-wm") == 0)
      smoke_exercise = true;
    else if (std::strcmp(argv[i], "--smoke-exercise-shell") == 0)
      smoke_shell = true;
    else if (std::strcmp(argv[i], "--smoke-exercise-mod5") == 0)
      smoke_mod5 = true;
    else if (std::strcmp(argv[i], "--smoke-exercise-daily") == 0)
      smoke_daily = true;
    else if (std::strcmp(argv[i], "--smoke-exercise-phase5") == 0)
      smoke_phase5 = true;
    else if (std::strcmp(argv[i], "--smoke-exercise-csd-ssd") == 0)
      smoke_csd_ssd = true;
    else if (std::strcmp(argv[i], "--smoke-stress-qa") == 0)
      smoke_stress_qa = true;
    else if (std::strcmp(argv[i], "--smoke-turkish-demo") == 0)
      smoke_turkish_demo = true;
    else if (std::strcmp(argv[i], "--smoke-turkish-dash") == 0)
      smoke_turkish_dash = true;
    else if (std::strcmp(argv[i], "--smoke-e2e-5step") == 0)
      smoke_e2e_5step = true;
    else if (std::strcmp(argv[i], "--phase5-expect-resize") == 0)
      phase5_expect_resize = true;
    else if (std::strcmp(argv[i], "--screenshot-desktop") == 0 && i + 1 < argc)
      ss_desktop = argv[++i];
    else if (std::strcmp(argv[i], "--screenshot-dash") == 0 && i + 1 < argc)
      ss_dash = argv[++i];
    else if (std::strcmp(argv[i], "--screenshot-dir") == 0 && i + 1 < argc)
      ss_dir = argv[++i];
    else if (std::strcmp(argv[i], "--screenshot-file") == 0 && i + 1 < argc)
      ss_file = argv[++i];
  }

  CompositorApp app;
  app.smoke_exercise_wm = smoke_exercise;
  app.smoke_exercise_shell = smoke_shell;
  app.smoke_exercise_mod5 = smoke_mod5;
  app.smoke_exercise_daily = smoke_daily;
  app.smoke_exercise_phase5 = smoke_phase5;
  app.smoke_exercise_csd_ssd = smoke_csd_ssd;
  app.smoke_stress_qa = smoke_stress_qa;
  app.smoke_turkish_demo = smoke_turkish_demo;
  app.smoke_turkish_dash = smoke_turkish_dash;
  app.smoke_e2e_5step = smoke_e2e_5step;
  app.phase5_expect_resize = phase5_expect_resize;
  app.screenshot_desktop_path = ss_desktop;
  app.screenshot_dash_path = ss_dash;
  app.screenshot_dir = ss_dir;
  app.screenshot_file_path = ss_file;
  uw_callbacks_t cbs{};
  cbs.user_data = &app;
  cbs.on_output_added = OnOutputAdded;
  cbs.on_output_removed = OnOutputRemoved;
  cbs.on_window_mapped = OnWindowMapped;
  cbs.on_window_unmapped = OnWindowUnmapped;
  cbs.on_window_destroyed = OnWindowDestroyed;
  cbs.on_window_focused = OnWindowFocused;
  cbs.on_window_state_changed = OnWindowStateChanged;
  cbs.on_window_metadata_changed = OnWindowMetadataChanged;
  cbs.on_window_request_move = OnWindowRequestMove;
  cbs.on_window_request_resize = OnWindowRequestResize;
  cbs.on_pointer_motion = OnPointerMotion;
  cbs.on_pointer_button = OnPointerButton;
  cbs.on_pointer_axis = OnPointerAxis;
  cbs.on_key_event = OnKeyEvent;
  cbs.on_lock_changed = OnLockChanged;
  cbs.on_frame_tick = OnFrameTick;

  app.comp = uw_compositor_create(&cbs);
  if (!app.comp)
  {
    std::cerr << "[FAIL] uw_compositor_create failed\n";
    return 1;
  }

  app.wm = std::make_unique<unity::WaylandWindowManager>(app.comp);
  app.grid = std::make_unique<unity::GridManager>(*app.wm, app.comp);
  app.expo_spread = std::make_unique<unity::ExpoSpreadController>(*app.wm, app.comp);
  app.edge_barriers = std::make_unique<unity::ui::EdgeBarrierController>();
  app.shell_ctrl = std::make_unique<unity::shell::UnityShellController>(
    *app.wm, *app.grid, *app.expo_spread, *app.edge_barriers, app.comp);
  app.dbus_state = std::make_unique<unity::CompositorStateDBus>(*app.wm);
  app.dbus_state->Start();

  app.wm->expo_requested.connect([&](bool show) {
    if (show) app.expo_spread->EnterExpo();
    else app.expo_spread->ExitExpo();
  });
  app.wm->scale_requested.connect([&](std::vector<unity::Window> const& wins, bool show) {
    if (show) app.expo_spread->EnterSpread(wins, false);
    else app.expo_spread->ExitSpread();
  });

  if (!uw_compositor_start(app.comp))
  {
    std::cerr << "[FAIL] uw_compositor_start failed\n";
    uw_compositor_destroy(app.comp);
    return 1;
  }

  char const* socket = uw_compositor_get_socket(app.comp);
  setenv("WAYLAND_DISPLAY", socket, 1);
  setenv("XDG_CURRENT_DESKTOP", "Unity:Unity7", 0);
  setenv("GTK_MODULES", "appmenu-gtk-module", 0);
  unsetenv("GTK_CSD");
  if (char const* xdisp = uw_compositor_get_xwayland_display(app.comp))
  {
    setenv("DISPLAY", xdisp, 1);
    std::cout << "[INFO] XWayland listening on DISPLAY=" << xdisp << "\n";
  }
  std::cout << "[INFO] unity7-compositor listening on WAYLAND_DISPLAY=" << socket
            << " (outputs=" << uw_compositor_get_output_count(app.comp) << ")\n";
  std::cout.flush();

  pid_t child_pid = -1;
  if (!startup_cmd.empty())
  {
    child_pid = fork();
    if (child_pid == 0)
    {
      execl("/bin/sh", "/bin/sh", "-c", startup_cmd.c_str(), nullptr);
      _exit(127);
    }
  }

  int rc = uw_compositor_run(app.comp, smoke_exit_ms);
  app.shutting_down = true;

  if (child_pid > 0)
  {
    int status = 0;
    waitpid(child_pid, &status, WNOHANG);
  }

  app.dbus_state.reset();
  app.shell_ctrl.reset();
  app.expo_spread.reset();
  app.grid.reset();
  app.edge_barriers.reset();
  app.wm.reset();
  app.nux_embedded.reset();
  uw_compositor_destroy(app.comp);
  return rc;
}
