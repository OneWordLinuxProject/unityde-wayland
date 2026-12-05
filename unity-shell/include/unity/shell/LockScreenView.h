#pragma once

#include <string>

#include "nux/Geometry.h"
#include "nux/Signal.h"
#include "unity/shell/BGHash.h"
#include "unity/shell/CairoSurfaceBuffer.h"

namespace unity
{
namespace shell
{

// Unity 7.4.5 lockscreen/ (LockScreenBaseShield + LockScreenPanel + PAM auth) over UW_LAYER_LOCKSCREEN
class LockScreenView
{
public:
  LockScreenView(BGHash& bghash, uw_compositor_t* comp);
  ~LockScreenView() = default;

  void Relayout(nux::Geometry const& screen_geo);
  void Lock();
  void ForceUnlock();
  bool IsLocked() const { return locked_; }

  bool HandleKey(std::uint32_t keysym, std::uint32_t modifiers, bool pressed);
  bool HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed);

  static bool AuthenticatePam(std::string const& username, std::string const& password);

  nux::Signal<bool> lock_state_changed;

private:
  void SubmitPassword();
  void Render();

  BGHash& bghash_;
  uw_compositor_t* comp_;
  CairoSurfaceBuffer buf_;
  nux::Geometry screen_geo_{0, 0, 1280, 800};

  bool locked_ = false;
  std::string username_;
  std::string password_buf_;
  std::string error_msg_;
  nux::Geometry prompt_box_geo_;
};

} // namespace shell
} // namespace unity
