#include "nux/Animation.h"
#include "nux/Color.h"
#include "nux/EasingCurve.h"
#include "nux/Geometry.h"

#include <cassert>
#include <cmath>
#include <iostream>

using nux::animation::AnimateValue;
using nux::animation::Animation;
using nux::animation::AnimationController;
using nux::animation::EasingCurve;

namespace
{

bool Near(double a, double b, double eps = 1e-6)
{
  return std::fabs(a - b) <= eps;
}

void TestEasingCurves()
{
  EasingCurve::Type const all_types[] = {
    EasingCurve::Type::Linear,
    EasingCurve::Type::InQuad,
    EasingCurve::Type::OutQuad,
    EasingCurve::Type::InOutQuad,
    EasingCurve::Type::BackEaseIn,
    EasingCurve::Type::BackEaseOut,
    EasingCurve::Type::BackEaseInOut,
    EasingCurve::Type::BounceIn,
    EasingCurve::Type::BounceOut,
    EasingCurve::Type::BounceInOut,
    EasingCurve::Type::ExpoEaseIn,
    EasingCurve::Type::ExpoEaseOut,
  };

  for (auto t : all_types)
  {
    EasingCurve c(t);
    assert(Near(c.ValueForProgress(-0.5), 0.0));
    assert(Near(c.ValueForProgress(0.0), 0.0));
    assert(Near(c.ValueForProgress(1.0), 1.0));
    assert(Near(c.ValueForProgress(1.5), 1.0));
  }

  assert(Near(EasingCurve(EasingCurve::Type::Linear).ValueForProgress(0.35), 0.35));
  assert(Near(EasingCurve(EasingCurve::Type::InQuad).ValueForProgress(0.5), 0.25));
  assert(Near(EasingCurve(EasingCurve::Type::OutQuad).ValueForProgress(0.5), 0.75));
  assert(Near(EasingCurve(EasingCurve::Type::InOutQuad).ValueForProgress(0.5), 0.5));
  // BackEaseOut overshoots > 1.0 before settling at 1.0
  assert(EasingCurve(EasingCurve::Type::BackEaseOut).ValueForProgress(0.6) > 1.0);
  std::cout << "[PASS] All 12 Nux EasingCurve formulas verified.\n";
}

void TestAnimateValueAndController()
{
  AnimateValue<float> anim(0.0f, 1.0f, 200); // Launcher ANIM_DURATION = 200 ms
  anim.SetEasingCurve(EasingCurve(EasingCurve::Type::InOutQuad));

  int updates = 0;
  bool finished = false;
  anim.updated.connect([&](float const&) { ++updates; });
  anim.finished.connect([&]() { finished = true; });

  anim.Start();
  assert(anim.CurrentState() == Animation::Running);
  assert(AnimationController::Instance()->ActiveCount() == 1);

  AnimationController::Instance()->Tick(100);
  assert(Near(anim.GetCurrentValue(), 0.5f, 1e-4));

  AnimationController::Instance()->Tick(100);
  assert(Near(anim.GetCurrentValue(), 1.0f, 1e-4));
  assert(anim.CurrentState() == Animation::Stopped);
  assert(finished);
  assert(updates >= 3);
  assert(AnimationController::Instance()->ActiveCount() == 0);

  // BGHash transition test: Aubergine -> Chameleon palette #0 (0x540e44) over 500ms
  AnimateValue<nux::Color> bg_anim(unity::colors::Aubergine, nux::Color(0x540e44u, 0.72f), 500);
  bg_anim.Start();
  AnimationController::Instance()->Tick(250);
  nux::Color mid = bg_anim.GetCurrentValue();
  assert(mid.alpha > 0.7f && mid.alpha < 0.99f);
  AnimationController::Instance()->Tick(250);
  assert(bg_anim.CurrentState() == Animation::Stopped);
  assert(Near(bg_anim.GetCurrentValue().alpha, 0.72f, 1e-4));

  std::cout << "[PASS] AnimateValue<float>, AnimateValue<nux::Color>, and AnimationController::Tick verified.\n";
}

void TestGeometry()
{
  nux::Geometry g(10, 20, 100, 50);
  assert(!g.IsNull());
  assert(g.IsInside(nux::Point(10, 20)));
  assert(!g.IsInside(nux::Point(110, 20)));
  auto exp = g.GetExpand(3, 3);
  assert(exp.x == 7 && exp.y == 17 && exp.width == 106 && exp.height == 56);
  std::cout << "[PASS] nux::Geometry verified.\n";
}

} // namespace

int main()
{
  TestEasingCurves();
  TestAnimateValueAndController();
  TestGeometry();
  std::cout << "ALL UNIT TESTS PASSED\n";
  return 0;
}
