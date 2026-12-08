// =============================================================================
// UiController.h — shared navigation and controls for clock, timer, stopwatch,
// dice and coin-flip tools.
// =============================================================================
#pragma once
#include <cstdint>

#include "behavior/BehaviorEngine.h"
#include "config/Config.h"
#include "display/FaceRenderer.h"
#include "events/Event.h"
#include "ui/GestureRecognizer.h"
#include "ui/TimerController.h"
#include "util/Random.h"

namespace robot {

class UiController {
 public:
  void begin(uint32_t now, uint32_t seed);
  // Converts a gesture into UI actions and/or behavior events.
  int route(const GestureEvent& g, Activity act, uint32_t now, Event* out, int maxOut);
  // Timer progression + tool inactivity/result expiry.
  int update(uint32_t now, Event* out, int maxOut);

  UiMode mode(uint32_t now) const;
  // A tool someone is using (update 27): touched in the last few seconds — or a stopwatch
  // running on the screen (someone is timing something), but not for ever: a stopwatch forgotten
  // there kept it awake all night.
  bool toolInUse(uint32_t now) const {
    if (mode_ == UiMode::Face) return false;
    const uint32_t untouched = now - lastInteractionAt_;
    if (mode_ == UiMode::BirthdayAsk) return untouched < cfg::kBirthdayAskIdleMs;
    if (editStage_ != 0) return untouched < cfg::kUiEditIdleMs;
    if (mode_ == UiMode::Stopwatch && stopwatchRunning_) return untouched < cfg::kStopwatchKeepsAwakeMs;
    return untouched < cfg::kUiModeIdleMs;
  }
  // Falling asleep: a stopwatch left on the screen goes away (it keeps counting; a head tap
  // brings it back). Other tools close by themselves after a few seconds anyway.
  void putAwayRunningStopwatch() {
    if (mode_ == UiMode::Stopwatch && stopwatchRunning_) mode_ = UiMode::Face;
  }
  bool blocksTouchBehavior() const { return mode_ != UiMode::Face || timer_.state() == TimerState::Alerting || suppressTouchUntilRelease_; }
  void updateTouchState(bool headDown, bool backDown) {
    if (suppressTouchUntilRelease_ && !headDown && !backDown) suppressTouchUntilRelease_ = false;
  }
  bool takePettingSessionReset() {
    const bool reset = resetPettingSession_;
    resetPettingSession_ = false;
    return reset;
  }
  // Voice commands (update 24): the same tools, without touching it.
  void voiceShowClock(uint32_t now) { enterMode(UiMode::Clock, now); }
  // Asked by voice (update 36): one roll / one toss, the result, then straight back to the face
  // (by touch the tool stays a few seconds more, for another tap).
  void voiceRollDice(uint32_t now) {
    enterMode(UiMode::Dice, now);
    rollDice(now);
    voiceChance_ = true;
  }
  void voiceFlipCoin(uint32_t now) {
    enterMode(UiMode::CoinFlip, now);
    flipCoin(now);
    voiceChance_ = true;
  }
  // Cancels a timer being set, running or ringing. false = there was none.
  bool voiceStopTimer(uint32_t now) {
    const bool had = timer_.active();
    timer_.cancel();
    if (mode_ == UiMode::TimerSetup) enterMode(UiMode::Face, now);
    return had;
  }
  // ---- update 38: setting the clock and the birthday by touch
  // On the clock: hold the head → the hour (head tap +1, back tap -1), hold again → the minute,
  // hold again → saved. On the birthday tool the same, for month and day (Persian calendar).
  // While setting, taps only change the number: a double tap never jumps to the timer.
  void setClockNow(int hour, int minute) {
    curHour_ = hour;
    curMinute_ = minute;
  }
  void setBirthday(int month, int day) {
    bMonth_ = month;
    bDay_ = day;
  }
  void askBirthday(uint32_t now);              // "BIRTHDAY?" (head = yes, back = no)
  void closeBirthdayQuestion(uint32_t now);    // without an answer, and without counting as asked
  bool editing() const { return editStage_ != 0; }
  bool takeClockSet(int& hour, int& minute);   // saved by touch (once)
  bool takeBirthdaySet(int& month, int& day);  // saved by touch (once)
  bool takeBirthdayAsked();                    // the question went away (answered, skipped or unanswered)

  TimerController& timer() { return timer_; }
  const TimerController& timer() const { return timer_; }
  UiView view(uint32_t now, int hour, int minute) const;

 private:
  void enterMode(UiMode mode, uint32_t now);
  void toFace();
  void routeAsk(const GestureEvent& g, uint32_t now, Event* out, int maxOut, int& n);
  void routeEdit(const GestureEvent& g, uint32_t now);
  void startEdit(uint32_t now);
  void stepEdit(int delta);
  void nextHeadTool(uint32_t now);
  void nextBackTool(uint32_t now);
  void handleSingleHead(uint32_t now, Activity act, Event* out, int maxOut, int& n);
  void handleSingleBack(uint32_t now, Event* out, int maxOut, int& n);
  void rollDice(uint32_t now);
  void flipCoin(uint32_t now);
  uint32_t stopwatchElapsed(uint32_t now) const;
  void startStopStopwatch(uint32_t now);
  void recordStopwatchLap(uint32_t now);
  void resetStopwatch(uint32_t now);

  TimerController timer_;
  UiMode mode_ = UiMode::Face;
  uint32_t lastInteractionAt_ = 0;
  bool suppressTouchUntilRelease_ = false;
  bool resetPettingSession_ = false;

  bool stopwatchRunning_ = false;
  uint32_t stopwatchStartedAt_ = 0;
  uint32_t stopwatchAccumulatedMs_ = 0;
  uint32_t stopwatchLastLapMarkMs_ = 0;
  uint32_t stopwatchLastLapMs_ = 0;
  uint32_t stopwatchLapVisibleUntil_ = 0;
  bool stopwatchHasLap_ = false;

  int diceValue_ = 1;
  int diceValue2_ = 1;
  bool coinHeads_ = true;
  bool toolResultVisible_ = false;
  bool voiceChance_ = false;  // the dice / coin on the screen were asked for by voice
  uint32_t toolAnimationStart_ = 0;
  uint32_t toolResultUntil_ = 0;
  Random rng_;

  // update 38
  int editStage_ = 0;
  int editA_ = 0, editB_ = 0;
  int curHour_ = 12, curMinute_ = 0;
  int bMonth_ = 0, bDay_ = 0;
  bool clockSetPending_ = false;
  int setHour_ = 0, setMinute_ = 0;
  bool birthdaySetPending_ = false;
  bool askedPending_ = false;
  uint32_t savedUntil_ = 0;
  bool savedShown_ = false;
};

}  // namespace robot
