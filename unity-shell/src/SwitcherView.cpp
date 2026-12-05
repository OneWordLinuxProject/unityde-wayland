#include "unity/shell/SwitcherView.h"

#include <algorithm>

namespace unity
{
namespace shell
{

SwitcherView::SwitcherView(WaylandWindowManager& wm, BamfClient& bamf,
                           BGHash& bghash, uw_compositor_t* comp)
  : wm_(wm)
  , bamf_(bamf)
  , bghash_(bghash)
  , buf_(comp, UW_LAYER_UNITY_SHELL)
  , anim_(kAnimLengthMs)
{
  anim_.SetEasingCurve(
    nux::animation::EasingCurve(nux::animation::EasingCurve::Type::OutQuad));
  anim_.updated.connect([this](float const& v) {
    opacity_ = v;
    if (visible_)
      Render();
    else
      buf_.SetOpacity(opacity_);
  });
  anim_.finished.connect([this]() {
    if (!visible_ && opacity_ <= 0.01f)
      buf_.SetEnabled(false);
  });
}

void SwitcherView::Relayout(nux::Geometry const& screen_geo)
{
  screen_geo_ = screen_geo;
  if (visible_)
    Render();
}

void SwitcherView::Initiate(bool forward, bool all_workspaces)
{
  items_.clear();
  auto wins = wm_.GetWindowsInStackingOrder();
  auto apps = bamf_.GetLauncherApps();

  for (auto it = wins.rbegin(); it != wins.rend(); ++it)
  {
    Window wid = *it;
    if (!wm_.IsWindowMapped(wid))
      continue;
    if (!all_workspaces && !wm_.IsWindowOnCurrentDesktop(wid))
      continue;

    SwitcherItem item;
    item.window_id = wid;
    item.title = wm_.GetWindowName(wid);
    item.icon = wm_.GetWindowAppId(wid);
    for (auto const& app : apps)
    {
      if (std::find(app.xids.begin(), app.xids.end(), static_cast<std::uint32_t>(wid)) != app.xids.end())
      {
        if (!app.icon.empty())
          item.icon = app.icon;
        if (item.title.empty())
          item.title = app.name;
        break;
      }
    }
    if (item.title.empty())
      item.title = item.icon.empty() ? "Window" : item.icon;
    items_.push_back(std::move(item));
  }

  if (items_.empty())
    return;

  visible_ = true;
  selected_idx_ = (items_.size() > 1) ? (forward ? 1 : static_cast<int>(items_.size()) - 1) : 0;

  buf_.SetEnabled(true);
  buf_.RaiseToTop();
  Render();

  anim_.Stop();
  anim_.SetStartValue(opacity_).SetFinishValue(1.0f).Start();
}

void SwitcherView::Step(bool forward)
{
  if (!visible_ || items_.empty())
    return;
  int n = static_cast<int>(items_.size());
  selected_idx_ = forward ? ((selected_idx_ + 1) % n) : ((selected_idx_ - 1 + n) % n);
  Render();
}

void SwitcherView::CommitAndHide()
{
  if (!visible_)
    return;
  if (!items_.empty() && selected_idx_ < static_cast<int>(items_.size()))
  {
    Window wid = items_[selected_idx_].window_id;
    wm_.UnMinimize(wid);
    wm_.Activate(wid);
    wm_.Raise(wid);
  }
  CancelAndHide();
}

void SwitcherView::CancelAndHide()
{
  if (!visible_)
    return;
  visible_ = false;
  anim_.Stop();
  anim_.SetStartValue(opacity_).SetFinishValue(0.0f).Start();
  if (opacity_ <= 0.01f)
    buf_.SetEnabled(false);
}

void SwitcherView::Render()
{
  if (items_.empty())
    return;

  int n = static_cast<int>(items_.size());
  int content_w = n * kTileSize + (n - 1) * kFlatSpacing;
  int w = std::min(screen_geo_.width - 40, content_w + kBorderSize * 2);
  int h = kTileSize + kBorderSize * 2 + 24;
  int bx = (screen_geo_.width - w) / 2;
  int by = (screen_geo_.height - h) / 2;

  cairo_t* cr = buf_.BeginDraw(w, h);
  if (!cr)
    return;

  nux::Color bg = bghash_.CurrentColor();
  draw::RoundedRect(cr, 0, 0, w, h, 6.0);
  draw::SetColor(cr, nux::Color(bg.red * 0.40f, bg.green * 0.40f, bg.blue * 0.40f, 0.90f));
  cairo_fill_preserve(cr);
  draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.14f));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  int start_x = kBorderSize;
  int y = kBorderSize - 10;
  for (int i = 0; i < n; ++i)
  {
    int tx = start_x + i * (kTileSize + kFlatSpacing);
    if (tx + kTileSize > w - 10)
      break;

    bool sel = (i == selected_idx_);
    if (sel)
    {
      draw::RoundedRect(cr, tx, y, kTileSize, kTileSize, 6.0);
      draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.22f));
      cairo_fill_preserve(cr);
      draw::SetColor(cr, nux::Color(1.0f, 1.0f, 1.0f, 0.55f));
      cairo_stroke(cr);
    }

    int ix = tx + (kTileSize - kIconSize) / 2;
    int iy = y + (kTileSize - kIconSize) / 2;
    draw::DrawThemedIcon(cr, items_[i].icon, ix, iy, kIconSize, bghash_.CurrentColor());
  }

  // Exact Unity SwitcherView text metric: Ubuntu Bold 10 centered below selected tile
  if (selected_idx_ >= 0 && selected_idx_ < n)
  {
    draw::DrawText(cr, items_[selected_idx_].title, kBorderSize, h - 36,
                   w - kBorderSize * 2, 24, "Ubuntu Bold 10", nux::color::White,
                   PANGO_ALIGN_CENTER);
  }

  buf_.EndDrawAndUpload(bx, by, opacity_);
}

} // namespace shell
} // namespace unity
