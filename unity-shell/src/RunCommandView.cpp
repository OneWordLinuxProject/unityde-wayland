#include "unity/shell/RunCommandView.h"
#include "unity/shell/Utf8Input.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glib.h>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace unity
{
namespace shell
{

namespace
{

std::string ToLower(std::string s)
{
  for (char& c : s)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

} // namespace

RunCommandView::RunCommandView(BGHash& bghash, uw_compositor_t* comp)
  : bghash_(bghash)
  , buf_(comp, UW_LAYER_UNITY_SHELL)
{
  history_ = {
    "ptyxis",
    "nautilus",
    "unity-control-center",
    "gnome-calculator",
    "xterm",
    "xeyes",
  };
}

void RunCommandView::Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height)
{
  screen_geo_ = screen_geo;
  launcher_w_ = launcher_width;
  panel_h_ = panel_height;

  int avail_w = std::max(360, screen_geo_.width - launcher_w_ - 40);
  int avail_h = std::max(220, screen_geo_.height - panel_h_ - 40);
  int w = std::min(640, avail_w);
  int h = std::min(256, avail_h);
  int x = launcher_w_ + (screen_geo_.width - launcher_w_ - w) / 2;
  int y = panel_h_ + std::max(24, (screen_geo_.height - panel_h_ - h) / 4);
  dialog_geo_ = nux::Geometry(x, y, w, h);

  if (visible_)
    Render();
}

void RunCommandView::Show()
{
  visible_ = true;
  command_.clear();
  selected_idx_ = 0;
  Relayout(screen_geo_, launcher_w_, panel_h_);
  RebuildSuggestions();
  buf_.SetEnabled(true);
  buf_.RaiseToTop();
  Render();
  visibility_changed.emit(true);
}

void RunCommandView::Hide()
{
  if (!visible_)
    return;
  visible_ = false;
  command_.clear();
  buf_.SetEnabled(false);
  visibility_changed.emit(false);
}

void RunCommandView::Toggle()
{
  if (visible_)
    Hide();
  else
    Show();
}

void RunCommandView::SetCommand(std::string const& cmd)
{
  command_ = cmd;
  selected_idx_ = 0;
  RebuildSuggestions();
  if (visible_)
    Render();
}

void RunCommandView::RebuildSuggestions()
{
  filtered_.clear();
  std::string q = ToLower(command_);
  for (auto const& h : history_)
  {
    if (q.empty() || ToLower(h).find(q) != std::string::npos)
    {
      filtered_.push_back(h);
      if (filtered_.size() >= 4)
        break;
    }
  }
}

void RunCommandView::ExecuteCurrent(std::string const& cmd)
{
  std::string target = cmd;
  if (target.empty() && selected_idx_ >= 0 && selected_idx_ < static_cast<int>(filtered_.size()))
    target = filtered_[selected_idx_];

  if (target.empty())
  {
    Hide();
    return;
  }

  history_.erase(std::remove(history_.begin(), history_.end(), target), history_.end());
  history_.insert(history_.begin(), target);

  GError* err = nullptr;
  g_spawn_command_line_async(target.c_str(), &err);
  if (err)
    g_error_free(err);

  command_launched.emit(target);
  Hide();
}

void RunCommandView::Render()
{
  if (!visible_ || dialog_geo_.width <= 0 || dialog_geo_.height <= 0)
    return;

  cairo_t* cr = buf_.BeginDraw(dialog_geo_.width, dialog_geo_.height);
  if (!cr)
    return;

  int w = dialog_geo_.width;
  int h = dialog_geo_.height;
  draw::DrawDashHudGlassChrome(cr, buf_.Surface(), w, h,
                               screen_geo_.width, screen_geo_.height,
                               dialog_geo_.x, dialog_geo_.y,
                               bghash_.CurrentColor(), 3);

  draw::DrawText(cr, i18n::Tr("Run a command"), 22, 14, w - 44, 22,
                 "Ubuntu 10", nux::Color(0.85f, 0.85f, 0.85f, 0.9f),
                 PANGO_ALIGN_LEFT, true);

  // Command entry field
  draw::RoundedRect(cr, 20, 40, w - 40, 44, 5.0);
  cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.36);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 0.78);
  cairo_set_line_width(cr, 1.2);
  cairo_stroke(cr);

  draw::DrawSymbolicIcon(cr, "system-run-symbolic", 30, 50, 24, nux::Color(0.95f, 0.95f, 0.95f, 0.9f));
  std::string display = command_.empty() ? i18n::Tr("Type a command...") : (command_ + "|");
  nux::Color txt_col = command_.empty() ? nux::Color(0.65f, 0.65f, 0.65f, 0.8f)
                                        : nux::color::White;
  draw::DrawText(cr, display, 64, 51, w - 104, 24, "Ubuntu 13", txt_col, PANGO_ALIGN_LEFT, true);

  item_rects_.clear();
  int cy = 98;
  for (int i = 0; i < static_cast<int>(filtered_.size()); ++i)
  {
    nux::Geometry r(dialog_geo_.x + 20, dialog_geo_.y + cy, w - 40, 34);
    item_rects_.push_back(r);

    if (i == selected_idx_)
    {
      draw::RoundedRect(cr, 20, cy, w - 40, 34, 4.0);
      cairo_set_source_rgba(cr, 0.867, 0.282, 0.078, 0.38);
      cairo_fill_preserve(cr);
      cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.25);
      cairo_set_line_width(cr, 1.0);
      cairo_stroke(cr);
    }

    draw::DrawSymbolicIcon(cr, "utilities-terminal-symbolic", 30, cy + 8, 18,
                           nux::Color(0.92f, 0.92f, 0.92f, 0.85f));
    draw::DrawText(cr, filtered_[i], 58, cy + 7, w - 92, 20,
                   "Ubuntu 11", nux::color::White, PANGO_ALIGN_LEFT, true);
    cy += 36;
  }

  buf_.EndDrawAndUpload(dialog_geo_.x, dialog_geo_.y, 1.0f);
  buf_.RaiseToTop();
}

bool RunCommandView::HandlePointerMotion(double lx, double ly)
{
  if (!visible_)
    return false;
  int ix = static_cast<int>(std::lround(lx));
  int iy = static_cast<int>(std::lround(ly));
  for (int i = 0; i < static_cast<int>(item_rects_.size()); ++i)
  {
    if (item_rects_[i].IsInside(nux::Point(ix, iy)) && i != selected_idx_)
    {
      selected_idx_ = i;
      Render();
      break;
    }
  }
  return dialog_geo_.IsInside(nux::Point(ix, iy));
}

bool RunCommandView::HandlePointerButton(double lx, double ly, std::uint32_t button, bool pressed)
{
  if (!visible_)
    return false;
  int ix = static_cast<int>(std::lround(lx));
  int iy = static_cast<int>(std::lround(ly));
  if (!pressed)
    return dialog_geo_.IsInside(nux::Point(ix, iy));

  if (!dialog_geo_.IsInside(nux::Point(ix, iy)))
  {
    Hide();
    return true;
  }

  if (button == 272)
  {
    for (int i = 0; i < static_cast<int>(item_rects_.size()); ++i)
    {
      if (item_rects_[i].IsInside(nux::Point(ix, iy)))
      {
        ExecuteCurrent(filtered_[i]);
        return true;
      }
    }
  }
  return true;
}

bool RunCommandView::HandleKey(std::uint32_t keysym, std::uint32_t, bool pressed)
{
  if (!visible_)
    return false;
  if (!pressed)
    return true;

  if (keysym == XKB_KEY_Escape)
  {
    Hide();
    return true;
  }
  if (keysym == XKB_KEY_Return || keysym == XKB_KEY_KP_Enter)
  {
    ExecuteCurrent(command_);
    return true;
  }
  if (keysym == XKB_KEY_BackSpace)
  {
    if (!command_.empty())
    {
      PopBackUtf8(command_);
      RebuildSuggestions();
      Render();
    }
    return true;
  }
  if (keysym == XKB_KEY_Up)
  {
    if (!filtered_.empty())
      selected_idx_ = selected_idx_ <= 0 ? static_cast<int>(filtered_.size()) - 1 : selected_idx_ - 1;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Down)
  {
    if (!filtered_.empty())
      selected_idx_ = (selected_idx_ + 1) % static_cast<int>(filtered_.size());
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Tab)
  {
    if (!filtered_.empty() && selected_idx_ >= 0 && selected_idx_ < static_cast<int>(filtered_.size()))
    {
      command_ = filtered_[selected_idx_];
      Render();
    }
    return true;
  }

  if (std::string utf8 = KeysymToUtf8(keysym); !utf8.empty())
  {
    command_ += utf8;
    selected_idx_ = 0;
    RebuildSuggestions();
    Render();
    return true;
  }
  return true;
}

} // namespace shell
} // namespace unity
