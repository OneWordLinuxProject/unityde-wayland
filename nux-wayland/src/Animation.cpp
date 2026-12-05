#include "nux/Animation.h"

#include <algorithm>

namespace nux
{
namespace animation
{

Animation::Animation()
  : state_(Stopped)
{}

Animation::~Animation()
{
  if (state_ != Stopped)
  {
    if (auto* controller = AnimationController::Instance())
      controller->RemoveAnimation(this);
  }
}

void Animation::Pause()
{
  if (state_ == Running)
    state_ = Paused;
}

void Animation::Resume()
{
  if (state_ == Paused)
    state_ = Running;
}

void Animation::Start()
{
  if (state_ == Stopped)
  {
    state_ = Running;
    Restart();
    if (auto* controller = AnimationController::Instance())
      controller->AddAnimation(this);
  }
}

void Animation::Stop()
{
  if (state_ != Stopped)
  {
    state_ = Stopped;
    finished.emit();
    if (auto* controller = AnimationController::Instance())
      controller->RemoveAnimation(this);
  }
}

Animation::State Animation::CurrentState() const
{
  return state_;
}

AnimationController* AnimationController::Instance()
{
  static AnimationController instance;
  return &instance;
}

void AnimationController::AddAnimation(Animation* anim)
{
  if (!anim)
    return;
  if (std::find(animations_.begin(), animations_.end(), anim) == animations_.end())
    animations_.push_back(anim);
}

void AnimationController::RemoveAnimation(Animation* anim)
{
  animations_.erase(
    std::remove(animations_.begin(), animations_.end(), anim),
    animations_.end());
}

void AnimationController::Tick(int msec)
{
  if (msec <= 0 || animations_.empty())
    return;

  // Snapshot because Advance() -> Stop() mutates animations_
  auto snapshot = animations_;
  for (Animation* anim : snapshot)
  {
    if (std::find(animations_.begin(), animations_.end(), anim) != animations_.end())
    {
      anim->Advance(msec);
    }
  }
}

std::size_t AnimationController::ActiveCount() const
{
  return animations_.size();
}

} // namespace animation
} // namespace nux
