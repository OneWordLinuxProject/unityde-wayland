#pragma once

#include <algorithm>
#include <utility>
#include <vector>

#include "EasingCurve.h"
#include "Signal.h"

namespace nux
{
namespace animation
{

class Animation
{
public:
  enum State
  {
    Stopped,
    Paused,
    Running,
  };

  Animation();
  virtual ~Animation();

  Animation(Animation const&) = delete;
  Animation& operator=(Animation const&) = delete;

  virtual int Duration() const = 0;
  virtual int CurrentTimePosition() const = 0;

  void Start();
  void Stop();
  void Pause();
  void Resume();

  State CurrentState() const;
  Signal<> finished;

  virtual void Advance(int msec) = 0;

protected:
  virtual void Restart() = 0;

private:
  State state_;
};

class AnimationController
{
public:
  static AnimationController* Instance();

  void AddAnimation(Animation* anim);
  void RemoveAnimation(Animation* anim);
  void Tick(int msec);
  std::size_t ActiveCount() const;

private:
  AnimationController() = default;
  std::vector<Animation*> animations_;
};

template <typename VALUE_TYPE>
class AnimateValue : public Animation
{
public:
  AnimateValue()
    : msec_current_(0)
    , msec_duration_(0)
    , start_value_(VALUE_TYPE())
    , finish_value_(VALUE_TYPE())
    , current_value_(start_value_)
  {}

  explicit AnimateValue(int msec_duration)
    : msec_current_(0)
    , msec_duration_(msec_duration)
    , start_value_(VALUE_TYPE())
    , finish_value_(VALUE_TYPE())
    , current_value_(start_value_)
  {}

  AnimateValue(VALUE_TYPE const& start, VALUE_TYPE const& finish, int msec_duration)
    : msec_current_(0)
    , msec_duration_(msec_duration)
    , start_value_(start)
    , finish_value_(finish)
    , current_value_(start_value_)
  {}

  AnimateValue& SetStartValue(VALUE_TYPE const& start)
  {
    start_value_ = start;
    return *this;
  }

  AnimateValue& SetFinishValue(VALUE_TYPE const& finish)
  {
    finish_value_ = finish;
    return *this;
  }

  AnimateValue& SetDuration(int msecs)
  {
    msec_duration_ = msecs;
    return *this;
  }

  AnimateValue& SetEasingCurve(EasingCurve const& curve)
  {
    easing_curve_ = curve;
    return *this;
  }

  void Reverse()
  {
    std::swap(start_value_, finish_value_);
    if (CurrentState() != Stopped)
    {
      msec_current_ = std::max(0, msec_duration_ - msec_current_);
    }
  }

  int Duration() const override { return msec_duration_; }
  int CurrentTimePosition() const override { return msec_current_; }

  Signal<VALUE_TYPE const&> updated;

  VALUE_TYPE const& GetStartValue() const { return start_value_; }
  VALUE_TYPE const& GetFinishValue() const { return finish_value_; }
  VALUE_TYPE const& GetCurrentValue() const { return current_value_; }

  void Advance(int msec) override
  {
    if (CurrentState() != Running)
      return;

    msec_current_ += msec;
    if (msec_current_ >= msec_duration_ || msec_duration_ <= 0)
    {
      msec_current_ = msec_duration_;
      current_value_ = finish_value_;
      updated.emit(current_value_);
      Stop();
    }
    else
    {
      double progress = msec_current_ / static_cast<double>(msec_duration_);
      double value = easing_curve_.ValueForProgress(progress);
      VALUE_TYPE new_value = start_value_ + ((finish_value_ - start_value_) * value);
      if (new_value != current_value_)
      {
        current_value_ = new_value;
        updated.emit(current_value_);
      }
    }
  }

protected:
  void Restart() override
  {
    msec_current_ = 0;
    current_value_ = start_value_;
    updated.emit(current_value_);
  }

private:
  int msec_current_;
  int msec_duration_;
  VALUE_TYPE start_value_;
  VALUE_TYPE finish_value_;
  VALUE_TYPE current_value_;
  EasingCurve easing_curve_;
};

} // namespace animation
} // namespace nux
