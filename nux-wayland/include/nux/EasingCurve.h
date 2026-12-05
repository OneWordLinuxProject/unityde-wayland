#pragma once

namespace nux
{
namespace animation
{

class EasingCurve
{
public:
  enum class Type
  {
    Linear,
    InQuad,
    OutQuad,
    InOutQuad,
    BackEaseIn,
    BackEaseOut,
    BackEaseInOut,
    BounceIn,
    BounceOut,
    BounceInOut,
    ExpoEaseIn,
    ExpoEaseOut
  };

  using EasingFunction = double (*)(double);

  explicit EasingCurve(Type type = Type::Linear);

  // progress is expected to be between zero and one inclusive.
  // Values less than zero return 0.0; greater than one return 1.0.
  double ValueForProgress(double progress) const;

private:
  EasingFunction func_;
};

} // namespace animation
} // namespace nux
