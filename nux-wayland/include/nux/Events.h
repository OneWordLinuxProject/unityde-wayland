#pragma once

#include <cstdint>
#include <string>
#include <xkbcommon/xkbcommon.h>

namespace nux
{

inline constexpr int NUX_MOUSEWHEEL_DELTA = 120;

enum EventType
{
  NUX_NO_EVENT = 0,
  NUX_MOUSE_PRESSED,
  NUX_MOUSE_RELEASED,
  NUX_MOUSE_MOVE,
  NUX_MOUSE_WHEEL,
  NUX_KEYDOWN,
  NUX_KEYUP,
  NUX_TOUCH_DOWN,
  NUX_TOUCH_UP,
  NUX_TOUCH_MOTION,
  NUX_WINDOW_ENTER,
  NUX_WINDOW_LEAVE,
  NUX_WINDOW_RESIZE,
  NUX_WINDOW_CLOSE
};

enum KeyModifier : std::uint32_t
{
  NUX_MOD_NONE  = 0,
  NUX_MOD_SHIFT = 1u << 0,
  NUX_MOD_CTRL  = 1u << 1,
  NUX_MOD_ALT   = 1u << 2,
  NUX_MOD_SUPER = 1u << 3,
  NUX_MOD_CAPS  = 1u << 4,
};

enum MouseButton : std::uint32_t
{
  MOUSE_BUTTON_INVALID = 0,
  MOUSE_BUTTON1 = 1, // Left
  MOUSE_BUTTON2 = 2, // Middle
  MOUSE_BUTTON3 = 3, // Right
  MOUSE_BUTTON4 = 4,
  MOUSE_BUTTON5 = 5,
};

struct Event
{
  EventType type = NUX_NO_EVENT;
  int x = 0;
  int y = 0;
  int dx = 0;
  int dy = 0;
  int width = 0;
  int height = 0;
  int wheel_delta = 0;
  std::uint32_t button = MOUSE_BUTTON_INVALID;
  std::uint32_t mouse_buttons_state = 0;
  std::uint32_t modifiers = NUX_MOD_NONE;
  std::uint32_t keycode = 0;
  xkb_keysym_t keysym = XKB_KEY_NoSymbol;
  std::string text;
  std::int32_t touch_id = -1;
  std::uint32_t timestamp_ms = 0;

  void Reset()
  {
    type = NUX_NO_EVENT;
    dx = 0;
    dy = 0;
    wheel_delta = 0;
    button = MOUSE_BUTTON_INVALID;
    keycode = 0;
    keysym = XKB_KEY_NoSymbol;
    text.clear();
    touch_id = -1;
  }
};

} // namespace nux
