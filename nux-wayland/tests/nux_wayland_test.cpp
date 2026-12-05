#include "nux/Animation.h"
#include "nux/Color.h"
#include "nux/EasingCurve.h"
#include "nux/Events.h"
#include "nux/GLFramebufferObject.h"
#include "nux/GraphicsDisplayWayland.h"
#include "nux/GraphicsEngine.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace
{

// Exact 12 Chameleon colors from unity-shared/BGHash.cpp
constexpr std::uint32_t kChameleonPalette[] = {
  0x540e44, 0x6e0b2a, 0x841617, 0x84371b,
  0x864d20, 0x857f31, 0x1d6331, 0x11582e,
  0x0e5955, 0x192b59, 0x1b134c, 0x2c0d46,
};

// Exact Unity 7.4.5 metrics (in 1x scale px)
constexpr int kPanelHeight = 24;          // PanelStyle.cpp: BASE_PANEL_HEIGHT = 24
constexpr int kLauncherIconSize = 48;     // Launcher.cpp: DEFAULT_ICON_SIZE = 48
constexpr int kLauncherTileSize = 54;     // LauncherOptions.cpp: tile_size = 54
constexpr int kLauncherPadding = 6;       // Launcher.cpp: ICON_PADDING = 6
constexpr int kLauncherWidth = kLauncherTileSize + kLauncherPadding * 2; // 66
constexpr int kLauncherIconGap = 5;       // Launcher.cpp: SPACE_BETWEEN_ICONS = 5
constexpr float kLauncherOpacity = 0.6667f; // unityshell.xml.in

} // namespace

int main(int argc, char** argv)
{
  int smoke_frames = 0;
  for (int i = 1; i < argc; ++i)
  {
    if (std::strcmp(argv[i], "--smoke-frames") == 0 && i + 1 < argc)
      smoke_frames = std::atoi(argv[++i]);
  }

  nux::GraphicsDisplayWayland display;
  std::string err;
  if (!display.CreateWaylandWindow("Unity 7.4.5 — nux-wayland Test", 960, 600, &err))
  {
    std::cerr << "[FAIL] CreateWaylandWindow: " << err << "\n";
    return 1;
  }

  std::cout << "[INFO] EGL Vendor  : " << display.GetEGLVendor() << "\n";
  std::cout << "[INFO] GL Vendor   : " << display.GetGLVendor() << "\n";
  std::cout << "[INFO] GL Renderer : " << display.GetGLRenderer() << "\n";
  std::cout << "[INFO] GL Version  : " << display.GetGLVersion() << "\n";
  std::cout << "[INFO] Shaders OK  : " << (display.GetGraphicsEngine().ShadersReady() ? "yes" : "no") << "\n";

  // Verify offscreen GLFramebufferObject works under GLES2 on Wayland
  nux::GLFramebufferObject fbo;
  if (!fbo.Create(128, 128) || !fbo.IsValid())
  {
    std::cerr << "[FAIL] GLFramebufferObject creation/validation failed\n";
    return 1;
  }
  fbo.Bind();
  display.GetGraphicsEngine().BeginFrame(nux::Color(0.87f, 0.28f, 0.08f, 1.0f)); // Ubuntu orange badge
  display.GetGraphicsEngine().Paint2DQuadColor(nux::Geometry(16, 16, 96, 96), nux::Color(1.0f, 1.0f, 1.0f, 0.25f));
  display.GetGraphicsEngine().EndFrame();
  fbo.Unbind();
  std::cout << "[PASS] GLFramebufferObject (128x128 GLES2 FBO) validated.\n";

  // State for interactive/smoke animation test
  nux::Color bg_color = unity::colors::Aubergine;
  std::size_t palette_idx = 0;
  nux::animation::AnimateValue<nux::Color> bg_anim(500); // BGHash TRANSITION_DURATION = 500ms
  bg_anim.SetEasingCurve(nux::animation::EasingCurve(nux::animation::EasingCurve::Type::InOutQuad));
  bg_anim.updated.connect([&](nux::Color const& c) {
    bg_color = c;
    display.RequestRedraw();
  });

  // Start initial transition right away so smoke test observes live animation progress
  bg_anim.SetStartValue(unity::colors::Aubergine)
         .SetFinishValue(nux::Color(kChameleonPalette[0], 1.0f))
         .Start();

  bool launcher_hidden = false;
  float launcher_offset = 0.0f;
  nux::animation::AnimateValue<float> launcher_anim(125); // ANIM_DURATION_SHORT = 125ms
  launcher_anim.SetEasingCurve(nux::animation::EasingCurve(nux::animation::EasingCurve::Type::OutQuad));
  launcher_anim.updated.connect([&](float const& v) {
    launcher_offset = v;
    display.RequestRedraw();
  });

  int pointer_x = 480;
  int pointer_y = 300;
  int key_events = 0;
  int pointer_events = 0;

  display.SetEventCallback([&](nux::Event const& evt) {
    switch (evt.type)
    {
      case nux::NUX_MOUSE_MOVE:
        pointer_x = evt.x;
        pointer_y = evt.y;
        ++pointer_events;
        break;
      case nux::NUX_MOUSE_PRESSED:
        ++pointer_events;
        // Clicking Dash BFB tile cycles Chameleon background color
        if (evt.x < kLauncherWidth && evt.y >= kPanelHeight && evt.y < kPanelHeight + kLauncherTileSize + 8)
        {
          palette_idx = (palette_idx + 1) % (sizeof(kChameleonPalette) / sizeof(kChameleonPalette[0]));
          bg_anim.Stop();
          bg_anim.SetStartValue(bg_color)
                 .SetFinishValue(nux::Color(kChameleonPalette[palette_idx], 1.0f))
                 .Start();
        }
        break;
      case nux::NUX_KEYDOWN:
        ++key_events;
        if (evt.keysym == XKB_KEY_Escape || evt.keysym == XKB_KEY_q || evt.keysym == XKB_KEY_Q)
        {
          display.Stop();
        }
        else if (evt.keysym == XKB_KEY_space)
        {
          palette_idx = (palette_idx + 1) % (sizeof(kChameleonPalette) / sizeof(kChameleonPalette[0]));
          bg_anim.Stop();
          bg_anim.SetStartValue(bg_color)
                 .SetFinishValue(nux::Color(kChameleonPalette[palette_idx], 1.0f))
                 .Start();
        }
        else if (evt.keysym == XKB_KEY_h || evt.keysym == XKB_KEY_H)
        {
          launcher_hidden = !launcher_hidden;
          launcher_anim.Stop();
          launcher_anim.SetStartValue(launcher_offset)
                       .SetFinishValue(launcher_hidden ? static_cast<float>(-kLauncherWidth) : 0.0f)
                       .Start();
        }
        break;
      default:
        break;
    }
  });

  display.SetRenderCallback([&](nux::GraphicsEngine& gfx) {
    nux::Size sz = display.GetSize();
    gfx.BeginFrame(bg_color);

    // 1. Unity Launcher (left edge, under top panel)
    int lx = static_cast<int>(launcher_offset);
    gfx.PushClippingRectangle(nux::Geometry(0, kPanelHeight, sz.width, sz.height - kPanelHeight));
    gfx.Paint2DQuadColor(
      nux::Geometry(lx, kPanelHeight, kLauncherWidth, sz.height - kPanelHeight),
      nux::Color(0.08f, 0.05f, 0.08f, kLauncherOpacity));
    // 1px right border (Launcher.cpp SIDE_LINE_WIDTH = 1_em)
    gfx.Paint2DQuadColor(
      nux::Geometry(lx + kLauncherWidth - 1, kPanelHeight, 1, sz.height - kPanelHeight),
      nux::Color(1.0f, 1.0f, 1.0f, 0.12f));

    // Launcher icon tiles (48x48 icons inside 54x54 tiles, 5px spacing)
    nux::Color const icon_colors[] = {
      nux::Color(0xDD4814u, 0.95f), // BFB Ubuntu Orange
      nux::Color(0xE95420u, 0.90f), // Files
      nux::Color(0x3B82F6u, 0.90f), // Browser
      nux::Color(0x2C001Eu, 0.90f), // Terminal
      nux::Color(0x10B981u, 0.90f), // Software
    };
    int tile_y = kPanelHeight + kLauncherPadding;
    for (int i = 0; i < 5; ++i)
    {
      // Tile background
      gfx.Paint2DQuadColor(
        nux::Geometry(lx + kLauncherPadding, tile_y, kLauncherTileSize, kLauncherTileSize),
        nux::Color(1.0f, 1.0f, 1.0f, i == 0 ? 0.20f : 0.08f));
      // 48x48 icon quad
      int icon_off = (kLauncherTileSize - kLauncherIconSize) / 2;
      gfx.Paint2DQuadColor(
        nux::Geometry(lx + kLauncherPadding + icon_off, tile_y + icon_off,
                      kLauncherIconSize, kLauncherIconSize),
        icon_colors[i]);
      tile_y += kLauncherTileSize + kLauncherIconGap;
    }

    // FBO texture test quad at bottom of launcher (Expo tile preview)
    gfx.Paint2DQuadTexture(
      nux::Geometry(lx + kLauncherPadding + 3, sz.height - kLauncherTileSize - 8,
                    kLauncherIconSize, kLauncherIconSize),
      fbo.GetTextureId(), 0.95f);
    gfx.PopClippingRectangle();

    // 2. Unity Top Panel (24px height, PanelStyle.cpp BASE_PANEL_HEIGHT = 24)
    gfx.Paint2DQuadColor(nux::Geometry(0, 0, sz.width, kPanelHeight),
                         nux::Color(0.16f, 0.16f, 0.16f, 1.0f));
    // Subtle 1px panel shadow line
    gfx.Paint2DQuadColor(nux::Geometry(0, kPanelHeight, sz.width, 1),
                         nux::Color(0.0f, 0.0f, 0.0f, 0.35f));

    // 3. Pointer tracking cursor marker
    gfx.Paint2DQuadColor(nux::Geometry(pointer_x - 6, pointer_y - 6, 12, 12),
                         nux::Color(1.0f, 1.0f, 1.0f, 0.75f));

    gfx.EndFrame();
  });

  int rendered = display.RunMainLoop(smoke_frames);
  if (rendered < 0)
  {
    std::cerr << "[FAIL] RunMainLoop returned error\n";
    return 1;
  }

  std::cout << "[PASS] Rendered frames: " << rendered
            << " | pointer_events=" << pointer_events
            << " | key_events=" << key_events
            << " | anim_pos_ms=" << bg_anim.CurrentTimePosition() << "\n";
  return 0;
}
