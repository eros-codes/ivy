// =============================================================================
// TimerController.h — تایمر: تنظیم با ژست، اجرا، هشدار تکراری
// =============================================================================
#pragma once
#include <cstdint>

#include "events/Event.h"

namespace robot {

enum class TimerState : uint8_t { Off, Setup, Running, Alerting };
const char* timerStateName(TimerState s);

class TimerController {
 public:
  void enterSetup(uint32_t now);
  void add(int deltaMinutes, uint32_t now);
  bool start(uint32_t now);  // explicit start; setup no longer auto-starts on inactivity
  void cancel() { state_ = TimerState::Off; }
  void acknowledge() { if (state_ == TimerState::Alerting) state_ = TimerState::Off; }

  // Emits TimerFinished (first alert + repeats every 10 s for up to 1 min).
  int update(uint32_t now, Event* out, int maxOut);

  TimerState state() const { return state_; }
  bool active() const { return state_ != TimerState::Off; }
  int setupMinutes() const { return setupMin_; }
  uint32_t remainingMs(uint32_t now) const;
  float progress(uint32_t now) const;  // 1 → 0 while running

 private:
  TimerState state_ = TimerState::Off;
  int setupMin_ = 0;
  uint32_t startAt_ = 0;
  uint32_t durationMs_ = 0;
  uint32_t alertStart_ = 0;
  uint32_t lastAlertAt_ = 0;
  int alertIndex_ = 0;
};

}  // namespace robot
