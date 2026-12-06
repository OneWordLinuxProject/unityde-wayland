#define _POSIX_C_SOURCE 200809L
#define WLR_USE_UNSTABLE
#include <libinput.h>
#include <wlr/backend/libinput.h>
#include <wlr/types/wlr_linux_dmabuf_v1.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_virtual_pointer_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_data_control_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#define SAFE_WL_LIST_REMOVE(link_ptr) do { \
    if ((link_ptr) != NULL && (link_ptr)->prev != NULL && (link_ptr)->next != NULL) { \
        wl_list_remove(link_ptr); \
        (link_ptr)->prev = NULL; \
        (link_ptr)->next = NULL; \
    } \
} while (0)

#include "unity/wlr_bridge.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <drm_fourcc.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/config.h>
#include <wlr/backend.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/render/allocator.h>
#include <wlr/render/egl.h>
#include <wlr/render/gles2.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#ifdef WLR_HAS_XWAYLAND
#include <wlr/xwayland/xwayland.h>
#endif
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#define UW_SSD_TITLEBAR_H 28
#define UW_SSD_BORDER_PX  1

struct uw_scene_rect {
  struct wlr_scene_rect* rect;
};

struct uw_pixel_buffer {
  struct wlr_buffer base;
  void* pixels;
  size_t stride;
};

struct uw_scene_buffer {
  struct wlr_scene_buffer* sbuf;
};

struct uw_output {
  struct uw_compositor* comp;
  struct wlr_output* wlr_output;
  struct wlr_scene_output* scene_output;
  struct wl_listener frame;
  struct wl_listener request_state;
  struct wl_listener destroy;
  struct wl_list link;
};

struct uw_keyboard {
  struct uw_compositor* comp;
  struct wlr_keyboard* wlr_keyboard;
  struct wl_listener modifiers;
  struct wl_listener key;
  struct wl_listener destroy;
  struct wl_list link;
};

struct uw_xdg_decoration {
  uw_window_t* win;
  struct wlr_xdg_toplevel_decoration_v1* deco;
  struct wl_listener request_mode;
  struct wl_listener destroy;
};

struct uw_window {
  struct uw_compositor* comp;
  uint64_t id;
  int32_t pid;

  struct wlr_xdg_toplevel* xdg_toplevel;
  struct uw_xdg_decoration* xdg_decoration;
#ifdef WLR_HAS_XWAYLAND
  struct wlr_xwayland_surface* xwayland_surface;
  char* cached_title;
  char* cached_app_id;
#endif
  struct wlr_scene_tree* scene_tree;
  struct wlr_scene_tree* surface_tree;
  struct wlr_scene_buffer* titlebar_buf;
  struct wlr_scene_rect* border_rects[4]; // left, right, bottom, top (top used for CSD borders)
  struct wlr_foreign_toplevel_handle_v1* foreign_handle;

  bool mapped;
  bool maximized;
  bool minimized;
  bool fullscreen;
  bool active;
  bool ssd_enabled;
  bool in_scale_mode;
  bool is_xwayland;
  int ws_x;
  int ws_y;
  int32_t content_w;
  int32_t content_h;
  uw_box_t geo;

  struct wl_listener map;
  struct wl_listener unmap;
  struct wl_listener commit;
  struct wl_listener destroy;
  struct wl_listener request_maximize;
  struct wl_listener request_minimize;
  struct wl_listener request_fullscreen;
  struct wl_listener request_move;
  struct wl_listener request_resize;
  struct wl_listener set_title;
  struct wl_listener set_app_id;

#ifdef WLR_HAS_XWAYLAND
  struct wl_listener xw_associate;
  struct wl_listener xw_dissociate;
  struct wl_listener xw_surface_tree_destroy;
  struct wl_listener xw_request_configure;
  struct wl_listener xw_request_activate;
  struct wl_listener xw_set_decorations;
#endif

  struct wl_listener ft_request_maximize;
  struct wl_listener ft_request_minimize;
  struct wl_listener ft_request_activate;
  struct wl_listener ft_request_fullscreen;
  struct wl_listener ft_request_close;

  struct wl_list link;
};

struct uw_layer_surface {
  struct uw_compositor* comp;
  struct wlr_layer_surface_v1* layer_surface;
  struct wlr_scene_layer_surface_v1* scene_layer;
  struct wl_listener map;
  struct wl_listener unmap;
  struct wl_listener commit;
  struct wl_listener destroy;
};

struct uw_lock_surface {
  struct uw_compositor* comp;
  struct wlr_session_lock_surface_v1* lock_surface;
  struct wlr_scene_tree* scene_tree;
  struct wl_listener map;
  struct wl_listener destroy;
};

struct uw_compositor {
  struct wl_display* wl_display;
  struct wl_event_loop* event_loop;
  struct wlr_backend* backend;
  struct wlr_renderer* renderer;
  struct wlr_allocator* allocator;
  struct wlr_scene* scene;
  struct wlr_output_layout* output_layout;
  struct wlr_scene_output_layout* scene_layout;

  struct wlr_scene_tree* layers[6];

  struct wlr_compositor* wlr_compositor;
  struct wlr_xdg_shell* xdg_shell;
  struct wlr_xdg_decoration_manager_v1* xdg_decoration_mgr;
#ifdef WLR_HAS_XWAYLAND
  struct wlr_xwayland* xwayland;
  struct wl_listener xwayland_ready;
  struct wl_listener new_xwayland_surface;
#endif
  struct wlr_layer_shell_v1* layer_shell;
  struct wlr_foreign_toplevel_manager_v1* foreign_toplevel_mgr;
  struct wlr_session_lock_manager_v1* session_lock_mgr;
  struct wlr_virtual_pointer_manager_v1* virtual_pointer_mgr;
  struct wlr_virtual_keyboard_manager_v1* virtual_keyboard_mgr;
  struct wlr_seat* seat;
  struct wlr_cursor* cursor;
  struct wlr_xcursor_manager* cursor_mgr;
  struct wlr_cursor_shape_manager_v1* cursor_shape_mgr;
  struct wl_listener cursor_shape_request;
  struct wl_listener request_set_selection;
  struct wl_listener request_set_primary_selection;
  uint32_t current_mods;
  bool override_cursor;

  struct wl_list outputs;
  struct wl_list keyboards;
  struct wl_list windows;
  uint64_t next_window_id;
  char const* socket_name;

  struct wlr_session_lock_v1* active_lock;
  bool locked;

  uint8_t* capture_buf;
  int capture_max_bytes;
  int capture_w;
  int capture_h;
  bool capture_pending;
  bool capture_ready;

  struct wl_listener new_output;
  struct wl_listener new_input;
  struct wl_listener new_virtual_pointer;
  struct wl_listener new_virtual_keyboard;
  struct wl_listener new_xdg_toplevel;
  struct wl_listener new_xdg_popup;
  struct wl_listener new_xdg_decoration;
  struct wl_listener new_layer_surface;
  struct wl_listener new_lock;
  struct wl_listener lock_new_surface;
  struct wl_listener lock_unlock;
  struct wl_listener lock_destroy;

  struct wl_listener cursor_motion;
  struct wl_listener cursor_motion_absolute;
  struct wl_listener cursor_button;
  struct wl_listener cursor_axis;
  struct wl_listener cursor_frame;
  struct wl_listener request_set_cursor;

  struct wl_event_source* tick_timer;
  struct wl_event_source* smoke_timer;
  struct timespec last_tick_ts;

  uw_callbacks_t cbs;
};

static uint32_t WlrModsToMask(uint32_t wlr_mods) {
  return wlr_mods;
}

static struct wlr_scene_tree* GetLayerTree(uw_compositor_t* comp, uw_layer_id_t layer) {
  int idx = (int)layer;
  if (idx < 0 || idx > 5) idx = UW_LAYER_UNITY_SHELL;
  return comp->layers[idx];
}

// ---------- Output ----------

static void OutputFrame(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_output* out = wl_container_of(listener, out, frame);
  if (!out->scene_output) return;
  struct uw_compositor* comp = out->comp;

  if (comp->capture_pending && comp->capture_buf) {
    struct wlr_output_state st;
    wlr_output_state_init(&st);
    if (wlr_scene_output_build_state(out->scene_output, &st, NULL) && st.buffer) {
      struct wlr_texture* tex = wlr_texture_from_buffer(comp->renderer, st.buffer);
      if (tex && comp->capture_max_bytes >= (int)(tex->width * tex->height * 4)) {
        struct wlr_texture_read_pixels_options opts = {
          .data = comp->capture_buf,
          .format = DRM_FORMAT_ARGB8888,
          .stride = tex->width * 4,
        };
        if (wlr_texture_read_pixels(tex, &opts)) {
          comp->capture_w = (int)tex->width;
          comp->capture_h = (int)tex->height;
          comp->capture_pending = false;
          comp->capture_ready = true;
        }
      }
      if (tex) wlr_texture_destroy(tex);
    }
    wlr_output_commit_state(out->wlr_output, &st);
    wlr_output_state_finish(&st);
  } else {
    wlr_scene_output_commit(out->scene_output, NULL);
  }

  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  wlr_scene_output_send_frame_done(out->scene_output, &now);
}

static void OutputRequestState(struct wl_listener* listener, void* data) {
  struct uw_output* out = wl_container_of(listener, out, request_state);
  struct wlr_output_event_request_state* event = data;
  wlr_output_commit_state(out->wlr_output, event->state);
  if (out->comp->cbs.on_output_added) {
    uw_box_t box = uw_compositor_get_primary_output_box(out->comp);
    out->comp->cbs.on_output_added(out->comp->cbs.user_data, out, box);
  }
}

static void OutputDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_output* out = wl_container_of(listener, out, destroy);
  if (out->comp->cbs.on_output_removed) {
    out->comp->cbs.on_output_removed(out->comp->cbs.user_data, out);
  }
  SAFE_WL_LIST_REMOVE(&out->frame.link);
  SAFE_WL_LIST_REMOVE(&out->request_state.link);
  SAFE_WL_LIST_REMOVE(&out->destroy.link);
  SAFE_WL_LIST_REMOVE(&out->link);
  free(out);
}

static void NewOutput(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_output);
  struct wlr_output* wlr_out = data;

  wlr_output_init_render(wlr_out, comp->allocator, comp->renderer);

  struct wlr_output_state state;
  wlr_output_state_init(&state);
  wlr_output_state_set_enabled(&state, true);
  struct wlr_output_mode* mode = wlr_output_preferred_mode(wlr_out);
  if (mode && mode->refresh > 0) {
    wlr_output_state_set_mode(&state, mode);
  } else if (mode) {
    wlr_output_state_set_custom_mode(&state, mode->width, mode->height, 60000);
  } else {
    wlr_output_state_set_custom_mode(&state, 1280, 800, 60000);
  }
  wlr_output_commit_state(wlr_out, &state);
  wlr_output_state_finish(&state);

  struct uw_output* out = calloc(1, sizeof(*out));
  out->comp = comp;
  out->wlr_output = wlr_out;
  wl_list_insert(&comp->outputs, &out->link);

  out->frame.notify = OutputFrame;
  wl_signal_add(&wlr_out->events.frame, &out->frame);
  out->request_state.notify = OutputRequestState;
  wl_signal_add(&wlr_out->events.request_state, &out->request_state);
  out->destroy.notify = OutputDestroy;
  wl_signal_add(&wlr_out->events.destroy, &out->destroy);

  struct wlr_output_layout_output* l_out = wlr_output_layout_add_auto(comp->output_layout, wlr_out);
  out->scene_output = wlr_scene_output_create(comp->scene, wlr_out);
  if (l_out && out->scene_output) {
    wlr_scene_output_layout_add_output(comp->scene_layout, l_out, out->scene_output);
  }

  if (comp->cbs.on_output_added) {
    uw_box_t box = uw_compositor_get_primary_output_box(comp);
    comp->cbs.on_output_added(comp->cbs.user_data, out, box);
  }
}

// ---------- Keyboard & Pointer ----------

static void KeyboardModifiers(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_keyboard* kb = wl_container_of(listener, kb, modifiers);
  kb->comp->current_mods = WlrModsToMask(wlr_keyboard_get_modifiers(kb->wlr_keyboard));
  if (kb->comp->seat) {
    wlr_seat_set_keyboard(kb->comp->seat, kb->wlr_keyboard);
    wlr_seat_keyboard_notify_modifiers(kb->comp->seat, &kb->wlr_keyboard->modifiers);
  }
}

static void KeyboardKey(struct wl_listener* listener, void* data) {
  struct uw_keyboard* kb = wl_container_of(listener, kb, key);
  struct wlr_keyboard_key_event* event = data;
  struct uw_compositor* comp = kb->comp;

  uint32_t keycode = event->keycode + 8;
  xkb_keysym_t const* syms = NULL;
  int nsyms = 0;
  if (kb->wlr_keyboard->xkb_state) {
    nsyms = xkb_state_key_get_syms(kb->wlr_keyboard->xkb_state, keycode, &syms);
  }

  uint32_t mods = WlrModsToMask(wlr_keyboard_get_modifiers(kb->wlr_keyboard));
  comp->current_mods = mods;
  bool pressed = (event->state == WL_KEYBOARD_KEY_STATE_PRESSED);
  bool consumed = false;

  if (comp->cbs.on_key_event) {
    xkb_keysym_t sym = (nsyms > 0 && syms) ? syms[0] : XKB_KEY_NoSymbol;
    consumed = comp->cbs.on_key_event(comp->cbs.user_data, sym, mods, pressed, event->time_msec);
  }

  if (!consumed) {
    wlr_seat_set_keyboard(comp->seat, kb->wlr_keyboard);
    wlr_seat_keyboard_notify_key(comp->seat, event->time_msec, event->keycode, event->state);
  }
}

static void KeyboardDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_keyboard* kb = wl_container_of(listener, kb, destroy);
  SAFE_WL_LIST_REMOVE(&kb->modifiers.link);
  SAFE_WL_LIST_REMOVE(&kb->key.link);
  SAFE_WL_LIST_REMOVE(&kb->destroy.link);
  SAFE_WL_LIST_REMOVE(&kb->link);
  free(kb);
}

static void AttachInputDevice(struct uw_compositor* comp, struct wlr_input_device* dev) {
  if (!comp || !dev) return;

  switch (dev->type) {
    case WLR_INPUT_DEVICE_KEYBOARD: {
      struct wlr_keyboard* wlr_kb = wlr_keyboard_from_input_device(dev);
      struct xkb_context* ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
      const char* lay = getenv("XKB_DEFAULT_LAYOUT");
      struct xkb_rule_names rules = { .layout = (lay && *lay) ? lay : "tr" };
      struct xkb_keymap* keymap = xkb_keymap_new_from_names(ctx, &rules, XKB_KEYMAP_COMPILE_NO_FLAGS);
      if (keymap) {
        wlr_keyboard_set_keymap(wlr_kb, keymap);
        xkb_keymap_unref(keymap);
      }
      xkb_context_unref(ctx);
      wlr_keyboard_set_repeat_info(wlr_kb, 25, 600);

      struct uw_keyboard* kb = calloc(1, sizeof(*kb));
      kb->comp = comp;
      kb->wlr_keyboard = wlr_kb;
      wl_list_insert(&comp->keyboards, &kb->link);

      kb->modifiers.notify = KeyboardModifiers;
      wl_signal_add(&wlr_kb->events.modifiers, &kb->modifiers);
      kb->key.notify = KeyboardKey;
      wl_signal_add(&wlr_kb->events.key, &kb->key);
      kb->destroy.notify = KeyboardDestroy;
      wl_signal_add(&dev->events.destroy, &kb->destroy);

      wlr_seat_set_keyboard(comp->seat, wlr_kb);
      break;
    }
    case WLR_INPUT_DEVICE_POINTER: {
      wlr_cursor_attach_input_device(comp->cursor, dev);
      if (wlr_input_device_is_libinput(dev)) {
        struct libinput_device* ld = wlr_libinput_get_device_handle(dev);
        if (ld && libinput_device_config_tap_get_finger_count(ld) > 0) {
          libinput_device_config_tap_set_enabled(ld, LIBINPUT_CONFIG_TAP_ENABLED);
          libinput_device_config_tap_set_drag_enabled(ld, LIBINPUT_CONFIG_DRAG_ENABLED);
        }
      }
      break;
    }
    default:
      break;
  }

  uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
  if (!wl_list_empty(&comp->keyboards)) {
    caps |= WL_SEAT_CAPABILITY_KEYBOARD;
  }
  wlr_seat_set_capabilities(comp->seat, caps);
}

static void NewInput(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_input);
  struct wlr_input_device* dev = data;
  AttachInputDevice(comp, dev);
}

static void NewVirtualPointer(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_virtual_pointer);
  struct wlr_virtual_pointer_v1_new_pointer_event* ev = data;
  if (!ev || !ev->new_pointer) return;
  AttachInputDevice(comp, &ev->new_pointer->pointer.base);
  if (ev->suggested_output) {
    wlr_cursor_map_input_to_output(comp->cursor, &ev->new_pointer->pointer.base, ev->suggested_output);
  }
}

static void NewVirtualKeyboard(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_virtual_keyboard);
  struct wlr_virtual_keyboard_v1* vk = data;
  if (!vk) return;
  AttachInputDevice(comp, &vk->keyboard.base);
}

static void ProcessPointerMotion(struct uw_compositor* comp, uint32_t time_ms, double dx, double dy) {
  if (comp->cbs.on_pointer_motion) {
    comp->cbs.on_pointer_motion(comp->cbs.user_data, comp->cursor->x, comp->cursor->y, dx, dy, time_ms);
  }

  double sx = 0, sy = 0;
  struct wlr_scene_node* node = wlr_scene_node_at(&comp->scene->tree.node,
                                                  comp->cursor->x, comp->cursor->y, &sx, &sy);
  struct wlr_surface* surface = NULL;
  if (node && node->type == WLR_SCENE_NODE_BUFFER) {
    struct wlr_scene_buffer* sbuf = wlr_scene_buffer_from_node(node);
    struct wlr_scene_surface* ssurf = wlr_scene_surface_try_from_buffer(sbuf);
    if (ssurf) surface = ssurf->surface;
  }

  if (surface && !comp->override_cursor) {
    wlr_seat_pointer_notify_enter(comp->seat, surface, sx, sy);
    wlr_seat_pointer_notify_motion(comp->seat, time_ms, sx, sy);
  } else {
    if (!comp->override_cursor)
      wlr_cursor_set_xcursor(comp->cursor, comp->cursor_mgr, "default");
    wlr_seat_pointer_notify_clear_focus(comp->seat);
  }
}

static void CursorMotion(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, cursor_motion);
  struct wlr_pointer_motion_event* ev = data;
  wlr_cursor_move(comp->cursor, &ev->pointer->base, ev->delta_x, ev->delta_y);
  ProcessPointerMotion(comp, ev->time_msec, ev->delta_x, ev->delta_y);
}

static void CursorMotionAbsolute(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, cursor_motion_absolute);
  struct wlr_pointer_motion_absolute_event* ev = data;
  double old_x = comp->cursor->x, old_y = comp->cursor->y;
  wlr_cursor_warp_absolute(comp->cursor, &ev->pointer->base, ev->x, ev->y);
  ProcessPointerMotion(comp, ev->time_msec, comp->cursor->x - old_x, comp->cursor->y - old_y);
}

static uw_window_t* SceneNodeFindWindow(struct uw_compositor* comp, struct wlr_scene_node* node) {
  if (!comp || !node) return NULL;
  for (struct wlr_scene_node* cur = node; cur != NULL; cur = cur->parent ? &cur->parent->node : NULL) {
    if (cur == &comp->scene->tree.node) break;
    if (cur->data != NULL)
      return (uw_window_t*)cur->data;
  }
  return NULL;
}

static void CursorButton(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, cursor_button);
  struct wlr_pointer_button_event* ev = data;
  bool pressed = (ev->state == WL_POINTER_BUTTON_STATE_PRESSED);

  bool consumed = false;
  if (comp->cbs.on_pointer_button) {
    consumed = comp->cbs.on_pointer_button(comp->cbs.user_data,
                                           comp->cursor->x, comp->cursor->y,
                                           ev->button, pressed, ev->time_msec);
  }
  if (consumed) return;

  if (pressed) {
    uw_window_t* hit = uw_compositor_window_at(comp, comp->cursor->x, comp->cursor->y);
    if (hit && !hit->active) {
      uw_window_activate(hit, true);
    }
  }

  wlr_seat_pointer_notify_button(comp->seat, ev->time_msec, ev->button, ev->state);
}

static void CursorAxis(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, cursor_axis);
  struct wlr_pointer_axis_event* ev = data;
  if (comp->cbs.on_pointer_axis) {
    bool consumed = comp->cbs.on_pointer_axis(
      comp->cbs.user_data, comp->cursor->x, comp->cursor->y,
      (uint32_t)ev->orientation, ev->delta, ev->delta_discrete, ev->time_msec);
    if (consumed) return;
  }
  wlr_seat_pointer_notify_axis(comp->seat, ev->time_msec, ev->orientation,
                               ev->delta, ev->delta_discrete, ev->source,
                               ev->relative_direction);
}

static void CursorFrame(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_compositor* comp = wl_container_of(listener, comp, cursor_frame);
  wlr_seat_pointer_notify_frame(comp->seat);
}

static void SeatRequestSetCursor(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, request_set_cursor);
  struct wlr_seat_pointer_request_set_cursor_event* ev = data;
  if (comp->seat->pointer_state.focused_client == ev->seat_client) {
    wlr_cursor_set_surface(comp->cursor, ev->surface, ev->hotspot_x, ev->hotspot_y);
  }
}

static void CursorShapeRequest(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, cursor_shape_request);
  struct wlr_cursor_shape_manager_v1_request_set_shape_event* ev = data;
  if (comp->seat->pointer_state.focused_client == ev->seat_client && !comp->override_cursor) {
    char const* name = wlr_cursor_shape_v1_name(ev->shape);
    wlr_cursor_set_xcursor(comp->cursor, comp->cursor_mgr, name ? name : "default");
  }
}

static void SeatRequestSetSelection(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, request_set_selection);
  struct wlr_seat_request_set_selection_event* ev = data;
  wlr_seat_set_selection(comp->seat, ev->source, ev->serial);
}

static void SeatRequestSetPrimarySelection(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, request_set_primary_selection);
  struct wlr_seat_request_set_primary_selection_event* ev = data;
  wlr_seat_set_primary_selection(comp->seat, ev->source, ev->serial);
}

// ---------- XDG Toplevel + Foreign Toplevel ----------

static void SyncForeignState(uw_window_t* win) {
  if (!win->foreign_handle) return;
  wlr_foreign_toplevel_handle_v1_set_maximized(win->foreign_handle, win->maximized);
  wlr_foreign_toplevel_handle_v1_set_minimized(win->foreign_handle, win->minimized);
  wlr_foreign_toplevel_handle_v1_set_fullscreen(win->foreign_handle, win->fullscreen);
  wlr_foreign_toplevel_handle_v1_set_activated(win->foreign_handle, win->active);
}

static void FtRequestMaximize(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, ft_request_maximize);
  struct wlr_foreign_toplevel_handle_v1_maximized_event* ev = data;
  uw_window_set_maximized(win, ev->maximized);
}

static void FtRequestMinimize(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, ft_request_minimize);
  struct wlr_foreign_toplevel_handle_v1_minimized_event* ev = data;
  uw_window_set_minimized(win, ev->minimized);
}

static void FtRequestActivate(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, ft_request_activate);
  uw_window_activate(win, true);
}

static void FtRequestFullscreen(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, ft_request_fullscreen);
  struct wlr_foreign_toplevel_handle_v1_fullscreen_event* ev = data;
  uw_window_set_fullscreen(win, ev->fullscreen);
}

static void FtRequestClose(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, ft_request_close);
  uw_window_close(win);
}

static void SyncWindowDecorationLayout(uw_window_t* win);
static void AttachForeignHandle(uw_window_t* win, char const* title, char const* app_id);
static void DetachForeignHandle(uw_window_t* win);

static bool ContainsCaseInsensitive(char const* hay, char const* needle) {
  if (!hay || !needle || !*needle) return false;
  size_t nlen = strlen(needle);
  for (char const* p = hay; *p; ++p) {
    size_t i = 0;
    while (i < nlen && p[i]) {
      char a = p[i];
      char b = needle[i];
      if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
      if (a != b) break;
      ++i;
    }
    if (i == nlen) return true;
  }
  return false;
}

static bool IsSelfDecoratedAppId(char const* aid) {
  if (!aid || !*aid) return false;
  return ContainsCaseInsensitive(aid, "unity-wayland-settings") ||
         ContainsCaseInsensitive(aid, "org.unity7wayland.settings") ||
         ContainsCaseInsensitive(aid, "ubports") ||
         ContainsCaseInsensitive(aid, "lomiri");
}

static bool HasActiveSsd(uw_window_t const* win) {
  return win && win->ssd_enabled && !win->maximized && !win->fullscreen && !win->in_scale_mode;
}

static bool HasClientOutlineAppId(char const* aid) {
  if (!aid || !*aid) return false;
  return ContainsCaseInsensitive(aid, "org.gnome.") ||
         ContainsCaseInsensitive(aid, "nautilus");
}

static void SyncWindowDecorationLayout(uw_window_t* win) {
  if (!win) return;
  bool active_ssd = HasActiveSsd(win);
  char const* aid = (win->xdg_toplevel && win->xdg_toplevel->app_id) ? win->xdg_toplevel->app_id : "";
  bool client_has_outline = HasClientOutlineAppId(aid);
  int32_t cw = win->content_w > 0 ? win->content_w : (win->geo.width > 0 ? win->geo.width : 640);
  int32_t ch = win->content_h > 0 ? win->content_h : (win->geo.height > 0 ? win->geo.height : 480);

  if (active_ssd) {
    int32_t bpx = client_has_outline ? 0 : UW_SSD_BORDER_PX;
    win->geo.width = cw + 2 * bpx;
    win->geo.height = ch + UW_SSD_TITLEBAR_H + bpx;
    if (win->surface_tree)
      wlr_scene_node_set_position(&win->surface_tree->node, bpx, UW_SSD_TITLEBAR_H);
    if (win->titlebar_buf) {
      wlr_scene_node_set_position(&win->titlebar_buf->node, 0, 0);
      wlr_scene_node_set_enabled(&win->titlebar_buf->node, win->mapped);
      wlr_scene_node_raise_to_top(&win->titlebar_buf->node);
    }
    if (!client_has_outline) {
      if (win->border_rects[0]) {
        wlr_scene_node_set_position(&win->border_rects[0]->node, 0, UW_SSD_TITLEBAR_H);
        wlr_scene_rect_set_size(win->border_rects[0], UW_SSD_BORDER_PX, ch);
        wlr_scene_node_set_enabled(&win->border_rects[0]->node, win->mapped);
        wlr_scene_node_raise_to_top(&win->border_rects[0]->node);
      }
      if (win->border_rects[1]) {
        wlr_scene_node_set_position(&win->border_rects[1]->node, UW_SSD_BORDER_PX + cw, UW_SSD_TITLEBAR_H);
        wlr_scene_rect_set_size(win->border_rects[1], UW_SSD_BORDER_PX, ch);
        wlr_scene_node_set_enabled(&win->border_rects[1]->node, win->mapped);
        wlr_scene_node_raise_to_top(&win->border_rects[1]->node);
      }
      if (win->border_rects[2]) {
        wlr_scene_node_set_position(&win->border_rects[2]->node, 0, UW_SSD_TITLEBAR_H + ch);
        wlr_scene_rect_set_size(win->border_rects[2], cw + 2 * UW_SSD_BORDER_PX, UW_SSD_BORDER_PX);
        wlr_scene_node_set_enabled(&win->border_rects[2]->node, win->mapped);
        wlr_scene_node_raise_to_top(&win->border_rects[2]->node);
      }
      if (win->border_rects[3]) {
        wlr_scene_node_set_enabled(&win->border_rects[3]->node, false);
      }
    } else {
      for (int i = 0; i < 4; ++i) {
        if (win->border_rects[i])
          wlr_scene_node_set_enabled(&win->border_rects[i]->node, false);
      }
    }
  } else {
    win->geo.width = cw;
    win->geo.height = ch;
    if (win->surface_tree)
      wlr_scene_node_set_position(&win->surface_tree->node, 0, 0);
    if (win->titlebar_buf)
      wlr_scene_node_set_enabled(&win->titlebar_buf->node, false);
    for (int i = 0; i < 4; ++i) {
      if (win->border_rects[i])
        wlr_scene_node_set_enabled(&win->border_rects[i]->node, false);
    }
  }
}

static void InitWindowSceneChrome(uw_window_t* win, struct uw_compositor* comp) {
  win->scene_tree = wlr_scene_tree_create(comp->layers[UW_LAYER_NORMAL_WINDOWS]);
  if (!win->scene_tree) return;
  win->scene_tree->node.data = win;
  win->titlebar_buf = wlr_scene_buffer_create(win->scene_tree, NULL);
  if (win->titlebar_buf)
    wlr_scene_node_set_enabled(&win->titlebar_buf->node, false);
  float border_col[4] = {0.20f, 0.19f, 0.17f, 1.0f};
  for (int i = 0; i < 4; ++i) {
    win->border_rects[i] = wlr_scene_rect_create(win->scene_tree, 1, 1, border_col);
    if (win->border_rects[i])
      wlr_scene_node_set_enabled(&win->border_rects[i]->node, false);
  }
}

static void AttachForeignHandle(uw_window_t* win, char const* title, char const* app_id) {
  if (!win || win->foreign_handle || !win->comp->foreign_toplevel_mgr) return;
  win->foreign_handle = wlr_foreign_toplevel_handle_v1_create(win->comp->foreign_toplevel_mgr);
  if (!win->foreign_handle) return;
  if (title)
    wlr_foreign_toplevel_handle_v1_set_title(win->foreign_handle, title);
  if (app_id)
    wlr_foreign_toplevel_handle_v1_set_app_id(win->foreign_handle, app_id);

  win->ft_request_maximize.notify = FtRequestMaximize;
  wl_signal_add(&win->foreign_handle->events.request_maximize, &win->ft_request_maximize);
  win->ft_request_minimize.notify = FtRequestMinimize;
  wl_signal_add(&win->foreign_handle->events.request_minimize, &win->ft_request_minimize);
  win->ft_request_activate.notify = FtRequestActivate;
  wl_signal_add(&win->foreign_handle->events.request_activate, &win->ft_request_activate);
  win->ft_request_fullscreen.notify = FtRequestFullscreen;
  wl_signal_add(&win->foreign_handle->events.request_fullscreen, &win->ft_request_fullscreen);
  win->ft_request_close.notify = FtRequestClose;
  wl_signal_add(&win->foreign_handle->events.request_close, &win->ft_request_close);
}

static void DetachForeignHandle(uw_window_t* win) {
  if (!win || !win->foreign_handle) return;
  SAFE_WL_LIST_REMOVE(&win->ft_request_maximize.link);
  SAFE_WL_LIST_REMOVE(&win->ft_request_minimize.link);
  SAFE_WL_LIST_REMOVE(&win->ft_request_activate.link);
  SAFE_WL_LIST_REMOVE(&win->ft_request_fullscreen.link);
  SAFE_WL_LIST_REMOVE(&win->ft_request_close.link);
  wlr_foreign_toplevel_handle_v1_destroy(win->foreign_handle);
  win->foreign_handle = NULL;
}

static void XdgToplevelMap(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, map);
  win->mapped = true;
  if (!win->xdg_decoration && win->xdg_toplevel)
    win->ssd_enabled = !IsSelfDecoratedAppId(win->xdg_toplevel->app_id);
  if (win->content_w <= 0) win->content_w = 640;
  if (win->content_h <= 0) win->content_h = 480;
  SyncWindowDecorationLayout(win);

  AttachForeignHandle(win, win->xdg_toplevel->title, win->xdg_toplevel->app_id);

  if (win->comp->cbs.on_window_mapped) {
    win->comp->cbs.on_window_mapped(win->comp->cbs.user_data, win);
  }
  uw_window_activate(win, true);
  if (win->comp->cbs.on_window_metadata_changed) {
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
  }
}

static void XdgToplevelUnmap(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, unmap);
  win->mapped = false;
  win->active = false;
  SyncWindowDecorationLayout(win);
  DetachForeignHandle(win);

  if (win->comp->cbs.on_window_unmapped) {
    win->comp->cbs.on_window_unmapped(win->comp->cbs.user_data, win);
  }
}

static void ApplyXdgDecorationMode(struct uw_xdg_decoration* wd);

static void XdgToplevelCommit(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, commit);
  struct wlr_xdg_surface* xdg_surf = win->xdg_toplevel->base;
  if (xdg_surf->initial_commit) {
    if (wl_resource_get_version(win->xdg_toplevel->resource) >= 5) {
      wlr_xdg_toplevel_set_wm_capabilities(win->xdg_toplevel,
        WLR_XDG_TOPLEVEL_WM_CAPABILITIES_MAXIMIZE |
        WLR_XDG_TOPLEVEL_WM_CAPABILITIES_MINIMIZE |
        WLR_XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN);
    }
    if (win->xdg_decoration) {
      ApplyXdgDecorationMode(win->xdg_decoration);
    }
    wlr_xdg_toplevel_set_size(win->xdg_toplevel, 0, 0);
    if (win->maximized) {
      wlr_xdg_toplevel_set_maximized(win->xdg_toplevel, true);
    }
  } else {
    struct wlr_box geo = xdg_surf->geometry;
    int32_t nw = 0, nh = 0;
    if (geo.width > 0 && geo.height > 0) {
      nw = geo.width;
      nh = geo.height;
    } else if (xdg_surf->surface->current.width > 0) {
      nw = xdg_surf->surface->current.width;
      nh = xdg_surf->surface->current.height;
    }
    if (nw > 0 && nh > 0 && (nw != win->content_w || nh != win->content_h)) {
      win->content_w = nw;
      win->content_h = nh;
      int32_t prev_w = win->geo.width;
      int32_t prev_h = win->geo.height;
      SyncWindowDecorationLayout(win);
      if (win->mapped && (prev_w != win->geo.width || prev_h != win->geo.height)) {
        if (win->comp->cbs.on_window_metadata_changed)
          win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
      }
    }
  }
}

static void XdgToplevelDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, destroy);
  DetachForeignHandle(win);
  if (win->xdg_decoration) {
    win->xdg_decoration->win = NULL;
    win->xdg_decoration = NULL;
  }
  if (win->comp->cbs.on_window_destroyed) {
    win->comp->cbs.on_window_destroyed(win->comp->cbs.user_data, win);
  }

  SAFE_WL_LIST_REMOVE(&win->map.link);
  SAFE_WL_LIST_REMOVE(&win->unmap.link);
  SAFE_WL_LIST_REMOVE(&win->commit.link);
  SAFE_WL_LIST_REMOVE(&win->destroy.link);
  SAFE_WL_LIST_REMOVE(&win->request_maximize.link);
  SAFE_WL_LIST_REMOVE(&win->request_minimize.link);
  SAFE_WL_LIST_REMOVE(&win->request_fullscreen.link);
  SAFE_WL_LIST_REMOVE(&win->request_move.link);
  SAFE_WL_LIST_REMOVE(&win->request_resize.link);
  SAFE_WL_LIST_REMOVE(&win->set_title.link);
  SAFE_WL_LIST_REMOVE(&win->set_app_id.link);
  SAFE_WL_LIST_REMOVE(&win->link);
  if (win->scene_tree) wlr_scene_node_destroy(&win->scene_tree->node);
  free(win);
}

static void XdgToplevelReqMaximize(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_maximize);
  uw_window_set_maximized(win, win->xdg_toplevel->requested.maximized);
  if (!win->xdg_toplevel->base->initialized)
    ((win->xdg_toplevel->base) && (win->xdg_toplevel->base)->initialized ? wlr_xdg_surface_schedule_configure(win->xdg_toplevel->base) : 0);
}

static void XdgToplevelReqMinimize(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_minimize);
  uw_window_set_minimized(win, win->xdg_toplevel->requested.minimized);
}

static void XdgToplevelReqFullscreen(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_fullscreen);
  uw_window_set_fullscreen(win, win->xdg_toplevel->requested.fullscreen);
}

static void XdgToplevelReqMove(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_move);
  if (win->comp->cbs.on_window_request_move) {
    win->comp->cbs.on_window_request_move(win->comp->cbs.user_data, win);
  }
}

static void XdgToplevelReqResize(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, request_resize);
  struct wlr_xdg_toplevel_resize_event* ev = data;
  if (win->comp->cbs.on_window_request_resize) {
    win->comp->cbs.on_window_request_resize(win->comp->cbs.user_data, win, ev->edges);
  }
}

static void XdgToplevelSetTitle(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, set_title);
  if (win->foreign_handle && win->xdg_toplevel->title)
    wlr_foreign_toplevel_handle_v1_set_title(win->foreign_handle, win->xdg_toplevel->title);
  if (win->mapped && win->comp->cbs.on_window_metadata_changed)
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
}

static void XdgToplevelSetAppId(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, set_app_id);
  if (!win->xdg_decoration && win->xdg_toplevel) {
    win->ssd_enabled = !IsSelfDecoratedAppId(win->xdg_toplevel->app_id);
    SyncWindowDecorationLayout(win);
  }
  if (win->foreign_handle && win->xdg_toplevel->app_id)
    wlr_foreign_toplevel_handle_v1_set_app_id(win->foreign_handle, win->xdg_toplevel->app_id);
  if (win->mapped && win->comp->cbs.on_window_metadata_changed)
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
}

static void NewXdgToplevel(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_xdg_toplevel);
  struct wlr_xdg_toplevel* tl = data;

  uw_window_t* win = calloc(1, sizeof(*win));
  win->comp = comp;
  win->id = comp->next_window_id++;
  win->xdg_toplevel = tl;
  win->ssd_enabled = !IsSelfDecoratedAppId(tl->app_id); // Unity SSD titlebar+borders by default unless self-decorated
  tl->base->data = win;

  struct wl_client* client = wl_resource_get_client(tl->resource);
  pid_t pid = 0;
  if (client)
    wl_client_get_credentials(client, &pid, NULL, NULL);
  win->pid = (int32_t)pid;

  InitWindowSceneChrome(win, comp);
  if (win->scene_tree) {
    win->surface_tree = wlr_scene_xdg_surface_create(win->scene_tree, tl->base);
    win->geo.x = 66;
    win->geo.y = 24;
    wlr_scene_node_set_position(&win->scene_tree->node, win->geo.x, win->geo.y);
    SyncWindowDecorationLayout(win);
  }

  wl_list_insert(&comp->windows, &win->link);

  win->map.notify = XdgToplevelMap;
  wl_signal_add(&tl->base->surface->events.map, &win->map);
  win->unmap.notify = XdgToplevelUnmap;
  wl_signal_add(&tl->base->surface->events.unmap, &win->unmap);
  win->commit.notify = XdgToplevelCommit;
  wl_signal_add(&tl->base->surface->events.commit, &win->commit);
  win->destroy.notify = XdgToplevelDestroy;
  wl_signal_add(&tl->events.destroy, &win->destroy);

  win->request_maximize.notify = XdgToplevelReqMaximize;
  wl_signal_add(&tl->events.request_maximize, &win->request_maximize);
  win->request_minimize.notify = XdgToplevelReqMinimize;
  wl_signal_add(&tl->events.request_minimize, &win->request_minimize);
  win->request_fullscreen.notify = XdgToplevelReqFullscreen;
  wl_signal_add(&tl->events.request_fullscreen, &win->request_fullscreen);
  win->request_move.notify = XdgToplevelReqMove;
  wl_signal_add(&tl->events.request_move, &win->request_move);
  win->request_resize.notify = XdgToplevelReqResize;
  wl_signal_add(&tl->events.request_resize, &win->request_resize);
  win->set_title.notify = XdgToplevelSetTitle;
  wl_signal_add(&tl->events.set_title, &win->set_title);
  win->set_app_id.notify = XdgToplevelSetAppId;
  wl_signal_add(&tl->events.set_app_id, &win->set_app_id);
}

struct uw_popup_state {
  struct wlr_xdg_popup* popup;
  struct wlr_scene_tree* scene_tree;
  struct wl_listener commit;
  struct wl_listener destroy;
};

static void XdgPopupCommit(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_popup_state* ps = wl_container_of(listener, ps, commit);
  if (ps->popup && ps->popup->base && ps->popup->base->initial_commit) {
    struct wlr_box box = {0, 0, 1920, 1200};
    struct wlr_xdg_surface* root = wlr_xdg_surface_try_from_wlr_surface(ps->popup->parent);
    while (root && root->role == WLR_XDG_SURFACE_ROLE_POPUP && root->popup) {
      root = wlr_xdg_surface_try_from_wlr_surface(root->popup->parent);
    }
    if (root && root->role == WLR_XDG_SURFACE_ROLE_TOPLEVEL && root->data) {
      uw_window_t* win = (uw_window_t*)root->data;
      if (win && win->comp) {
        uw_box_t ob = uw_compositor_get_primary_output_box(win->comp);
        box.x = ob.x - win->geo.x;
        box.y = ob.y - win->geo.y;
        box.width = ob.width > 0 ? ob.width : 1920;
        box.height = ob.height > 0 ? ob.height : 1200;
      }
    }
    wlr_xdg_popup_unconstrain_from_box(ps->popup, &box);
  }
}

static void XdgPopupDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_popup_state* ps = wl_container_of(listener, ps, destroy);
  SAFE_WL_LIST_REMOVE(&ps->commit.link);
  SAFE_WL_LIST_REMOVE(&ps->destroy.link);
  free(ps);
}

static void NewXdgPopup(struct wl_listener* listener, void* data) {
  (void)listener;
  struct wlr_xdg_popup* popup = data;
  struct wlr_xdg_surface* parent = wlr_xdg_surface_try_from_wlr_surface(popup->parent);
  if (!parent || !parent->data) return;

  struct wlr_scene_tree* ptree = NULL;
  if (parent->role == WLR_XDG_SURFACE_ROLE_TOPLEVEL) {
    uw_window_t* win = (uw_window_t*)parent->data;
    ptree = win->surface_tree ? win->surface_tree : win->scene_tree;
  } else if (parent->role == WLR_XDG_SURFACE_ROLE_POPUP) {
    ptree = (struct wlr_scene_tree*)parent->data;
  }
  if (ptree) {
    struct wlr_scene_tree* st = wlr_scene_xdg_surface_create(ptree, popup->base);
    popup->base->data = st;
    struct uw_popup_state* ps = calloc(1, sizeof(*ps));
    ps->popup = popup;
    ps->scene_tree = st;
    ps->commit.notify = XdgPopupCommit;
    wl_signal_add(&popup->base->surface->events.commit, &ps->commit);
    ps->destroy.notify = XdgPopupDestroy;
    wl_signal_add(&popup->events.destroy, &ps->destroy);
  }
}

static void ApplyXdgDecorationMode(struct uw_xdg_decoration* wd) {
  if (!wd || !wd->deco) return;
  const char* aid = (wd->deco->toplevel && wd->deco->toplevel->app_id) ? wd->deco->toplevel->app_id : "";
  bool self_titled = IsSelfDecoratedAppId(aid);
  bool client_wants_csd = (wd->deco->requested_mode == WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
  bool want_ssd = (!self_titled && !client_wants_csd);
  enum wlr_xdg_toplevel_decoration_v1_mode chosen = want_ssd
    ? WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE
    : WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE;

  if (wd->deco->toplevel && wd->deco->toplevel->base && wd->deco->toplevel->base->initialized) {
    if ((wd->deco) && (wd->deco)->toplevel && (wd->deco)->toplevel->base && (wd->deco)->toplevel->base->initialized) wlr_xdg_toplevel_decoration_v1_set_mode((wd->deco), chosen);
  }
  if (wd->win) {
    wd->win->ssd_enabled = want_ssd;
    SyncWindowDecorationLayout(wd->win);
    if (wd->win->mapped && wd->win->comp->cbs.on_window_metadata_changed)
      wd->win->comp->cbs.on_window_metadata_changed(wd->win->comp->cbs.user_data, wd->win);
  }
}

static void XdgDecoRequestMode(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_xdg_decoration* wd = wl_container_of(listener, wd, request_mode);
  ApplyXdgDecorationMode(wd);
}

static void XdgDecoDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_xdg_decoration* wd = wl_container_of(listener, wd, destroy);
  SAFE_WL_LIST_REMOVE(&wd->request_mode.link);
  SAFE_WL_LIST_REMOVE(&wd->destroy.link);
  if (wd->win) {
    wd->win->xdg_decoration = NULL;
    wd->win->ssd_enabled = false;
    SyncWindowDecorationLayout(wd->win);
  }
  free(wd);
}

static void NewXdgDecoration(struct wl_listener* listener, void* data) {
  (void)listener;
  struct wlr_xdg_toplevel_decoration_v1* deco = data;
  uw_window_t* win = (deco->toplevel && deco->toplevel->base)
    ? (uw_window_t*)deco->toplevel->base->data : NULL;
  struct uw_xdg_decoration* wd = calloc(1, sizeof(*wd));
  wd->win = win;
  wd->deco = deco;
  if (win) {
    win->xdg_decoration = wd;
  }
  wd->request_mode.notify = XdgDecoRequestMode;
  wl_signal_add(&deco->events.request_mode, &wd->request_mode);
  wd->destroy.notify = XdgDecoDestroy;
  wl_signal_add(&deco->events.destroy, &wd->destroy);

  ApplyXdgDecorationMode(wd);
}

#ifdef WLR_HAS_XWAYLAND
static bool XwShouldDecorate(struct wlr_xwayland_surface const* xsurf) {
  return xsurf && !xsurf->override_redirect &&
         !(xsurf->decorations &
           (WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE | WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER));
}

static void XwSetDecorations(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, xw_set_decorations);
  win->ssd_enabled = XwShouldDecorate(win->xwayland_surface);
  SyncWindowDecorationLayout(win);
  if (win->mapped && win->comp->cbs.on_window_metadata_changed)
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
}

static void XwSurfaceMap(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, map);
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  if (!xsurf) return;
  win->mapped = true;
  win->pid = (int32_t)xsurf->pid;
  win->content_w = xsurf->width > 0 ? (int32_t)xsurf->width : 480;
  win->content_h = xsurf->height > 0 ? (int32_t)xsurf->height : 360;

  if (xsurf->override_redirect) {
    win->ssd_enabled = false;
    win->geo.x = xsurf->x;
    win->geo.y = xsurf->y;
    if (win->scene_tree)
      wlr_scene_node_set_position(&win->scene_tree->node, xsurf->x, xsurf->y);
    SyncWindowDecorationLayout(win);
    return;
  }

  free(win->cached_title);
  win->cached_title = strdup(xsurf->title ? xsurf->title : "X11 Application");
  free(win->cached_app_id);
  win->cached_app_id = strdup(xsurf->class ? xsurf->class : "xwayland-app");

  win->ssd_enabled = XwShouldDecorate(xsurf);
  SyncWindowDecorationLayout(win);
  AttachForeignHandle(win, win->cached_title, win->cached_app_id);
  if (win->comp->cbs.on_window_mapped)
    win->comp->cbs.on_window_mapped(win->comp->cbs.user_data, win);
  uw_window_activate(win, true);
}

static void XwSurfaceUnmap(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, unmap);
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  win->mapped = false;
  win->active = false;
  SyncWindowDecorationLayout(win);
  DetachForeignHandle(win);
  if (xsurf && !xsurf->override_redirect && win->comp->cbs.on_window_unmapped)
    win->comp->cbs.on_window_unmapped(win->comp->cbs.user_data, win);
}

static void XwSurfaceTreeDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, xw_surface_tree_destroy);
  SAFE_WL_LIST_REMOVE(&win->xw_surface_tree_destroy.link);
  wl_list_init(&win->xw_surface_tree_destroy.link);
  win->surface_tree = NULL;
}

static void XwAssociate(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, xw_associate);
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  if (!xsurf || !xsurf->surface) return;
  if (win->scene_tree) {
    win->surface_tree = wlr_scene_subsurface_tree_create(win->scene_tree, xsurf->surface);
    if (win->surface_tree) {
      win->xw_surface_tree_destroy.notify = XwSurfaceTreeDestroy;
      wl_signal_add(&win->surface_tree->node.events.destroy, &win->xw_surface_tree_destroy);
    }
    SyncWindowDecorationLayout(win);
  }
  win->map.notify = XwSurfaceMap;
  wl_signal_add(&xsurf->surface->events.map, &win->map);
  win->unmap.notify = XwSurfaceUnmap;
  wl_signal_add(&xsurf->surface->events.unmap, &win->unmap);
}

static void XwDissociate(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, xw_dissociate);
  SAFE_WL_LIST_REMOVE(&win->map.link);
  SAFE_WL_LIST_REMOVE(&win->unmap.link);
  wl_list_init(&win->map.link);
  wl_list_init(&win->unmap.link);
  if (win->surface_tree) {
    SAFE_WL_LIST_REMOVE(&win->xw_surface_tree_destroy.link);
    wl_list_init(&win->xw_surface_tree_destroy.link);
    wlr_scene_node_destroy(&win->surface_tree->node);
    win->surface_tree = NULL;
  }
}

static void XwRequestConfigure(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, xw_request_configure);
  struct wlr_xwayland_surface_configure_event* ev = data;
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  if (!xsurf) return;
  if (ev->width > 0 && ev->height > 0) {
    win->content_w = ev->width;
    win->content_h = ev->height;
  }
  if (xsurf->override_redirect) {
    win->geo.x = ev->x;
    win->geo.y = ev->y;
    if (win->scene_tree)
      wlr_scene_node_set_position(&win->scene_tree->node, ev->x, ev->y);
  }
  SyncWindowDecorationLayout(win);
  int32_t sx = win->geo.x + (HasActiveSsd(win) ? UW_SSD_BORDER_PX : 0);
  int32_t sy = win->geo.y + (HasActiveSsd(win) ? UW_SSD_TITLEBAR_H : 0);
  wlr_xwayland_surface_configure(xsurf, (int16_t)sx, (int16_t)sy, ev->width, ev->height);
  if (win->mapped && !xsurf->override_redirect && win->comp->cbs.on_window_metadata_changed)
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
}

static void XwRequestMove(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_move);
  if (win->comp->cbs.on_window_request_move)
    win->comp->cbs.on_window_request_move(win->comp->cbs.user_data, win);
}

static void XwRequestResize(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, request_resize);
  struct wlr_xwayland_resize_event* ev = data;
  if (win->comp->cbs.on_window_request_resize)
    win->comp->cbs.on_window_request_resize(win->comp->cbs.user_data, win, ev->edges);
}

static void XwRequestMinimize(struct wl_listener* listener, void* data) {
  uw_window_t* win = wl_container_of(listener, win, request_minimize);
  struct wlr_xwayland_minimize_event* ev = data;
  uw_window_set_minimized(win, ev->minimize);
}

static void XwRequestMaximize(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_maximize);
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  if (xsurf)
    uw_window_set_maximized(win, xsurf->maximized_horz || xsurf->maximized_vert);
}

static void XwRequestFullscreen(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, request_fullscreen);
  if (win->xwayland_surface)
    uw_window_set_fullscreen(win, win->xwayland_surface->fullscreen);
}

static void XwRequestActivate(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, xw_request_activate);
  uw_window_activate(win, true);
}

static void XwSetTitle(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, set_title);
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  if (!xsurf) return;
  free(win->cached_title);
  win->cached_title = strdup(xsurf->title ? xsurf->title : "X11 Application");
  if (win->foreign_handle)
    wlr_foreign_toplevel_handle_v1_set_title(win->foreign_handle, win->cached_title);
  if (win->mapped && !xsurf->override_redirect && win->comp->cbs.on_window_metadata_changed)
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
}

static void XwSetClass(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, set_app_id);
  struct wlr_xwayland_surface* xsurf = win->xwayland_surface;
  if (!xsurf) return;
  free(win->cached_app_id);
  win->cached_app_id = strdup(xsurf->class ? xsurf->class : "xwayland-app");
  if (win->foreign_handle)
    wlr_foreign_toplevel_handle_v1_set_app_id(win->foreign_handle, win->cached_app_id);
  if (win->mapped && !xsurf->override_redirect && win->comp->cbs.on_window_metadata_changed)
    win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, win);
}

static void XwDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  uw_window_t* win = wl_container_of(listener, win, destroy);
  bool notify_destroy = win->xwayland_surface && !win->xwayland_surface->override_redirect;
  DetachForeignHandle(win);
  if (notify_destroy && win->comp->cbs.on_window_destroyed)
    win->comp->cbs.on_window_destroyed(win->comp->cbs.user_data, win);

  SAFE_WL_LIST_REMOVE(&win->map.link);
  SAFE_WL_LIST_REMOVE(&win->unmap.link);
  SAFE_WL_LIST_REMOVE(&win->xw_associate.link);
  SAFE_WL_LIST_REMOVE(&win->xw_dissociate.link);
  SAFE_WL_LIST_REMOVE(&win->xw_surface_tree_destroy.link);
  SAFE_WL_LIST_REMOVE(&win->destroy.link);
  SAFE_WL_LIST_REMOVE(&win->xw_request_configure.link);
  SAFE_WL_LIST_REMOVE(&win->request_move.link);
  SAFE_WL_LIST_REMOVE(&win->request_resize.link);
  SAFE_WL_LIST_REMOVE(&win->request_minimize.link);
  SAFE_WL_LIST_REMOVE(&win->request_maximize.link);
  SAFE_WL_LIST_REMOVE(&win->request_fullscreen.link);
  SAFE_WL_LIST_REMOVE(&win->xw_request_activate.link);
  SAFE_WL_LIST_REMOVE(&win->set_title.link);
  SAFE_WL_LIST_REMOVE(&win->set_app_id.link);
  SAFE_WL_LIST_REMOVE(&win->xw_set_decorations.link);
  SAFE_WL_LIST_REMOVE(&win->link);
  if (win->scene_tree) wlr_scene_node_destroy(&win->scene_tree->node);
  free(win->cached_title);
  free(win->cached_app_id);
  free(win);
}

static void XwaylandReady(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_compositor* comp = wl_container_of(listener, comp, xwayland_ready);
  if (comp->xwayland && comp->seat)
    wlr_xwayland_set_seat(comp->xwayland, comp->seat);
}

static void NewXwaylandSurface(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_xwayland_surface);
  struct wlr_xwayland_surface* xsurf = data;

  uw_window_t* win = calloc(1, sizeof(*win));
  win->comp = comp;
  win->id = comp->next_window_id++;
  win->xwayland_surface = xsurf;
  win->is_xwayland = true;
  win->pid = (int32_t)xsurf->pid;
  win->ssd_enabled = XwShouldDecorate(xsurf);
  xsurf->data = win;

  InitWindowSceneChrome(win, comp);
  win->geo.x = xsurf->x > 0 ? xsurf->x : 66;
  win->geo.y = xsurf->y > 0 ? xsurf->y : 24;
  win->content_w = xsurf->width > 0 ? (int32_t)xsurf->width : 480;
  win->content_h = xsurf->height > 0 ? (int32_t)xsurf->height : 360;
  if (win->scene_tree)
    wlr_scene_node_set_position(&win->scene_tree->node, win->geo.x, win->geo.y);

  wl_list_init(&win->map.link);
  wl_list_init(&win->unmap.link);
  wl_list_init(&win->xw_surface_tree_destroy.link);
  wl_list_insert(&comp->windows, &win->link);

  win->xw_associate.notify = XwAssociate;
  wl_signal_add(&xsurf->events.associate, &win->xw_associate);
  win->xw_dissociate.notify = XwDissociate;
  wl_signal_add(&xsurf->events.dissociate, &win->xw_dissociate);
  win->destroy.notify = XwDestroy;
  wl_signal_add(&xsurf->events.destroy, &win->destroy);
  win->xw_request_configure.notify = XwRequestConfigure;
  wl_signal_add(&xsurf->events.request_configure, &win->xw_request_configure);
  win->request_move.notify = XwRequestMove;
  wl_signal_add(&xsurf->events.request_move, &win->request_move);
  win->request_resize.notify = XwRequestResize;
  wl_signal_add(&xsurf->events.request_resize, &win->request_resize);
  win->request_minimize.notify = XwRequestMinimize;
  wl_signal_add(&xsurf->events.request_minimize, &win->request_minimize);
  win->request_maximize.notify = XwRequestMaximize;
  wl_signal_add(&xsurf->events.request_maximize, &win->request_maximize);
  win->request_fullscreen.notify = XwRequestFullscreen;
  wl_signal_add(&xsurf->events.request_fullscreen, &win->request_fullscreen);
  win->xw_request_activate.notify = XwRequestActivate;
  wl_signal_add(&xsurf->events.request_activate, &win->xw_request_activate);
  win->set_title.notify = XwSetTitle;
  wl_signal_add(&xsurf->events.set_title, &win->set_title);
  win->set_app_id.notify = XwSetClass;
  wl_signal_add(&xsurf->events.set_class, &win->set_app_id);
  win->xw_set_decorations.notify = XwSetDecorations;
  wl_signal_add(&xsurf->events.set_decorations, &win->xw_set_decorations);
}
#endif

// ---------- Layer Shell ----------

static void LayerSurfaceCommit(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_layer_surface* ls = wl_container_of(listener, ls, commit);
  if (!ls->layer_surface->output) return;
  struct wlr_box full = {0, 0, ls->layer_surface->output->width, ls->layer_surface->output->height};
  struct wlr_box usable = full;
  if (ls->layer_surface->initial_commit || ls->layer_surface->current.committed) {
    wlr_scene_layer_surface_v1_configure(ls->scene_layer, &full, &usable);
  }
}

static void LayerSurfaceDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_layer_surface* ls = wl_container_of(listener, ls, destroy);
  SAFE_WL_LIST_REMOVE(&ls->commit.link);
  SAFE_WL_LIST_REMOVE(&ls->destroy.link);
  free(ls);
}

static void NewLayerSurface(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_layer_surface);
  struct wlr_layer_surface_v1* layer_surf = data;

  if (!layer_surf->output && !wl_list_empty(&comp->outputs)) {
    struct uw_output* first = wl_container_of(comp->outputs.next, first, link);
    layer_surf->output = first->wlr_output;
  }

  struct uw_layer_surface* ls = calloc(1, sizeof(*ls));
  ls->comp = comp;
  ls->layer_surface = layer_surf;
  ls->scene_layer = wlr_scene_layer_surface_v1_create(comp->layers[UW_LAYER_UNITY_SHELL], layer_surf);
  ls->commit.notify = LayerSurfaceCommit;
  wl_signal_add(&layer_surf->surface->events.commit, &ls->commit);
  ls->destroy.notify = LayerSurfaceDestroy;
  wl_signal_add(&layer_surf->events.destroy, &ls->destroy);
}

// ---------- ext-session-lock-v1 ----------

static void LockSurfaceDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_lock_surface* ls = wl_container_of(listener, ls, destroy);
  if (ls->scene_tree) wlr_scene_node_destroy(&ls->scene_tree->node);
  SAFE_WL_LIST_REMOVE(&ls->destroy.link);
  free(ls);
}

static void OnLockNewSurface(struct wl_listener* listener, void* data) {
  (void)listener;
  struct wlr_session_lock_surface_v1* lock_surf = data;
  struct uw_compositor* comp = lock_surf->output ? (struct uw_compositor*)lock_surf->output->data : NULL;
  if (!comp) return;

  struct uw_lock_surface* ls = calloc(1, sizeof(*ls));
  ls->comp = comp;
  ls->lock_surface = lock_surf;
  ls->scene_tree = wlr_scene_subsurface_tree_create(comp->layers[UW_LAYER_LOCKSCREEN], lock_surf->surface);
  ls->destroy.notify = LockSurfaceDestroy;
  wl_signal_add(&lock_surf->events.destroy, &ls->destroy);

  wlr_session_lock_surface_v1_configure(lock_surf, lock_surf->output->width, lock_surf->output->height);
  wlr_seat_keyboard_notify_enter(comp->seat, lock_surf->surface, NULL, 0, NULL);
}

static void OnLockUnlock(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_compositor* comp = wl_container_of(listener, comp, lock_unlock);
  comp->locked = false;
  comp->active_lock = NULL;
  wlr_scene_node_set_enabled(&comp->layers[UW_LAYER_LOCKSCREEN]->node, false);
  if (comp->cbs.on_lock_changed) {
    comp->cbs.on_lock_changed(comp->cbs.user_data, false);
  }
}

static void OnLockDestroy(struct wl_listener* listener, void* data) {
  (void)data;
  struct uw_compositor* comp = wl_container_of(listener, comp, lock_destroy);
  SAFE_WL_LIST_REMOVE(&comp->lock_new_surface.link);
  SAFE_WL_LIST_REMOVE(&comp->lock_unlock.link);
  SAFE_WL_LIST_REMOVE(&comp->lock_destroy.link);
  comp->active_lock = NULL;
  comp->locked = false;
  wlr_scene_node_set_enabled(&comp->layers[UW_LAYER_LOCKSCREEN]->node, false);
  if (comp->cbs.on_lock_changed) {
    comp->cbs.on_lock_changed(comp->cbs.user_data, false);
  }
}

static void NewSessionLock(struct wl_listener* listener, void* data) {
  struct uw_compositor* comp = wl_container_of(listener, comp, new_lock);
  struct wlr_session_lock_v1* lock = data;
  if (comp->active_lock) {
    wlr_session_lock_v1_destroy(lock);
    return;
  }

  comp->active_lock = lock;
  comp->locked = true;
  wlr_scene_node_set_enabled(&comp->layers[UW_LAYER_LOCKSCREEN]->node, true);
  wlr_seat_pointer_notify_clear_focus(comp->seat);
  wlr_seat_keyboard_notify_clear_focus(comp->seat);

  struct uw_output* out;
  wl_list_for_each(out, &comp->outputs, link) {
    out->wlr_output->data = comp;
  }

  comp->lock_new_surface.notify = OnLockNewSurface;
  wl_signal_add(&lock->events.new_surface, &comp->lock_new_surface);

  comp->lock_unlock.notify = OnLockUnlock;
  wl_signal_add(&lock->events.unlock, &comp->lock_unlock);
  comp->lock_destroy.notify = OnLockDestroy;
  wl_signal_add(&lock->events.destroy, &comp->lock_destroy);

  wlr_session_lock_v1_send_locked(lock);
  if (comp->cbs.on_lock_changed) {
    comp->cbs.on_lock_changed(comp->cbs.user_data, true);
  }
}

// ---------- Timers ----------

static int OnFrameTickTimer(void* data) {
  struct uw_compositor* comp = data;
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  long dt_ms = (now.tv_sec - comp->last_tick_ts.tv_sec) * 1000L +
               (now.tv_nsec - comp->last_tick_ts.tv_nsec) / 1000000L;
  comp->last_tick_ts = now;
  if (dt_ms < 1) dt_ms = 16;

  if (comp->cbs.on_frame_tick) {
    comp->cbs.on_frame_tick(comp->cbs.user_data, (uint32_t)dt_ms);
  }

  wl_event_source_timer_update(comp->tick_timer, 16);
  return 0;
}

static int OnSmokeExitTimer(void* data) {
  struct uw_compositor* comp = data;
  uw_compositor_stop(comp);
  return 0;
}

// ---------- Public Bridge API ----------

uw_compositor_t* uw_compositor_create(uw_callbacks_t const* cbs) {
  wlr_log_init(WLR_INFO, NULL);

  uw_compositor_t* comp = calloc(1, sizeof(*comp));
  if (cbs) comp->cbs = *cbs;
  comp->next_window_id = 1;
  wl_list_init(&comp->outputs);
  wl_list_init(&comp->keyboards);
  wl_list_init(&comp->windows);

  comp->wl_display = wl_display_create();
  if (!comp->wl_display) {
    free(comp);
    return NULL;
  }
  comp->event_loop = wl_display_get_event_loop(comp->wl_display);

  comp->backend = wlr_backend_autocreate(comp->event_loop, NULL);
  if (!comp->backend) {
    uw_compositor_destroy(comp);
    return NULL;
  }

  comp->renderer = wlr_renderer_autocreate(comp->backend);
  if (!comp->renderer) {
    uw_compositor_destroy(comp);
    return NULL;
  }
  wlr_renderer_init_wl_display(comp->renderer, comp->wl_display);
  if (wlr_renderer_get_texture_formats(comp->renderer, WLR_BUFFER_CAP_DMABUF)) {
    wlr_linux_dmabuf_v1_create_with_renderer(comp->wl_display, 4, comp->renderer);
  }

  comp->allocator = wlr_allocator_autocreate(comp->backend, comp->renderer);
  if (!comp->allocator) {
    uw_compositor_destroy(comp);
    return NULL;
  }

  comp->wlr_compositor = wlr_compositor_create(comp->wl_display, 5, comp->renderer);
  wlr_subcompositor_create(comp->wl_display);
  wlr_data_device_manager_create(comp->wl_display);

  comp->output_layout = wlr_output_layout_create(comp->wl_display);
  comp->scene = wlr_scene_create();
  comp->scene_layout = wlr_scene_attach_output_layout(comp->scene, comp->output_layout);

  // Ordered layers matching TECHNICAL_SPEC.md §2.3
  for (int i = 0; i < 6; ++i) {
    comp->layers[i] = wlr_scene_tree_create(&comp->scene->tree);
  }
  wlr_scene_node_set_enabled(&comp->layers[UW_LAYER_LOCKSCREEN]->node, false);

  comp->xdg_shell = wlr_xdg_shell_create(comp->wl_display, 6);
  comp->xdg_decoration_mgr = wlr_xdg_decoration_manager_v1_create(comp->wl_display);
  comp->layer_shell = wlr_layer_shell_v1_create(comp->wl_display, 4);
  comp->foreign_toplevel_mgr = wlr_foreign_toplevel_manager_v1_create(comp->wl_display);
  comp->session_lock_mgr = wlr_session_lock_manager_v1_create(comp->wl_display);
  wlr_screencopy_manager_v1_create(comp->wl_display);
  wlr_xdg_output_manager_v1_create(comp->wl_display, comp->output_layout);
  wlr_viewporter_create(comp->wl_display);
  wlr_fractional_scale_manager_v1_create(comp->wl_display, 1);
  wlr_primary_selection_v1_device_manager_create(comp->wl_display);
  wlr_data_control_manager_v1_create(comp->wl_display);
  comp->virtual_pointer_mgr = wlr_virtual_pointer_manager_v1_create(comp->wl_display);
  comp->virtual_keyboard_mgr = wlr_virtual_keyboard_manager_v1_create(comp->wl_display);
  comp->seat = wlr_seat_create(comp->wl_display, "seat0");

  comp->cursor = wlr_cursor_create();
  wlr_cursor_attach_output_layout(comp->cursor, comp->output_layout);
  char const* xc_theme = getenv("XCURSOR_THEME");
  if (xc_theme && !*xc_theme) xc_theme = NULL;
  uint32_t xc_size = 24;
  char const* xc_sz = getenv("XCURSOR_SIZE");
  if (xc_sz) {
    int parsed = atoi(xc_sz);
    if (parsed >= 16 && parsed <= 48) xc_size = (uint32_t)parsed;
  }
  comp->cursor_mgr = wlr_xcursor_manager_create(xc_theme, xc_size);
  comp->cursor_shape_mgr = wlr_cursor_shape_manager_v1_create(comp->wl_display, 1);
  wl_list_init(&comp->cursor_shape_request.link);
  if (comp->cursor_shape_mgr) {
    comp->cursor_shape_request.notify = CursorShapeRequest;
    wl_signal_add(&comp->cursor_shape_mgr->events.request_set_shape, &comp->cursor_shape_request);
  }

  comp->new_output.notify = NewOutput;
  wl_signal_add(&comp->backend->events.new_output, &comp->new_output);
  comp->new_input.notify = NewInput;
  wl_signal_add(&comp->backend->events.new_input, &comp->new_input);
  if (comp->virtual_pointer_mgr) {
    comp->new_virtual_pointer.notify = NewVirtualPointer;
    wl_signal_add(&comp->virtual_pointer_mgr->events.new_virtual_pointer, &comp->new_virtual_pointer);
  }
  if (comp->virtual_keyboard_mgr) {
    comp->new_virtual_keyboard.notify = NewVirtualKeyboard;
    wl_signal_add(&comp->virtual_keyboard_mgr->events.new_virtual_keyboard, &comp->new_virtual_keyboard);
  }
  comp->new_xdg_toplevel.notify = NewXdgToplevel;
  wl_signal_add(&comp->xdg_shell->events.new_toplevel, &comp->new_xdg_toplevel);
  comp->new_xdg_popup.notify = NewXdgPopup;
  wl_signal_add(&comp->xdg_shell->events.new_popup, &comp->new_xdg_popup);
  comp->new_xdg_decoration.notify = NewXdgDecoration;
  wl_signal_add(&comp->xdg_decoration_mgr->events.new_toplevel_decoration, &comp->new_xdg_decoration);
  comp->new_layer_surface.notify = NewLayerSurface;
  wl_signal_add(&comp->layer_shell->events.new_surface, &comp->new_layer_surface);
  comp->new_lock.notify = NewSessionLock;
  wl_signal_add(&comp->session_lock_mgr->events.new_lock, &comp->new_lock);

#ifdef WLR_HAS_XWAYLAND
  if (access("/usr/bin/Xwayland", X_OK) == 0 && !getenv("UNITY7_DISABLE_XWAYLAND")) {
    comp->xwayland = wlr_xwayland_create(comp->wl_display, comp->wlr_compositor, false);
    if (comp->xwayland) {
      comp->xwayland_ready.notify = XwaylandReady;
      wl_signal_add(&comp->xwayland->events.ready, &comp->xwayland_ready);
      comp->new_xwayland_surface.notify = NewXwaylandSurface;
      wl_signal_add(&comp->xwayland->events.new_surface, &comp->new_xwayland_surface);
      wlr_xwayland_set_seat(comp->xwayland, comp->seat);
    }
  }
#endif

  comp->cursor_motion.notify = CursorMotion;
  wl_signal_add(&comp->cursor->events.motion, &comp->cursor_motion);
  comp->cursor_motion_absolute.notify = CursorMotionAbsolute;
  wl_signal_add(&comp->cursor->events.motion_absolute, &comp->cursor_motion_absolute);
  comp->cursor_button.notify = CursorButton;
  wl_signal_add(&comp->cursor->events.button, &comp->cursor_button);
  comp->cursor_axis.notify = CursorAxis;
  wl_signal_add(&comp->cursor->events.axis, &comp->cursor_axis);
  comp->cursor_frame.notify = CursorFrame;
  wl_signal_add(&comp->cursor->events.frame, &comp->cursor_frame);
  comp->request_set_cursor.notify = SeatRequestSetCursor;
  wl_signal_add(&comp->seat->events.request_set_cursor, &comp->request_set_cursor);
  comp->request_set_selection.notify = SeatRequestSetSelection;
  wl_signal_add(&comp->seat->events.request_set_selection, &comp->request_set_selection);
  comp->request_set_primary_selection.notify = SeatRequestSetPrimarySelection;
  wl_signal_add(&comp->seat->events.request_set_primary_selection, &comp->request_set_primary_selection);

  clock_gettime(CLOCK_MONOTONIC, &comp->last_tick_ts);
  comp->tick_timer = wl_event_loop_add_timer(comp->event_loop, OnFrameTickTimer, comp);
  wl_event_source_timer_update(comp->tick_timer, 16);

  return comp;
}

bool uw_compositor_start(uw_compositor_t* comp) {
  if (!comp) return false;
  comp->socket_name = wl_display_add_socket_auto(comp->wl_display);
  if (!comp->socket_name) return false;
  if (!wlr_backend_start(comp->backend)) return false;
  return true;
}

int uw_compositor_run(uw_compositor_t* comp, int smoke_exit_ms) {
  if (!comp) return -1;
  if (smoke_exit_ms > 0) {
    comp->smoke_timer = wl_event_loop_add_timer(comp->event_loop, OnSmokeExitTimer, comp);
    wl_event_source_timer_update(comp->smoke_timer, smoke_exit_ms);
  }
  wl_display_run(comp->wl_display);
  return 0;
}

void uw_compositor_stop(uw_compositor_t* comp) {
  if (comp && comp->wl_display)
    wl_display_terminate(comp->wl_display);
}

void uw_compositor_destroy(uw_compositor_t* comp) {
  if (!comp) return;
  if (comp->tick_timer) wl_event_source_remove(comp->tick_timer);
  if (comp->smoke_timer) wl_event_source_remove(comp->smoke_timer);

  if (comp->wl_display) wl_display_destroy_clients(comp->wl_display);

#ifdef WLR_HAS_XWAYLAND
  if (comp->xwayland) {
    SAFE_WL_LIST_REMOVE(&comp->xwayland_ready.link);
    SAFE_WL_LIST_REMOVE(&comp->new_xwayland_surface.link);
    wlr_xwayland_destroy(comp->xwayland);
    comp->xwayland = NULL;
  }
#endif

  SAFE_WL_LIST_REMOVE(&comp->new_output.link);
  SAFE_WL_LIST_REMOVE(&comp->new_input.link);
  SAFE_WL_LIST_REMOVE(&comp->new_virtual_pointer.link);
  SAFE_WL_LIST_REMOVE(&comp->new_virtual_keyboard.link);
  SAFE_WL_LIST_REMOVE(&comp->new_xdg_toplevel.link);
  SAFE_WL_LIST_REMOVE(&comp->new_xdg_popup.link);
  SAFE_WL_LIST_REMOVE(&comp->new_xdg_decoration.link);
  SAFE_WL_LIST_REMOVE(&comp->new_layer_surface.link);
  SAFE_WL_LIST_REMOVE(&comp->new_lock.link);
  SAFE_WL_LIST_REMOVE(&comp->cursor_motion.link);
  SAFE_WL_LIST_REMOVE(&comp->cursor_motion_absolute.link);
  SAFE_WL_LIST_REMOVE(&comp->cursor_button.link);
  SAFE_WL_LIST_REMOVE(&comp->cursor_axis.link);
  SAFE_WL_LIST_REMOVE(&comp->cursor_frame.link);
  SAFE_WL_LIST_REMOVE(&comp->request_set_cursor.link);
  SAFE_WL_LIST_REMOVE(&comp->cursor_shape_request.link);
  SAFE_WL_LIST_REMOVE(&comp->request_set_selection.link);
  SAFE_WL_LIST_REMOVE(&comp->request_set_primary_selection.link);

  if (comp->cursor_mgr) wlr_xcursor_manager_destroy(comp->cursor_mgr);
  if (comp->cursor) wlr_cursor_destroy(comp->cursor);
  if (comp->allocator) wlr_allocator_destroy(comp->allocator);
  if (comp->renderer) wlr_renderer_destroy(comp->renderer);
  if (comp->backend) wlr_backend_destroy(comp->backend);
  if (comp->wl_display) wl_display_destroy(comp->wl_display);
  free(comp);
}

char const* uw_compositor_get_socket(uw_compositor_t* comp) {
  return comp ? comp->socket_name : NULL;
}

char const* uw_compositor_get_xwayland_display(uw_compositor_t* comp) {
#ifdef WLR_HAS_XWAYLAND
  if (comp && comp->xwayland) return comp->xwayland->display_name;
#endif
  (void)comp;
  return NULL;
}

uint32_t uw_compositor_get_keyboard_modifiers(uw_compositor_t* comp) {
  return comp ? comp->current_mods : 0;
}

uw_window_t* uw_compositor_window_at(uw_compositor_t* comp, double lx, double ly) {
  if (!comp || !comp->scene) return NULL;
  double sx = 0, sy = 0;
  struct wlr_scene_node* node = wlr_scene_node_at(&comp->scene->tree.node, lx, ly, &sx, &sy);
  return SceneNodeFindWindow(comp, node);
}

int uw_compositor_get_output_count(uw_compositor_t* comp) {
  if (!comp) return 0;
  return wl_list_length(&comp->outputs);
}

uw_box_t uw_compositor_get_primary_output_box(uw_compositor_t* comp) {
  uw_box_t box = {0, 0, 1280, 800};
  if (!comp || wl_list_empty(&comp->outputs)) return box;
  struct uw_output* first = wl_container_of(comp->outputs.next, first, link);
  int w = 0, h = 0;
  wlr_output_effective_resolution(first->wlr_output, &w, &h);
  box.width = w > 0 ? w : 1280;
  box.height = h > 0 ? h : 800;
  return box;
}

bool uw_compositor_is_locked(uw_compositor_t* comp) {
  return comp ? comp->locked : false;
}

void uw_compositor_get_egl_handles(uw_compositor_t* comp, void** egl_display, void** egl_context) {
  if (egl_display) *egl_display = NULL;
  if (egl_context) *egl_context = NULL;
  if (!comp || !comp->renderer) return;
  if (wlr_renderer_is_gles2(comp->renderer)) {
    struct wlr_egl* egl = wlr_gles2_renderer_get_egl(comp->renderer);
    if (egl) {
      if (egl_display) *egl_display = (void*)wlr_egl_get_display(egl);
      if (egl_context) *egl_context = (void*)wlr_egl_get_context(egl);
    }
  }
}

uint64_t uw_window_id(uw_window_t* win) { return win ? win->id : 0; }
int32_t uw_window_pid(uw_window_t* win) { return win ? win->pid : 0; }

char const* uw_window_title(uw_window_t* win) {
  if (!win) return "";
  if (win->xdg_toplevel && win->xdg_toplevel->title)
    return win->xdg_toplevel->title;
#ifdef WLR_HAS_XWAYLAND
  if (win->cached_title) return win->cached_title;
  if (win->xwayland_surface && win->xwayland_surface->title)
    return win->xwayland_surface->title;
#endif
  return "";
}

char const* uw_window_app_id(uw_window_t* win) {
  if (!win) return "";
  if (win->xdg_toplevel && win->xdg_toplevel->app_id)
    return win->xdg_toplevel->app_id;
#ifdef WLR_HAS_XWAYLAND
  if (win->cached_app_id) return win->cached_app_id;
  if (win->xwayland_surface && win->xwayland_surface->class)
    return win->xwayland_surface->class;
#endif
  return "";
}

uw_box_t uw_window_geometry(uw_window_t* win) {
  uw_box_t empty = {0, 0, 0, 0};
  return win ? win->geo : empty;
}

void uw_window_set_geometry(uw_window_t* win, uw_box_t box) {
  if (!win) return;
  bool active_ssd = HasActiveSsd(win);
  int32_t cw = box.width;
  int32_t ch = box.height;
  if (active_ssd && box.width > 0 && box.height > 0) {
    cw = box.width - 2 * UW_SSD_BORDER_PX;
    ch = box.height - UW_SSD_TITLEBAR_H - UW_SSD_BORDER_PX;
    if (cw < 120) cw = 120;
    if (ch < 80) ch = 80;
  }
  win->geo.x = box.x;
  win->geo.y = box.y;
  bool defer_xdg_size = (win->xdg_toplevel && win->mapped && win->content_w > 0 && win->content_h > 0);
  if (!defer_xdg_size) {
    if (cw > 0) win->content_w = cw;
    if (ch > 0) win->content_h = ch;
  }
  if (win->scene_tree)
    wlr_scene_node_set_position(&win->scene_tree->node, box.x, box.y);
  SyncWindowDecorationLayout(win);
  if (win->xdg_toplevel && cw > 0 && ch > 0)
    if ((win->xdg_toplevel) && (win->xdg_toplevel)->base && (win->xdg_toplevel)->base->initialized) wlr_xdg_toplevel_set_size((win->xdg_toplevel), cw, ch);
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface && cw > 0 && ch > 0) {
    int32_t sx = box.x + (active_ssd ? UW_SSD_BORDER_PX : 0);
    int32_t sy = box.y + (active_ssd ? UW_SSD_TITLEBAR_H : 0);
    wlr_xwayland_surface_configure(win->xwayland_surface,
                                   (int16_t)sx, (int16_t)sy,
                                   (uint16_t)cw, (uint16_t)ch);
  }
#endif
}

void uw_window_move(uw_window_t* win, int32_t x, int32_t y) {
  if (!win) return;
  win->geo.x = x;
  win->geo.y = y;
  if (win->scene_tree)
    wlr_scene_node_set_position(&win->scene_tree->node, x, y);
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface && win->content_w > 0 && win->content_h > 0) {
    bool active_ssd = HasActiveSsd(win);
    int32_t sx = x + (active_ssd ? UW_SSD_BORDER_PX : 0);
    int32_t sy = y + (active_ssd ? UW_SSD_TITLEBAR_H : 0);
    wlr_xwayland_surface_configure(win->xwayland_surface,
                                   (int16_t)sx, (int16_t)sy,
                                   (uint16_t)win->content_w, (uint16_t)win->content_h);
  }
#endif
}

void uw_window_activate(uw_window_t* win, bool focus_keyboard) {
  if (!win || !win->mapped || !win->comp) return;
  if (win->comp->locked) return;

  uw_window_t* other;
  wl_list_for_each(other, &win->comp->windows, link) {
    if (other != win && other->active) {
      other->active = false;
      if (other->xdg_toplevel)
        if ((other->xdg_toplevel) && (other->xdg_toplevel)->base && (other->xdg_toplevel)->base->initialized) wlr_xdg_toplevel_set_activated((other->xdg_toplevel), false);
#ifdef WLR_HAS_XWAYLAND
      if (other->xwayland_surface)
        wlr_xwayland_surface_activate(other->xwayland_surface, false);
#endif
      SyncForeignState(other);
      if (win->comp->cbs.on_window_metadata_changed)
        win->comp->cbs.on_window_metadata_changed(win->comp->cbs.user_data, other);
    }
  }

  win->active = true;
  if (win->minimized) {
    win->minimized = false;
    uw_window_set_visible(win, true);
  }
  uw_window_raise(win);

  struct wlr_surface* focus_surf = NULL;
  if (win->xdg_toplevel) {
    if ((win->xdg_toplevel) && (win->xdg_toplevel)->base && (win->xdg_toplevel)->base->initialized) wlr_xdg_toplevel_set_activated((win->xdg_toplevel), true);
    if (win->xdg_toplevel->base) focus_surf = win->xdg_toplevel->base->surface;
  }
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface) {
    wlr_xwayland_surface_activate(win->xwayland_surface, true);
    focus_surf = win->xwayland_surface->surface;
  }
#endif
  if (focus_keyboard && win->comp->seat && focus_surf) {
    struct wlr_keyboard* kb = wlr_seat_get_keyboard(win->comp->seat);
    if (kb) {
      wlr_seat_keyboard_notify_enter(win->comp->seat, focus_surf,
                                     kb->keycodes, kb->num_keycodes, &kb->modifiers);
    } else {
      wlr_seat_keyboard_notify_enter(win->comp->seat, focus_surf, NULL, 0, NULL);
    }
  }

  SyncForeignState(win);
  if (win->comp->cbs.on_window_focused) {
    win->comp->cbs.on_window_focused(win->comp->cbs.user_data, win);
  }
}

void uw_window_raise(uw_window_t* win) {
  if (win && win->scene_tree)
    wlr_scene_node_raise_to_top(&win->scene_tree->node);
#ifdef WLR_HAS_XWAYLAND
  if (win && win->xwayland_surface)
    wlr_xwayland_surface_restack(win->xwayland_surface, NULL, XCB_STACK_MODE_ABOVE);
#endif
}

void uw_window_lower(uw_window_t* win) {
  if (win && win->scene_tree)
    wlr_scene_node_lower_to_bottom(&win->scene_tree->node);
#ifdef WLR_HAS_XWAYLAND
  if (win && win->xwayland_surface)
    wlr_xwayland_surface_restack(win->xwayland_surface, NULL, XCB_STACK_MODE_BELOW);
#endif
}

void uw_window_set_maximized(uw_window_t* win, bool maximized) {
  if (!win) return;
  win->maximized = maximized;
  if (win->xdg_toplevel)
    if ((win->xdg_toplevel) && (win->xdg_toplevel)->base && (win->xdg_toplevel)->base->initialized) wlr_xdg_toplevel_set_maximized((win->xdg_toplevel), maximized);
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface)
    wlr_xwayland_surface_set_maximized(win->xwayland_surface, maximized, maximized);
#endif
  SyncWindowDecorationLayout(win);
  SyncForeignState(win);
  if (win->comp->cbs.on_window_state_changed)
    win->comp->cbs.on_window_state_changed(win->comp->cbs.user_data, win);
}

void uw_window_set_minimized(uw_window_t* win, bool minimized) {
  if (!win) return;
  win->minimized = minimized;
  uw_window_set_visible(win, !minimized);
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface)
    wlr_xwayland_surface_set_minimized(win->xwayland_surface, minimized);
#endif
  SyncForeignState(win);
  if (win->comp->cbs.on_window_state_changed)
    win->comp->cbs.on_window_state_changed(win->comp->cbs.user_data, win);
}

void uw_window_set_fullscreen(uw_window_t* win, bool fullscreen) {
  if (!win) return;
  win->fullscreen = fullscreen;
  if (win->scene_tree) {
    wlr_scene_node_reparent(&win->scene_tree->node,
                            win->comp->layers[fullscreen ? UW_LAYER_FULLSCREEN : UW_LAYER_NORMAL_WINDOWS]);
  }
  if (win->xdg_toplevel)
    if ((win->xdg_toplevel) && (win->xdg_toplevel)->base && (win->xdg_toplevel)->base->initialized) wlr_xdg_toplevel_set_fullscreen((win->xdg_toplevel), fullscreen);
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface)
    wlr_xwayland_surface_set_fullscreen(win->xwayland_surface, fullscreen);
#endif
  SyncWindowDecorationLayout(win);
  SyncForeignState(win);
  if (win->comp->cbs.on_window_state_changed)
    win->comp->cbs.on_window_state_changed(win->comp->cbs.user_data, win);
}

void uw_window_set_tiled(uw_window_t* win, uint32_t edges) {
  if (win && win->xdg_toplevel)
    if ((win->xdg_toplevel) && (win->xdg_toplevel)->base && (win->xdg_toplevel)->base->initialized) wlr_xdg_toplevel_set_tiled((win->xdg_toplevel), edges);
}

void uw_window_close(uw_window_t* win) {
  if (!win) return;
  if (win->xdg_toplevel)
    wlr_xdg_toplevel_send_close(win->xdg_toplevel);
#ifdef WLR_HAS_XWAYLAND
  if (win->xwayland_surface)
    wlr_xwayland_surface_close(win->xwayland_surface);
#endif
}

bool uw_window_is_maximized(uw_window_t* win) { return win ? win->maximized : false; }
bool uw_window_is_minimized(uw_window_t* win) { return win ? win->minimized : false; }
bool uw_window_is_fullscreen(uw_window_t* win) { return win ? win->fullscreen : false; }
bool uw_window_is_mapped(uw_window_t* win) { return win ? win->mapped : false; }
bool uw_window_is_active(uw_window_t* win) { return win ? win->active : false; }
bool uw_window_has_ssd(uw_window_t* win) { return HasActiveSsd(win); }
bool uw_window_is_xwayland(uw_window_t* win) { return win ? win->is_xwayland : false; }

void uw_window_get_ssd_extents(uw_window_t* win, int32_t* titlebar_h, int32_t* border_px) {
  bool active_ssd = HasActiveSsd(win);
  if (titlebar_h) *titlebar_h = active_ssd ? UW_SSD_TITLEBAR_H : 0;
  if (border_px) *border_px = active_ssd ? UW_SSD_BORDER_PX : 0;
}

void uw_window_set_border_color(uw_window_t* win, float r, float g, float b, float a) {
  if (!win) return;
  float rgba[4] = {r * a, g * a, b * a, a};
  for (int i = 0; i < 4; ++i) {
    if (win->border_rects[i])
      wlr_scene_rect_set_color(win->border_rects[i], rgba);
  }
}

void uw_window_set_visible(uw_window_t* win, bool visible) {
  if (win && win->scene_tree)
    wlr_scene_node_set_enabled(&win->scene_tree->node, visible);
}

void uw_window_set_scene_position(uw_window_t* win, int32_t x, int32_t y) {
  if (win && win->scene_tree)
    wlr_scene_node_set_position(&win->scene_tree->node, x, y);
}

struct scale_iter_ctx {
  int32_t dst_w;
  int32_t dst_h;
  int32_t orig_w;
  int32_t orig_h;
};

static void ScaleBufferIter(struct wlr_scene_buffer* buffer, int sx, int sy, void* data) {
  (void)sx;
  (void)sy;
  struct scale_iter_ctx* ctx = data;
  if (ctx->dst_w > 0 && ctx->dst_h > 0) {
    wlr_scene_buffer_set_dest_size(buffer, ctx->dst_w, ctx->dst_h);
  } else {
    wlr_scene_buffer_set_dest_size(buffer, 0, 0);
  }
}

void uw_window_set_scene_scale_box(uw_window_t* win, int32_t x, int32_t y, int32_t dst_w, int32_t dst_h) {
  if (!win || !win->scene_tree) return;
  win->in_scale_mode = true;
  SyncWindowDecorationLayout(win);
  wlr_scene_node_set_position(&win->scene_tree->node, x, y);
  if (win->surface_tree) {
    struct scale_iter_ctx ctx = {dst_w, dst_h, win->content_w, win->content_h};
    wlr_scene_node_for_each_buffer(&win->surface_tree->node, ScaleBufferIter, &ctx);
  }
}

void uw_window_restore_scene_box(uw_window_t* win) {
  if (!win || !win->scene_tree) return;
  win->in_scale_mode = false;
  SyncWindowDecorationLayout(win);
  wlr_scene_node_set_position(&win->scene_tree->node, win->geo.x, win->geo.y);
  if (win->surface_tree) {
    struct scale_iter_ctx ctx = {0, 0, win->content_w, win->content_h};
    wlr_scene_node_for_each_buffer(&win->surface_tree->node, ScaleBufferIter, &ctx);
  }
}

void uw_window_set_workspace(uw_window_t* win, int workspace_x, int workspace_y) {
  if (!win) return;
  win->ws_x = workspace_x;
  win->ws_y = workspace_y;
}

void uw_window_get_workspace(uw_window_t* win, int* workspace_x, int* workspace_y) {
  if (!win) return;
  if (workspace_x) *workspace_x = win->ws_x;
  if (workspace_y) *workspace_y = win->ws_y;
}

uw_scene_rect_t* uw_scene_rect_new(uw_compositor_t* comp, uw_layer_id_t layer,
                                   int32_t x, int32_t y, int32_t w, int32_t h,
                                   float r, float g, float b, float a) {
  if (!comp) return NULL;
  struct wlr_scene_tree* parent = GetLayerTree(comp, layer);
  float color[4] = {r * a, g * a, b * a, a};
  struct wlr_scene_rect* sr = wlr_scene_rect_create(parent, w > 0 ? w : 1, h > 0 ? h : 1, color);
  if (!sr) return NULL;
  wlr_scene_node_set_position(&sr->node, x, y);
  uw_scene_rect_t* handle = calloc(1, sizeof(*handle));
  handle->rect = sr;
  return handle;
}

void uw_scene_rect_update(uw_scene_rect_t* rect, int32_t x, int32_t y,
                          int32_t w, int32_t h, float r, float g, float b, float a) {
  if (!rect || !rect->rect) return;
  float color[4] = {r * a, g * a, b * a, a};
  wlr_scene_node_set_position(&rect->rect->node, x, y);
  wlr_scene_rect_set_size(rect->rect, w > 0 ? w : 1, h > 0 ? h : 1);
  wlr_scene_rect_set_color(rect->rect, color);
}

void uw_scene_rect_set_enabled(uw_scene_rect_t* rect, bool enabled) {
  if (rect && rect->rect)
    wlr_scene_node_set_enabled(&rect->rect->node, enabled);
}

void uw_scene_rect_free(uw_scene_rect_t* rect) {
  if (!rect) return;
  if (rect->rect) wlr_scene_node_destroy(&rect->rect->node);
  free(rect);
}

static void PixelBufDestroy(struct wlr_buffer* wbuf) {
  struct uw_pixel_buffer* pb = wl_container_of(wbuf, pb, base);
  free(pb->pixels);
  free(pb);
}

static bool PixelBufBeginDataAccess(struct wlr_buffer* wbuf, uint32_t flags,
                                    void** data, uint32_t* format, size_t* stride) {
  if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE)
    return false;
  struct uw_pixel_buffer* pb = wl_container_of(wbuf, pb, base);
  *data = pb->pixels;
  *format = DRM_FORMAT_ARGB8888;
  *stride = pb->stride;
  return true;
}

static void PixelBufEndDataAccess(struct wlr_buffer* wbuf) {
  (void)wbuf;
}

static const struct wlr_buffer_impl kPixelBufImpl = {
  .destroy = PixelBufDestroy,
  .begin_data_ptr_access = PixelBufBeginDataAccess,
  .end_data_ptr_access = PixelBufEndDataAccess,
};

uw_scene_buffer_t* uw_scene_buffer_new(uw_compositor_t* comp, uw_layer_id_t layer) {
  if (!comp) return NULL;
  struct wlr_scene_tree* parent = GetLayerTree(comp, layer);
  struct wlr_scene_buffer* sb = wlr_scene_buffer_create(parent, NULL);
  if (!sb) return NULL;
  uw_scene_buffer_t* handle = calloc(1, sizeof(*handle));
  handle->sbuf = sb;
  return handle;
}

static struct uw_pixel_buffer* AllocPixelBuffer(int32_t w, int32_t h, int32_t stride,
                                                void const* argb32_pixels) {
  struct uw_pixel_buffer* pb = calloc(1, sizeof(*pb));
  pb->stride = (size_t)stride;
  size_t total = (size_t)stride * (size_t)h;
  pb->pixels = malloc(total);
  memcpy(pb->pixels, argb32_pixels, total);
  wlr_buffer_init(&pb->base, &kPixelBufImpl, w, h);
  return pb;
}

void uw_window_set_titlebar_pixels(uw_window_t* win, int32_t x, int32_t y,
                                   int32_t w, int32_t h, int32_t stride,
                                   void const* argb32_pixels) {
  if (!win || !win->titlebar_buf || w <= 0 || h <= 0 || !argb32_pixels) return;
  struct uw_pixel_buffer* pb = AllocPixelBuffer(w, h, stride, argb32_pixels);
  wlr_scene_node_set_position(&win->titlebar_buf->node, x, y);
  wlr_scene_buffer_set_buffer(win->titlebar_buf, &pb->base);
  wlr_buffer_drop(&pb->base);
  wlr_scene_node_set_enabled(&win->titlebar_buf->node, HasActiveSsd(win));
}

void uw_scene_buffer_set_pixels(uw_scene_buffer_t* buf, int32_t x, int32_t y,
                                int32_t w, int32_t h, int32_t stride,
                                void const* argb32_pixels) {
  if (!buf || !buf->sbuf || w <= 0 || h <= 0 || !argb32_pixels) return;
  struct uw_pixel_buffer* pb = AllocPixelBuffer(w, h, stride, argb32_pixels);

  wlr_scene_node_set_position(&buf->sbuf->node, x, y);
  wlr_scene_buffer_set_buffer(buf->sbuf, &pb->base);
  wlr_buffer_drop(&pb->base);
}

void uw_scene_buffer_set_position(uw_scene_buffer_t* buf, int32_t x, int32_t y) {
  if (buf && buf->sbuf)
    wlr_scene_node_set_position(&buf->sbuf->node, x, y);
}

void uw_scene_buffer_set_opacity(uw_scene_buffer_t* buf, float opacity) {
  if (buf && buf->sbuf)
    wlr_scene_buffer_set_opacity(buf->sbuf, opacity);
}

void uw_scene_buffer_set_enabled(uw_scene_buffer_t* buf, bool enabled) {
  if (buf && buf->sbuf)
    wlr_scene_node_set_enabled(&buf->sbuf->node, enabled);
}

void uw_scene_buffer_raise_to_top(uw_scene_buffer_t* buf) {
  if (buf && buf->sbuf)
    wlr_scene_node_raise_to_top(&buf->sbuf->node);
}

void uw_scene_buffer_free(uw_scene_buffer_t* buf) {
  if (!buf) return;
  if (buf->sbuf) wlr_scene_node_destroy(&buf->sbuf->node);
  free(buf);
}

void uw_compositor_set_internal_locked(uw_compositor_t* comp, bool locked) {
  if (!comp) return;
  comp->locked = locked;
  wlr_scene_node_set_enabled(&comp->layers[UW_LAYER_LOCKSCREEN]->node, locked);
  if (locked) {
    wlr_seat_pointer_notify_clear_focus(comp->seat);
    wlr_seat_keyboard_notify_clear_focus(comp->seat);
  }
  if (comp->cbs.on_lock_changed) {
    comp->cbs.on_lock_changed(comp->cbs.user_data, locked);
  }
}

void uw_clear_keyboard_focus(uw_compositor_t* comp) {
  if (comp && comp->seat)
    wlr_seat_keyboard_notify_clear_focus(comp->seat);
}

void uw_set_cursor_name(uw_compositor_t* comp, char const* name) {
  if (!comp || !comp->cursor || !comp->cursor_mgr) return;
  char const* target = name ? name : "default";
  comp->override_cursor = (strcmp(target, "default") != 0);
  wlr_cursor_set_xcursor(comp->cursor, comp->cursor_mgr, target);
}

void uw_compositor_request_redraw(uw_compositor_t* comp) {
  if (!comp) return;
  struct uw_output* out;
  wl_list_for_each(out, &comp->outputs, link) {
    wlr_output_schedule_frame(out->wlr_output);
  }
}

void uw_compositor_request_capture(uw_compositor_t* comp, uint8_t* dst_argb32, int max_bytes) {
  if (!comp || !dst_argb32 || max_bytes <= 0) return;
  comp->capture_buf = dst_argb32;
  comp->capture_max_bytes = max_bytes;
  comp->capture_pending = true;
  comp->capture_ready = false;
  uw_compositor_request_redraw(comp);
}

bool uw_compositor_take_captured_frame(uw_compositor_t* comp, int* out_w, int* out_h) {
  if (!comp || !comp->capture_ready) return false;
  if (out_w) *out_w = comp->capture_w;
  if (out_h) *out_h = comp->capture_h;
  comp->capture_ready = false;
  return true;
}
