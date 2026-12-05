#pragma once

#include <cairo/cairo.h>
#include <pango/pangocairo.h>
#include <string>

#include "nux/Color.h"
#include "nux/Geometry.h"
#include "unity/wlr_bridge.h"

namespace unity
{
namespace shell
{

class CairoSurfaceBuffer
{
public:
  CairoSurfaceBuffer(uw_compositor_t* comp, uw_layer_id_t layer);
  ~CairoSurfaceBuffer();

  CairoSurfaceBuffer(CairoSurfaceBuffer const&) = delete;
  CairoSurfaceBuffer& operator=(CairoSurfaceBuffer const&) = delete;

  cairo_t* BeginDraw(int width, int height);
  void EndDrawAndUpload(int x, int y, float opacity = 1.0f);

  void SetPosition(int x, int y);
  void SetOpacity(float opacity);
  void SetEnabled(bool enabled);
  void RaiseToTop();

  int Width() const { return width_; }
  int Height() const { return height_; }
  cairo_surface_t* Surface() const { return surface_; }

private:
  uw_compositor_t* comp_ = nullptr;
  uw_layer_id_t layer_;
  uw_scene_buffer_t* scene_buf_ = nullptr;
  cairo_surface_t* surface_ = nullptr;
  cairo_t* cr_ = nullptr;
  int width_ = 0;
  int height_ = 0;
};

namespace draw
{

void SetColor(cairo_t* cr, nux::Color const& c);
void RoundedRect(cairo_t* cr, double x, double y, double w, double h, double radius);
void DrawText(cairo_t* cr,
              std::string const& text,
              int x, int y, int max_w, int max_h,
              std::string const& font_desc,
              nux::Color const& color,
              PangoAlignment align = PANGO_ALIGN_LEFT,
              bool ellipsize = true);

// Resolves an asset path in bundled Unity 7.4.5 assets directory
std::string ResolveAssetPath(std::string const& filename);

// Draws a bundled Unity SVG/PNG asset scaled to (width x height)
void DrawAssetImage(cairo_t* cr,
                    std::string const& filename,
                    int x, int y, int width, int height,
                    float alpha = 1.0f);

void DrawTiledAssetHorizontal(cairo_t* cr,
                              std::string const& filename,
                              int x, int y, int total_w, int h,
                              float alpha = 1.0f);

void DrawTiledAssetVertical(cairo_t* cr,
                            std::string const& filename,
                            int x, int y, int w, int total_h,
                            float alpha = 1.0f);

// Applies separable box/Gaussian blur matching BackgroundEffectHelper (BLUR_RADIUS=3, sigma=5.0f)
void ApplyFastBlurARGB32(cairo_surface_t* surface, int radius);

// Loads an icon from bundled assets or system icon themes (or renders a clean Unity fallback tile)
void DrawThemedIcon(cairo_t* cr,
                    std::string const& icon_name,
                    int x, int y, int size,
                    nux::Color const& fallback_bg);

// Loads a GTK/Adwaita symbolic icon and recolors RGB to pure tint color (e.g. white for Ambiance top bar)
void DrawSymbolicIcon(cairo_t* cr,
                      std::string const& icon_name,
                      int x, int y, int size,
                      nux::Color const& tint);

// Draws the canonical Ubuntu Aubergine -> Warm Orange radial desktop backdrop cropped at (origin_x, origin_y)
void DrawWallpaperGradient(cairo_t* cr,
                           int screen_w, int screen_h,
                           int origin_x, int origin_y,
                           nux::Color const& bghash_color);

// Renders frosted blurred-wallpaper glass + Unity 7.4.5 Dash/HUD border tiles
void DrawDashHudGlassChrome(cairo_t* cr,
                            cairo_surface_t* self_surf,
                            int w, int h,
                            int screen_w, int screen_h,
                            int origin_x, int origin_y,
                            nux::Color const& bghash_color,
                            int blur_radius);

} // namespace draw

} // namespace shell
} // namespace unity
