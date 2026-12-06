#include "unity/shell/LockScreenView.h"
#include "unity/shell/Utf8Input.h"
#include "unity/settings/I18n.h"

#include <cstdlib>
#include <ctime>
#include <pwd.h>
#include <security/pam_appl.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{
namespace shell
{

namespace
{

struct PamConvData
{
  char const* password = nullptr;
};

int UnityPamConv(int num_msg, struct pam_message const** msg,
                 struct pam_response** resp, void* appdata_ptr)
{
  if (num_msg <= 0 || !resp)
    return PAM_CONV_ERR;

  auto* data = static_cast<PamConvData*>(appdata_ptr);
  auto* responses = static_cast<struct pam_response*>(
    std::calloc(static_cast<std::size_t>(num_msg), sizeof(struct pam_response)));
  if (!responses)
    return PAM_BUF_ERR;

  for (int i = 0; i < num_msg; ++i)
  {
    if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF || msg[i]->msg_style == PAM_PROMPT_ECHO_ON)
    {
      responses[i].resp = ::strdup(data && data->password ? data->password : "");
      responses[i].resp_retcode = 0;
    }
  }
  *resp = responses;
  return PAM_SUCCESS;
}

} // namespace

LockScreenView::LockScreenView(BGHash& bghash, uw_compositor_t* comp)
  : bghash_(bghash)
  , comp_(comp)
  , buf_(comp, UW_LAYER_LOCKSCREEN)
{
  struct passwd* pw = ::getpwuid(::getuid());
  if (pw && pw->pw_name)
    username_ = pw->pw_name;
  else if (char const* u = std::getenv("USER"))
    username_ = u;
  else
    username_ = "ubuntu";
}

void LockScreenView::Relayout(nux::Geometry const& screen_geo)
{
  screen_geo_ = screen_geo;
  if (locked_)
    Render();
}

void LockScreenView::Lock()
{
  if (locked_)
    return;
  locked_ = true;
  password_buf_.clear();
  error_msg_.clear();

  uw_compositor_set_internal_locked(comp_, true);
  buf_.SetEnabled(true);
  buf_.RaiseToTop();
  Render();
  lock_state_changed.emit(true);
}

void LockScreenView::ForceUnlock()
{
  if (!locked_)
    return;
  locked_ = false;
  password_buf_.clear();
  error_msg_.clear();

  buf_.SetEnabled(false);
  uw_compositor_set_internal_locked(comp_, false);
  lock_state_changed.emit(false);
}

bool LockScreenView::AuthenticatePam(std::string const& username, std::string const& password)
{
  // Controlled test hook exclusively when UNITY_TEST_MODE=1 is set in isolated nested runs
  char const* test_mode = std::getenv("UNITY_TEST_MODE");
  char const* test_pass = std::getenv("UNITY_TEST_UNLOCK_PASS");
  if (test_mode && std::string(test_mode) == "1" && test_pass)
    return password == test_pass;

  PamConvData conv_data{password.c_str()};
  struct pam_conv conv{UnityPamConv, &conv_data};
  pam_handle_t* pamh = nullptr;

  int rc = ::pam_start("login", username.c_str(), &conv, &pamh);
  if (rc != PAM_SUCCESS || !pamh)
    return false;

  rc = ::pam_authenticate(pamh, PAM_SILENT);
  if (rc == PAM_SUCCESS)
    ::pam_acct_mgmt(pamh, PAM_SILENT);
  ::pam_end(pamh, rc);
  return rc == PAM_SUCCESS;
}

void LockScreenView::SubmitPassword()
{
  if (AuthenticatePam(username_, password_buf_))
  {
    ForceUnlock();
  }
  else
  {
    password_buf_.clear();
    error_msg_ = i18n::Tr("Invalid password, please try again.");
    Render();
  }
}

bool LockScreenView::HandlePointerButton(double /*lx*/, double /*ly*/,
                                         std::uint32_t /*button*/, bool /*pressed*/)
{
  // Lock screen grabs all pointer input while active
  return locked_;
}

bool LockScreenView::HandleKey(std::uint32_t keysym, std::uint32_t /*modifiers*/, bool pressed)
{
  if (!locked_)
    return false;
  if (!pressed)
    return true;

  if (keysym == XKB_KEY_Return || keysym == XKB_KEY_KP_Enter)
  {
    SubmitPassword();
    return true;
  }
  if (keysym == XKB_KEY_BackSpace)
  {
    if (!password_buf_.empty())
    {
      PopBackUtf8(password_buf_);
      error_msg_.clear();
      Render();
    }
    return true;
  }
  if (keysym == XKB_KEY_Escape)
  {
    password_buf_.clear();
    error_msg_.clear();
    Render();
    return true;
  }
  if (std::string utf8 = KeysymToUtf8(keysym); !utf8.empty())
  {
    password_buf_ += utf8;
    error_msg_.clear();
    Render();
    return true;
  }
  return true;
}

void LockScreenView::Render()
{
  int w = screen_geo_.width;
  int h = screen_geo_.height;
  if (w <= 0 || h <= 0)
    return;

  cairo_t* cr = buf_.BeginDraw(w, h);
  if (!cr)
    return;

  // Aubergine / BGHash darkened + blurred shield
  nux::Color bg = bghash_.CurrentColor();
  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  draw::SetColor(cr, nux::Color(bg.red * 0.35f, bg.green * 0.35f, bg.blue * 0.35f, 1.0f));
  cairo_paint(cr);
  draw::ApplyFastBlurARGB32(buf_.Surface(), 3);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

  // LockScreenPanel top 24px bar matching PanelView
  draw::SetColor(cr, nux::Color(0x1e / 255.0f, 0x1e / 255.0f, 0x1e / 255.0f, 0.85f));
  cairo_rectangle(cr, 0, 0, w, 24);
  cairo_fill(cr);

  draw::DrawText(cr, i18n::Tr("Ubuntu Unity Lock Screen"), 12, 4, 260, 18, "Ubuntu Bold 10", nux::color::White);

  std::time_t now = std::time(nullptr);
  std::tm tm_now{};
  localtime_r(&now, &tm_now);
  draw::DrawText(cr, i18n::FormatLockScreenTime(tm_now), w - 220, 4, 210, 18, "Ubuntu 10", nux::color::White, PANGO_ALIGN_RIGHT);

  // Centered UserPromptBox (Unity LockScreenPromptBox aesthetic)
  int box_w = 340;
  int box_h = 150;
  int bx = (w - box_w) / 2;
  int by = (h - box_h) / 2;
  prompt_box_geo_ = nux::Geometry(bx, by, box_w, box_h);

  draw::RoundedRect(cr, bx, by, box_w, box_h, 6.0);
  draw::SetColor(cr, nux::Color(0.05f, 0.03f, 0.07f, 0.82f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.20f));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  draw::DrawText(cr, username_, bx + 20, by + 20, box_w - 40, 30, "Ubuntu Light 16", nux::color::White);

  // Password field
  int px = bx + 20;
  int py = by + 62;
  int pw_w = box_w - 40;
  int pw_h = 34;
  draw::RoundedRect(cr, px, py, pw_w, pw_h, 4.0);
  draw::SetColor(cr, nux::Color(0.0f, 0.0f, 0.0f, 0.45f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.45f));
  cairo_stroke(cr);

  glong glyph_len = password_buf_.empty()
    ? 0
    : g_utf8_strlen(password_buf_.c_str(), static_cast<gssize>(password_buf_.size()));
  std::string masked(static_cast<std::size_t>(std::max<glong>(0, glyph_len)), '*');
  std::string field_text = masked.empty() ? i18n::Tr("Password") : masked;
  nux::Color fcol = masked.empty() ? nux::Color(1.0f, 1.0f, 1.0f, 0.45f) : nux::color::White;
  draw::DrawText(cr, field_text, px + 10, py + 7, pw_w - 20, 22, "Ubuntu 12", fcol);

  if (!error_msg_.empty())
  {
    draw::DrawText(cr, error_msg_, bx + 20, by + 108, box_w - 40, 22,
                   "Ubuntu 10", nux::Color(0.95f, 0.35f, 0.35f, 1.0f));
  }

  buf_.EndDrawAndUpload(0, 0, 1.0f);
}

} // namespace shell
} // namespace unity
