#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct uw_compositor uw_compositor_t;
typedef struct uw_window uw_window_t;
typedef struct uw_output uw_output_t;
typedef struct uw_scene_rect uw_scene_rect_t;
typedef struct uw_scene_buffer uw_scene_buffer_t;

typedef struct uw_box {
  int32_t x;
  int32_t y;
  int32_t width;
  int32_t height;
} uw_box_t;

typedef enum uw_layer_id {
  UW_LAYER_BACKGROUND = 0,
  UW_LAYER_NORMAL_WINDOWS = 1,
  UW_LAYER_FULLSCREEN = 2,
  UW_LAYER_UNITY_SHELL = 3,
  UW_LAYER_EXPO_SPREAD = 4,
  UW_LAYER_LOCKSCREEN = 5,
} uw_layer_id_t;

typedef enum uw_edge_mask {
  UW_EDGE_NONE   = 0,
  UW_EDGE_TOP    = 1 << 0,
  UW_EDGE_BOTTOM = 1 << 1,
  UW_EDGE_LEFT   = 1 << 2,
  UW_EDGE_RIGHT  = 1 << 3,
} uw_edge_mask_t;

typedef enum uw_mod_mask {
  UW_MOD_SHIFT = 1u << 0,
  UW_MOD_CAPS  = 1u << 1,
  UW_MOD_CTRL  = 1u << 2,
  UW_MOD_ALT   = 1u << 3,
  UW_MOD_LOGO  = 1u << 6,
} uw_mod_mask_t;

typedef struct uw_callbacks {
  void* user_data;

  void (*on_output_added)(void* user_data, uw_output_t* output, uw_box_t area);
  void (*on_output_removed)(void* user_data, uw_output_t* output);

  void (*on_window_mapped)(void* user_data, uw_window_t* win);
  void (*on_window_unmapped)(void* user_data, uw_window_t* win);
  void (*on_window_destroyed)(void* user_data, uw_window_t* win);
  void (*on_window_focused)(void* user_data, uw_window_t* win);
  void (*on_window_state_changed)(void* user_data, uw_window_t* win);
  void (*on_window_metadata_changed)(void* user_data, uw_window_t* win);
  void (*on_window_request_move)(void* user_data, uw_window_t* win);
  void (*on_window_request_resize)(void* user_data, uw_window_t* win, uint32_t edges);

  void (*on_pointer_motion)(void* user_data, double lx, double ly, double dx, double dy, uint32_t time_ms);
  // Returns true if compositor shell consumed the button event.
  bool (*on_pointer_button)(void* user_data, double lx, double ly, uint32_t button, bool pressed, uint32_t time_ms);
  // Returns true if compositor shell consumed the pointer axis (scroll) event.
  bool (*on_pointer_axis)(void* user_data, double lx, double ly, uint32_t orientation, double delta, int32_t delta_discrete, uint32_t time_ms);
  // Returns true if compositor consumed the key event (shortcut/overlay/locked).
  bool (*on_key_event)(void* user_data, uint32_t xkb_keysym, uint32_t modifiers, bool pressed, uint32_t time_ms);
  void (*on_lock_changed)(void* user_data, bool locked);
  void (*on_frame_tick)(void* user_data, uint32_t dt_ms);
} uw_callbacks_t;

uw_compositor_t* uw_compositor_create(uw_callbacks_t const* cbs);
bool uw_compositor_start(uw_compositor_t* comp);
int uw_compositor_run(uw_compositor_t* comp, int smoke_exit_ms);
void uw_compositor_stop(uw_compositor_t* comp);
void uw_compositor_destroy(uw_compositor_t* comp);

char const* uw_compositor_get_socket(uw_compositor_t* comp);
char const* uw_compositor_get_xwayland_display(uw_compositor_t* comp);
int uw_compositor_get_output_count(uw_compositor_t* comp);
uw_box_t uw_compositor_get_primary_output_box(uw_compositor_t* comp);
bool uw_compositor_is_locked(uw_compositor_t* comp);
uint32_t uw_compositor_get_keyboard_modifiers(uw_compositor_t* comp);
uw_window_t* uw_compositor_window_at(uw_compositor_t* comp, double lx, double ly);
void uw_compositor_get_egl_handles(uw_compositor_t* comp, void** egl_display, void** egl_context);

// Window inspection & manipulation
uint64_t uw_window_id(uw_window_t* win);
int32_t uw_window_pid(uw_window_t* win);
char const* uw_window_title(uw_window_t* win);
char const* uw_window_app_id(uw_window_t* win);
uw_box_t uw_window_geometry(uw_window_t* win);

void uw_window_set_geometry(uw_window_t* win, uw_box_t box);
void uw_window_activate(uw_window_t* win, bool focus_keyboard);
void uw_window_raise(uw_window_t* win);
void uw_window_lower(uw_window_t* win);
void uw_window_set_maximized(uw_window_t* win, bool maximized);
void uw_window_set_minimized(uw_window_t* win, bool minimized);
void uw_window_set_fullscreen(uw_window_t* win, bool fullscreen);
void uw_window_set_tiled(uw_window_t* win, uint32_t edges);
void uw_window_close(uw_window_t* win);

bool uw_window_is_maximized(uw_window_t* win);
bool uw_window_is_minimized(uw_window_t* win);
bool uw_window_is_fullscreen(uw_window_t* win);
bool uw_window_is_mapped(uw_window_t* win);
bool uw_window_is_active(uw_window_t* win);
bool uw_window_has_ssd(uw_window_t* win);
bool uw_window_is_xwayland(uw_window_t* win);
void uw_window_get_ssd_extents(uw_window_t* win, int32_t* titlebar_h, int32_t* border_px);
void uw_window_set_titlebar_pixels(uw_window_t* win, int32_t x, int32_t y,
                                   int32_t w, int32_t h, int32_t stride,
                                   void const* argb32_pixels);
void uw_window_set_border_color(uw_window_t* win, float r, float g, float b, float a);
void uw_window_move(uw_window_t* win, int32_t x, int32_t y);

void uw_window_set_visible(uw_window_t* win, bool visible);
void uw_window_set_scene_position(uw_window_t* win, int32_t x, int32_t y);
void uw_window_set_scene_scale_box(uw_window_t* win, int32_t x, int32_t y, int32_t dst_w, int32_t dst_h);
void uw_window_restore_scene_box(uw_window_t* win);

void uw_window_set_workspace(uw_window_t* win, int workspace_x, int workspace_y);
void uw_window_get_workspace(uw_window_t* win, int* workspace_x, int* workspace_y);

// Scene-graph overlay rectangle primitives (premultiplied RGBA)
uw_scene_rect_t* uw_scene_rect_new(uw_compositor_t* comp, uw_layer_id_t layer,
                                   int32_t x, int32_t y, int32_t w, int32_t h,
                                   float r, float g, float b, float a);
void uw_scene_rect_update(uw_scene_rect_t* rect, int32_t x, int32_t y,
                          int32_t w, int32_t h, float r, float g, float b, float a);
void uw_scene_rect_set_enabled(uw_scene_rect_t* rect, bool enabled);
void uw_scene_rect_free(uw_scene_rect_t* rect);

// Scene-graph pixel buffer primitives (Cairo CAIRO_FORMAT_ARGB32 / DRM_FORMAT_ARGB8888)
uw_scene_buffer_t* uw_scene_buffer_new(uw_compositor_t* comp, uw_layer_id_t layer);
void uw_scene_buffer_set_pixels(uw_scene_buffer_t* buf, int32_t x, int32_t y,
                                int32_t w, int32_t h, int32_t stride,
                                void const* argb32_pixels);
void uw_scene_buffer_set_position(uw_scene_buffer_t* buf, int32_t x, int32_t y);
void uw_scene_buffer_set_opacity(uw_scene_buffer_t* buf, float opacity);
void uw_scene_buffer_set_enabled(uw_scene_buffer_t* buf, bool enabled);
void uw_scene_buffer_raise_to_top(uw_scene_buffer_t* buf);
void uw_scene_buffer_free(uw_scene_buffer_t* buf);

void uw_compositor_set_internal_locked(uw_compositor_t* comp, bool locked);
void uw_clear_keyboard_focus(uw_compositor_t* comp);
void uw_set_cursor_name(uw_compositor_t* comp, char const* name);
void uw_compositor_request_redraw(uw_compositor_t* comp);

// Captures the next composited GPU output frame as ARGB8888 pixels.
void uw_compositor_request_capture(uw_compositor_t* comp, uint8_t* dst_argb32, int max_bytes);
bool uw_compositor_take_captured_frame(uw_compositor_t* comp, int* out_w, int* out_h);

#ifdef __cplusplus
}
#endif
