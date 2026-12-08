#include "ui/TimerController.h"

#include "config/Config.h"

namespace robot {

const char* timerStateName(TimerState s) {
  switch (s) {
    case TimerState::Off: return "Off";
    case TimerState::Setup: return "Setup";
    case TimerState::Running: return "Running";
    case TimerState::Alerting: return "Alerting";
    default: return "?";
  }
}

void TimerController::enterSetup(uint32_t now) {
  (void)now;
  state_ = TimerState::Setup;
  setupMin_ = 0;
}

void TimerController::add(int delta, uint32_t now) {
  (void)now;
  if (state_ != TimerState::Setup) return;
  setupMin_ += delta;
  if (setupMin_ < 0) setupMin_ = 0;
  if (setupMin_ > cfg::kTimerMaxMin) setupMin_ = cfg::kTimerMaxMin;
}

bool TimerController::start(uint32_t now) {
  if (state_ != TimerState::Setup || setupMin_ <= 0) return false;
  state_ = TimerState::Running;
  startAt_ = now;
  durationMs_ = static_cast<uint32_t>(setupMin_) * 60000u;
  return true;
}

int TimerController::update(uint32_t now, Event* out, int maxOut) {
  int n = 0;
  switch (state_) {
    case TimerState::Setup:
      // The UI owns the five-second idle timeout. A setup value must never start itself.
      break;
    case TimerState::Running:
      if (now - startAt_ >= durationMs_) {
        state_ = TimerState::Alerting;
        alertStart_ = now;
        lastAlertAt_ = now;
        alertIndex_ = 0;
        if (n < maxOut) out[n++] = makeEvent(EventType::TimerFinished, now, 0.0f);
      }
      break;
    case TimerState::Alerting:
      if (now - alertStart_ >= cfg::kTimerAlertMaxMs) {
        state_ = TimerState::Off;
      } else if (now - lastAlertAt_ >= cfg::kTimerAlertRepeatMs) {
        lastAlertAt_ = now;
        ++alertIndex_;
        if (n < maxOut) out[n++] = makeEvent(EventType::TimerFinished, now, static_cast<float>(alertIndex_));
      }
      break;
    default: break;
  }
  return n;
}

uint32_t TimerController::remainingMs(uint32_t now) const {
  if (state_ != TimerState::Running) return 0;
  const uint32_t e = now - startAt_;
  return e >= durationMs_ ? 0 : durationMs_ - e;
}

float TimerController::progress(uint32_t now) const {
  if (state_ != TimerState::Running || durationMs_ == 0) return -1.0f;
  return static_cast<float>(remainingMs(now)) / durationMs_;
}

}  // namespace robot
