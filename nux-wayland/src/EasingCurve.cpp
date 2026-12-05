#include "nux/EasingCurve.h"

#include <cmath>

namespace nux
{
namespace animation
{
namespace
{

double linear(double progress)
{
  return progress;
}

double in_quad(double progress)
{
  return progress * progress;
}

double reverse(double progress, EasingCurve::EasingFunction func)
{
  progress = 1.0 - progress;
  return 1.0 - func(progress);
}

double in_out(double progress, EasingCurve::EasingFunction func)
{
  if (progress > 0.5)
  {
    double out_progress = 1.0 - (progress - 0.5) * 2.0;
    return 1.0 - (func(out_progress) / 2.0);
  }
  double in_progress = progress * 2.0;
  return func(in_progress) / 2.0;
}

double out_quad(double progress)
{
  return reverse(progress, in_quad);
}

double in_out_quad(double progress)
{
  return in_out(progress, in_quad);
}

double back_ease_in(double progress)
{
  // (s+1)*t^3 - s*t^2 — exact Nux 4.0.8 constant
  constexpr double overshoot = 1.70158;
  return (((overshoot + 1.0) * progress * progress * progress) -
          (overshoot * progress * progress));
}

double back_ease_out(double progress)
{
  return reverse(progress, back_ease_in);
}

double back_ease_in_out(double progress)
{
  return in_out(progress, back_ease_in);
}

double bounce_in(double progress)
{
  if (progress < (1.0 / 2.75))
  {
    return 7.5625 * progress * progress;
  }
  if (progress < (2.0 / 2.75))
  {
    progress -= (1.5 / 2.75);
    return 7.5625 * progress * progress + 0.75;
  }
  if (progress < (2.5 / 2.75))
  {
    progress -= (2.25 / 2.75);
    return 7.5625 * progress * progress + 0.9375;
  }
  progress -= (2.625 / 2.75);
  return 7.5625 * progress * progress + 0.984375;
}

double bounce_out(double progress)
{
  return reverse(progress, bounce_in);
}

double bounce_in_out(double progress)
{
  return in_out(progress, bounce_out);
}

double expo_ease_in(double progress)
{
  return (progress == 0.0) ? 0.0 : std::pow(2.0, 10.0 * (progress - 1.0));
}

double expo_ease_out(double progress)
{
  return reverse(progress, expo_ease_in);
}

EasingCurve::EasingFunction GetEasingFunction(EasingCurve::Type type)
{
  switch (type)
  {
    case EasingCurve::Type::InQuad:        return in_quad;
    case EasingCurve::Type::OutQuad:       return out_quad;
    case EasingCurve::Type::InOutQuad:     return in_out_quad;
    case EasingCurve::Type::BackEaseIn:    return back_ease_in;
    case EasingCurve::Type::BackEaseOut:   return back_ease_out;
    case EasingCurve::Type::BackEaseInOut: return back_ease_in_out;
    case EasingCurve::Type::BounceIn:      return bounce_in;
    case EasingCurve::Type::BounceOut:     return bounce_out;
    case EasingCurve::Type::BounceInOut:   return bounce_in_out;
    case EasingCurve::Type::ExpoEaseIn:    return expo_ease_in;
    case EasingCurve::Type::ExpoEaseOut:   return expo_ease_out;
    case EasingCurve::Type::Linear:
    default:                               return linear;
  }
}

} // namespace

EasingCurve::EasingCurve(Type type)
  : func_(GetEasingFunction(type))
{}

double EasingCurve::ValueForProgress(double progress) const
{
  if (progress <= 0.0)
    return 0.0;
  if (progress >= 1.0)
    return 1.0;
  return func_(progress);
}

} // namespace animation
} // namespace nux
