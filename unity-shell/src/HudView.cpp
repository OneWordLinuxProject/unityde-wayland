#include "unity/shell/HudView.h"
#include "unity/shell/Utf8Input.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <cctype>
#include <sstream>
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

HudView::HudView(BGHash& bghash, uw_compositor_t* comp)
  : bghash_(bghash)
  , buf_(comp, UW_LAYER_UNITY_SHELL)
  , anim_(kFadeDurationMs)
{
  anim_.SetEasingCurve(
    nux::animation::EasingCurve(nux::animation::EasingCurve::Type::InQuad));
  anim_.updated.connect([this](float const& v) {
    anim_progress_ = v;
    if (visible_)
      Render();
    else
      buf_.SetOpacity(anim_progress_);
  });
  anim_.finished.connect([this]() {
    if (!visible_ && anim_progress_ <= 0.01f)
      buf_.SetEnabled(false);
  });
}

void HudView::Relayout(nux::Geometry const& screen_geo, int launcher_width, int panel_height)
{
  screen_geo_ = screen_geo;
  launcher_w_ = launcher_width;
  panel_h_ = panel_height;

  int max_w = std::max(320, screen_geo_.width - launcher_w_);
  int max_h = std::max(200, screen_geo_.height - panel_h_);
  int w = std::min(kDefaultWidth, max_w);
  // Preserve 960x276 HUD proportion when narrower screen
  int h = std::min(max_h, std::max(kDefaultHeight, (w * kDefaultHeight) / kDefaultWidth));
  if (w == kDefaultWidth)
    h = std::min(max_h, kDefaultHeight);

  hud_geo_ = nux::Geometry(launcher_w_, panel_h_, w, h);
  if (visible_)
    Render();
}

void HudView::Show(std::string const& active_app_id, std::string const& active_app_name)
{
  active_app_id_ = active_app_id;
  active_app_name_ = active_app_name.empty() ? i18n::Tr("Desktop") : active_app_name;
  query_.clear();
  selected_idx_ = 0;
  visible_ = true;

  PopulateMenuTreeForApp(active_app_id_, active_app_name_);
  RebuildMatches();

  buf_.SetEnabled(true);
  buf_.RaiseToTop();
  Render();

  anim_.Stop();
  anim_.SetStartValue(anim_progress_).SetFinishValue(1.0f).Start();
  visibility_changed.emit(true);
}

void HudView::Hide()
{
  if (!visible_)
    return;
  visible_ = false;
  query_.clear();

  anim_.Stop();
  anim_.SetStartValue(anim_progress_).SetFinishValue(0.0f).Start();
  if (anim_progress_ <= 0.01f)
    buf_.SetEnabled(false);
  visibility_changed.emit(false);
}

void HudView::Toggle(std::string const& active_app_id, std::string const& active_app_name)
{
  if (visible_)
    Hide();
  else
    Show(active_app_id, active_app_name);
}

void HudView::SetQuery(std::string const& q)
{
  query_ = q;
  selected_idx_ = 0;
  RebuildMatches();
  if (visible_)
    Render();
}

int HudView::ComputeFuzzyScore(std::string const& query, std::string const& candidate)
{
  if (query.empty())
    return 100;

  std::string q = ToLower(query);
  std::string c = ToLower(candidate);

  // Direct substring match yields strong base score
  std::size_t sub_pos = c.find(q);
  if (sub_pos != std::string::npos)
  {
    int boundary_bonus = (sub_pos == 0 || c[sub_pos - 1] == ' ' || c[sub_pos - 1] == '>') ? 500 : 200;
    return 1000 + boundary_bonus - static_cast<int>(sub_pos * 2);
  }

  // Multi-token + ordered subsequence matching matching Unity HUD behavior
  std::istringstream iss(q);
  std::string token;
  int total_score = 0;
  while (iss >> token)
  {
    std::size_t pos = c.find(token);
    if (pos != std::string::npos)
    {
      total_score += 400 - static_cast<int>(pos);
      continue;
    }
    std::size_t qi = 0;
    int consec = 0;
    for (std::size_t ci = 0; ci < c.size() && qi < token.size(); ++ci)
    {
      if (c[ci] == token[qi])
      {
        ++qi;
        ++consec;
        total_score += 20 + consec * 15;
      }
      else
      {
        consec = 0;
      }
    }
    if (qi < token.size())
      return 0;
  }
  return total_score;
}

void HudView::PopulateMenuTreeForApp(std::string const& app_id, std::string const& /*app_name*/)
{
  menu_tree_.clear();

  // Prefer live com.canonical.AppMenu.Registrar dbusmenu commands if registered
  if (appmenu_ && active_window_id_ != 0 && appmenu_->HasMenuForWindow(active_window_id_))
  {
    auto cmds = appmenu_->GetFlattenedCommands(active_window_id_);
    for (auto const& c : cmds)
    {
      HudMenuEntry e;
      e.command_path = c.command_path;
      e.action_id = "dbusmenu:" + std::to_string(c.item_id);
      e.app_id = app_id;
      e.window_id = active_window_id_;
      e.dbusmenu_item_id = c.item_id;
      menu_tree_.push_back(std::move(e));
    }
    if (!menu_tree_.empty())
      return;
  }

  auto add = [this, &app_id](char const* path_msgid, std::string const& action) {
    HudMenuEntry e;
    e.command_path = i18n::Tr(path_msgid);
    e.action_id = action;
    e.app_id = app_id;
    menu_tree_.push_back(std::move(e));
  };

  add("File > New Window", "app.new-window");
  add("File > New Tab", "win.new-tab");
  add("File > Open File...", "win.open");
  add("File > Save", "win.save");
  add("File > Save As...", "win.save-as");
  add("File > Close Window", "win.close");
  add("Edit > Undo", "win.undo");
  add("Edit > Redo", "win.redo");
  add("Edit > Cut", "win.cut");
  add("Edit > Copy", "win.copy");
  add("Edit > Paste", "win.paste");
  add("Edit > Preferences", "app.preferences");
  add("View > Zoom In", "win.zoom-in");
  add("View > Zoom Out", "win.zoom-out");
  add("View > Fullscreen", "win.fullscreen");
  add("Window > Maximize", "wm.maximize");
  add("Window > Minimize", "wm.minimize");
  add("Help > About", "app.about");
}

void HudView::RebuildMatches()
{
  results_.clear();
  std::string q_low = ToLower(query_);

  for (auto item : menu_tree_)
  {
    int score = ComputeFuzzyScore(query_, item.command_path);
    if (score > 0)
    {
      item.score = score;
      if (!q_low.empty())
      {
        std::string c_low = ToLower(item.command_path);
        std::size_t pos = c_low.find(q_low);
        if (pos != std::string::npos)
          item.match_highlights.emplace_back(pos, q_low.size());
      }
      results_.push_back(std::move(item));
    }
  }

  std::sort(results_.begin(), results_.end(),
            [](HudMenuEntry const& a, HudMenuEntry const& b) {
              return a.score > b.score;
            });

  if (results_.size() > static_cast<std::size_t>(kMaxResults))
    results_.resize(static_cast<std::size_t>(kMaxResults));

  if (selected_idx_ >= static_cast<int>(results_.size()))
    selected_idx_ = std::max(0, static_cast<int>(results_.size()) - 1);
}

void HudView::ExecuteSelected()
{
  if (results_.empty() || selected_idx_ >= static_cast<int>(results_.size()))
    return;
  auto const& sel = results_[selected_idx_];
  if (appmenu_ && sel.dbusmenu_item_id != 0 && sel.window_id != 0)
    appmenu_->ActivateItem(sel.window_id, sel.dbusmenu_item_id);
  std::string const action = sel.action_id + ":" + sel.command_path;
  command_executed.emit(action);
  Hide();
}

bool HudView::HandlePointerMotion(double lx, double ly)
{
  if (!visible_)
    return false;
  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  if (!hud_geo_.IsInside(pt))
    return false;

  for (std::size_t i = 0; i < results_.size(); ++i)
  {
    if (results_[i].hit_rect.IsInside(pt))
    {
      if (selected_idx_ != static_cast<int>(i))
      {
        selected_idx_ = static_cast<int>(i);
        Render();
      }
      return true;
    }
  }
  return true;
}

bool HudView::HandlePointerButton(double lx, double ly, std::uint32_t /*button*/, bool pressed)
{
  if (!visible_)
    return false;
  nux::Point pt(static_cast<int>(lx), static_cast<int>(ly));
  if (!hud_geo_.IsInside(pt))
  {
    if (pressed)
      Hide();
    return true;
  }

  if (!pressed)
    return true;

  for (std::size_t i = 0; i < results_.size(); ++i)
  {
    if (results_[i].hit_rect.IsInside(pt))
    {
      selected_idx_ = static_cast<int>(i);
      ExecuteSelected();
      return true;
    }
  }
  return true;
}

bool HudView::HandleKey(std::uint32_t keysym, std::uint32_t /*modifiers*/, bool pressed)
{
  if (!visible_ || !pressed)
    return visible_;

  if (keysym == XKB_KEY_Escape)
  {
    Hide();
    return true;
  }
  if (keysym == XKB_KEY_Return || keysym == XKB_KEY_KP_Enter)
  {
    ExecuteSelected();
    return true;
  }
  if (keysym == XKB_KEY_Up && selected_idx_ > 0)
  {
    --selected_idx_;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_Down && selected_idx_ + 1 < static_cast<int>(results_.size()))
  {
    ++selected_idx_;
    Render();
    return true;
  }
  if (keysym == XKB_KEY_BackSpace)
  {
    if (!query_.empty())
    {
      PopBackUtf8(query_);
      SetQuery(query_);
    }
    return true;
  }
  if (std::string utf8 = KeysymToUtf8(keysym); !utf8.empty())
  {
    query_ += utf8;
    SetQuery(query_);
    return true;
  }

  return true;
}

void HudView::Render()
{
  int w = hud_geo_.width;
  int h = hud_geo_.height;
  if (w <= 0 || h <= 0)
    return;

  cairo_t* cr = buf_.BeginDraw(w, h);
  if (!cr)
    return;

  constexpr int kBorderPad = 9;
  int cw = std::max(100, w - kBorderPad);

  draw::DrawDashHudGlassChrome(cr, buf_.Surface(), w, h,
                               screen_geo_.width, screen_geo_.height,
                               hud_geo_.x, hud_geo_.y,
                               bghash_.CurrentColor(), 3);

  // Search box (HudView padding T:11, L:11)
  int sx = 11;
  int sy = 11;
  int sw = cw - 22;
  int sh = 42;
  draw::RoundedRect(cr, sx, sy, sw, sh, 4.0);
  draw::SetColor(cr, nux::Color(0.0f, 0.0f, 0.0f, 0.35f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.28f));
  cairo_stroke(cr);

  draw::DrawThemedIcon(cr, active_app_id_.empty() ? "launcher_bfb.png" : active_app_id_,
                       sx + 8, sy + 7, 28, bghash_.CurrentColor());

  std::string prompt;
  if (query_.empty())
  {
    prompt = i18n::IsTurkish()
      ? (std::string(i18n::Tr("Type a command...")) + " (" + active_app_name_ + ")")
      : ("Type your command for " + active_app_name_ + "...");
  }
  else
  {
    prompt = query_ + "|";
  }
  nux::Color pcol = query_.empty() ? nux::Color(1.0f, 1.0f, 1.0f, 0.55f) : nux::color::White;
  draw::DrawText(cr, prompt, sx + 44, sy + 10, sw - 56, 24, "Ubuntu 14", pcol);

  // Top-6 HUD results (33px row height inside content_h)
  int ry = sy + sh + 8;
  int row_h = 33;
  for (std::size_t i = 0; i < results_.size(); ++i)
  {
    int y = ry + static_cast<int>(i) * row_h;
    results_[i].hit_rect = nux::Geometry(hud_geo_.x + 11, hud_geo_.y + y, cw - 22, row_h - 2);

    bool sel = (static_cast<int>(i) == selected_idx_);
    if (sel)
    {
      draw::RoundedRect(cr, 11, y, cw - 22, row_h - 2, 3.0);
      draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.20f));
      cairo_fill(cr);
    }

    draw::DrawText(cr, results_[i].command_path, 24, y + 6, cw - 120, 22,
                   sel ? "Ubuntu Bold 12" : "Ubuntu 12",
                   sel ? nux::color::White : nux::Color(1.0f, 1.0f, 1.0f, 0.85f));
  }

  buf_.EndDrawAndUpload(hud_geo_.x, hud_geo_.y, anim_progress_);
}

} // namespace shell
} // namespace unity
