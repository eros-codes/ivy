#include "ui/UiController.h"

#include "config/Config.h"
#include "util/Jalali.h"

namespace robot {

void UiController::begin(uint32_t now, uint32_t seed) {
  timer_.cancel();
  mode_ = UiMode::Face;
  lastInteractionAt_ = now;
  suppressTouchUntilRelease_ = false;
  resetPettingSession_ = false;
  stopwatchRunning_ = false;
  stopwatchStartedAt_ = now;
  stopwatchAccumulatedMs_ = 0;
  stopwatchLastLapMarkMs_ = 0;
  stopwatchLastLapMs_ = 0;
  stopwatchLapVisibleUntil_ = 0;
  stopwatchHasLap_ = false;
  diceValue_ = 1;
  diceValue2_ = 1;
  coinHeads_ = true;
  toolResultVisible_ = false;
  toolAnimationStart_ = 0;
  toolResultUntil_ = 0;
  editStage_ = 0;
  clockSetPending_ = birthdaySetPending_ = askedPending_ = false;
  savedUntil_ = 0;
  savedShown_ = false;
  rng_.setSeed(seed ^ 0x71A2B3C4u);
}

void UiController::enterMode(UiMode next, uint32_t now) {
  if (mode_ == next) {
    lastInteractionAt_ = now;
    return;
  }

  // Leaving an unstarted timer setup discards it. A running timer is never overwritten.
  if (mode_ == UiMode::TimerSetup && next != UiMode::TimerSetup && timer_.state() == TimerState::Setup)
    timer_.cancel();

  if (mode_ == UiMode::BirthdayAsk) askedPending_ = true;  // replaced by something else: it was asked
  mode_ = next;
  lastInteractionAt_ = now;
  toolResultVisible_ = false;
  editStage_ = 0;  // a number half set is dropped
  savedShown_ = false;

  if (next == UiMode::TimerSetup && timer_.state() == TimerState::Off)
    timer_.enterSetup(now);
}

void UiController::toFace() {
  if (mode_ == UiMode::BirthdayAsk) askedPending_ = true;
  mode_ = UiMode::Face;
  toolResultVisible_ = false;
  editStage_ = 0;
  savedShown_ = false;
}

// ---------------------------------------------------------- update 38 ----
void UiController::askBirthday(uint32_t now) {
  if (mode_ == UiMode::BirthdayAsk) return;
  enterMode(UiMode::BirthdayAsk, now);
}

void UiController::closeBirthdayQuestion(uint32_t now) {
  if (mode_ != UiMode::BirthdayAsk) return;
  mode_ = UiMode::Face;  // (not through toFace: this one doesn't count as asked)
  lastInteractionAt_ = now;
}

bool UiController::takeClockSet(int& hour, int& minute) {
  if (!clockSetPending_) return false;
  clockSetPending_ = false;
  hour = setHour_;
  minute = setMinute_;
  return true;
}

bool UiController::takeBirthdaySet(int& month, int& day) {
  if (!birthdaySetPending_) return false;
  birthdaySetPending_ = false;
  month = bMonth_;
  day = bDay_;
  return true;
}

bool UiController::takeBirthdayAsked() {
  const bool a = askedPending_;
  askedPending_ = false;
  return a;
}

void UiController::startEdit(uint32_t now) {
  editStage_ = 1;
  savedShown_ = false;
  lastInteractionAt_ = now;
  if (mode_ == UiMode::Clock) {
    editA_ = curHour_;
    editB_ = curMinute_;
  } else {
    editA_ = bMonth_ >= 1 && bMonth_ <= 12 ? bMonth_ : 1;
    editB_ = bDay_ >= 1 ? bDay_ : 1;
    const int most = jalaliMonthDays(0, editA_);
    if (editB_ > most) editB_ = most;
  }
}

void UiController::stepEdit(int delta) {
  auto wrap = [](int v, int lo, int hi) {
    const int span = hi - lo + 1;
    return lo + ((v - lo) % span + span) % span;
  };
  if (mode_ == UiMode::Clock) {
    if (editStage_ == 1) editA_ = wrap(editA_ + delta, 0, 23);
    else editB_ = wrap(editB_ + delta, 0, 59);
    return;
  }
  if (editStage_ == 1) {
    editA_ = wrap(editA_ + delta, 1, 12);
    const int most = jalaliMonthDays(0, editA_);  // a shorter month: the day comes down with it
    if (editB_ > most) editB_ = most;
  } else {
    editB_ = wrap(editB_ + delta, 1, jalaliMonthDays(0, editA_));
  }
}

// Setting a number owns the pads: raw taps act at once (no waiting for a double tap, and a
// double tap is just two steps — it never navigates), holding the head moves on / saves.
void UiController::routeEdit(const GestureEvent& g, uint32_t now) {
  switch (g.type) {
    case GestureType::HeadTap: stepEdit(+1); break;
    case GestureType::BackTap: stepEdit(-1); break;
    case GestureType::HeadHold:
      suppressTouchUntilRelease_ = true;
      if (editStage_ == 1) {
        editStage_ = 2;
      } else {
        editStage_ = 0;
        savedUntil_ = now + cfg::kUiSavedShowMs;
        savedShown_ = true;
        if (mode_ == UiMode::Clock) {
          setHour_ = editA_;
          setMinute_ = editB_;
          clockSetPending_ = true;
        } else {
          bMonth_ = editA_;
          bDay_ = editB_;
          birthdaySetPending_ = true;
        }
      }
      break;
    default:
      // tap sequences, petting, tickling, a long touch: nothing while a number is being set
      break;
  }
  lastInteractionAt_ = now;
}

void UiController::routeAsk(const GestureEvent& g, uint32_t now, Event* out, int maxOut, int& n) {
  switch (g.type) {
    case GestureType::HeadTap:  // yes: straight to setting it
      askedPending_ = true;
      mode_ = UiMode::Birthday;
      startEdit(now);
      break;
    case GestureType::BackTap:  // no / not now
      toFace();
      lastInteractionAt_ = now;
      break;
    case GestureType::Pet:
    case GestureType::Tickle:  // someone just wants to play: the question goes, the play counts
      toFace();
      lastInteractionAt_ = now;
      if (n < maxOut) out[n++] = makeEvent(g.type == GestureType::Pet ? EventType::Pet : EventType::Tickle, now);
      break;
    case GestureType::HeadHold:
      suppressTouchUntilRelease_ = true;
      lastInteractionAt_ = now;
      break;
    default: break;
  }
}

void UiController::nextHeadTool(uint32_t now) {
  switch (mode_) {
    case UiMode::Face: enterMode(UiMode::Clock, now); break;
    case UiMode::Clock: enterMode(UiMode::TimerSetup, now); break;
    case UiMode::TimerSetup: enterMode(UiMode::Stopwatch, now); break;
    case UiMode::Stopwatch: enterMode(UiMode::Face, now); break;
    case UiMode::Dice:
    case UiMode::CoinFlip:
    case UiMode::Birthday:
    case UiMode::BirthdayAsk: enterMode(UiMode::Clock, now); break;
  }
}

void UiController::nextBackTool(uint32_t now) {
  switch (mode_) {
    case UiMode::Face:
    case UiMode::Clock:
    case UiMode::TimerSetup:
    case UiMode::Stopwatch: enterMode(UiMode::Dice, now); break;
    case UiMode::Dice: enterMode(UiMode::CoinFlip, now); break;
    case UiMode::CoinFlip: enterMode(UiMode::Birthday, now); break;  // update 38
    case UiMode::Birthday:
    case UiMode::BirthdayAsk: enterMode(UiMode::Face, now); break;
  }
}

void UiController::rollDice(uint32_t now) {
  // two separate dice, one per eye
  diceValue_ = static_cast<int>(rng_.range(1, 6));
  diceValue2_ = static_cast<int>(rng_.range(1, 6));
  toolAnimationStart_ = now;
  toolResultUntil_ = now + cfg::kToolResultShowMs;
  toolResultVisible_ = true;
}

void UiController::flipCoin(uint32_t now) {
  coinHeads_ = rng_.chance(0.5f);
  toolAnimationStart_ = now;
  toolResultUntil_ = now + cfg::kToolResultShowMs;
  toolResultVisible_ = true;
}

uint32_t UiController::stopwatchElapsed(uint32_t now) const {
  return stopwatchAccumulatedMs_ + (stopwatchRunning_ ? now - stopwatchStartedAt_ : 0u);
}

void UiController::startStopStopwatch(uint32_t now) {
  if (stopwatchRunning_) {
    stopwatchAccumulatedMs_ = stopwatchElapsed(now);
    stopwatchRunning_ = false;
  } else {
    stopwatchStartedAt_ = now;
    stopwatchRunning_ = true;
  }
}

void UiController::recordStopwatchLap(uint32_t now) {
  if (!stopwatchRunning_) return;
  const uint32_t total = stopwatchElapsed(now);
  stopwatchLastLapMs_ = total - stopwatchLastLapMarkMs_;
  stopwatchLastLapMarkMs_ = total;
  stopwatchLapVisibleUntil_ = now + cfg::kStopwatchLapShowMs;
  stopwatchHasLap_ = true;
}

void UiController::resetStopwatch(uint32_t now) {
  stopwatchRunning_ = false;
  stopwatchStartedAt_ = now;
  stopwatchAccumulatedMs_ = 0;
  stopwatchLastLapMarkMs_ = 0;
  stopwatchLastLapMs_ = 0;
  stopwatchLapVisibleUntil_ = 0;
  stopwatchHasLap_ = false;
}

void UiController::handleSingleHead(uint32_t now, Activity act, Event* out, int maxOut, int& n) {
  auto post = [&](EventType t) {
    if (n < maxOut) out[n++] = makeEvent(t, now);
  };
  switch (mode_) {
    case UiMode::Face:
      // The instant blink came with the raw tap; now the real reaction (boop, greeting...).
      (void)act;
      post(EventType::Tap);
      break;
    case UiMode::Clock:
      // Single taps keep the clock visible; double tap navigates.
      break;
    case UiMode::TimerSetup:
      if (timer_.state() == TimerState::Setup) timer_.add(cfg::kTimerStepMin, now);
      break;
    case UiMode::Stopwatch:
      startStopStopwatch(now);
      break;
    case UiMode::Dice:
      rollDice(now);
      break;
    case UiMode::CoinFlip:
      flipCoin(now);
      break;
    case UiMode::Birthday:
    case UiMode::BirthdayAsk:
      break;  // hold the head to set it
  }
}

void UiController::handleSingleBack(uint32_t now, Event* out, int maxOut, int& n) {
  auto post = [&](EventType t) {
    if (n < maxOut) out[n++] = makeEvent(t, now);
  };
  switch (mode_) {
    case UiMode::Face: post(EventType::Tap); break;
    case UiMode::Clock: break;
    case UiMode::TimerSetup:
      if (timer_.state() == TimerState::Setup) timer_.add(-cfg::kTimerStepMin, now);
      break;
    case UiMode::Stopwatch:
      recordStopwatchLap(now);
      break;
    case UiMode::Dice:
    case UiMode::CoinFlip:
      // Head is the action button in both chance tools; back is reserved for navigation.
      break;
    case UiMode::Birthday:
    case UiMode::BirthdayAsk:
      break;
  }
}

int UiController::route(const GestureEvent& g, Activity act, uint32_t now, Event* out, int maxOut) {
  int n = 0;
  auto post = [&](EventType t) {
    if (n < maxOut) out[n++] = makeEvent(t, now);
  };
  const bool awake = act == Activity::Idle || act == Activity::Engaged;

  // Update 38: the birthday question and setting a number come first, with raw taps
  // (a timer ringing has already put the face back, see update()).
  if (timer_.state() != TimerState::Alerting) {
    if (mode_ == UiMode::BirthdayAsk) {
      routeAsk(g, now, out, maxOut, n);
      return n;
    }
    if (editStage_ != 0) {
      routeEdit(g, now);
      return n;
    }
  }

  // Raw taps never act: the sequence event arrives after the double-tap window, so a double
  // tap can't also do a single action. On the face, a raw head tap only gives an instant
  // blink so the touch feels noticed during that short wait.
  if (g.type == GestureType::HeadTap || g.type == GestureType::BackTap) {
    if (g.type == GestureType::HeadTap && awake && mode_ == UiMode::Face &&
        timer_.state() != TimerState::Alerting && !suppressTouchUntilRelease_)
      post(EventType::TouchMicro);
    return n;
  }

  voiceChance_ = false;  // touched: the tool is used by hand now (it stays its usual few seconds)

  // A timer alert takes priority over every tool. The first resolved gesture acknowledges it
  // and is consumed; it must not also navigate, roll, or start/stop the stopwatch.
  if (timer_.state() == TimerState::Alerting) {
    if (g.type == GestureType::HeadTapSeq || g.type == GestureType::BackTapSeq ||
        g.type == GestureType::HeadHold || g.type == GestureType::Pet || g.type == GestureType::Tickle) {
      // The hand that silenced the alarm is not petting (a pet/tickle may still be touching).
      suppressTouchUntilRelease_ = true;
      timer_.acknowledge();
      toFace();
      lastInteractionAt_ = now;
      post(EventType::Tap);
    }
    return n;
  }

  switch (g.type) {
    case GestureType::HeadTapSeq:
      lastInteractionAt_ = now;
      if (!awake) {
        post(EventType::Tap);
        break;
      }
      if (g.count == 2) nextHeadTool(now);
      else if (g.count == 1) handleSingleHead(now, act, out, maxOut, n);
      // Triple taps are deliberately ignored; only double taps navigate.
      break;

    case GestureType::BackTapSeq:
      lastInteractionAt_ = now;
      if (!awake) {
        post(EventType::Tap);
        break;
      }
      if (g.count == 2) nextBackTool(now);
      else if (g.count == 1) handleSingleBack(now, out, maxOut, n);
      break;

    case GestureType::HeadHold:
      lastInteractionAt_ = now;
      if (!awake) {
        post(EventType::Tap);
        break;
      }
      if (mode_ == UiMode::TimerSetup) {
        suppressTouchUntilRelease_ = true;
        if (timer_.state() == TimerState::Setup) {
          if (timer_.start(now)) enterMode(UiMode::Face, now);
        } else if (timer_.state() == TimerState::Running) {
          timer_.cancel();
          enterMode(UiMode::Face, now);
        }
      } else if (mode_ == UiMode::Clock || mode_ == UiMode::Birthday) {
        suppressTouchUntilRelease_ = true;  // update 38: hold = set it
        startEdit(now);
      } else if (mode_ == UiMode::Stopwatch) {
        suppressTouchUntilRelease_ = true;
        if (!stopwatchRunning_) resetStopwatch(now);
      } else if (mode_ == UiMode::Face) {
        if (timer_.state() == TimerState::Running) {
          timer_.cancel();
          suppressTouchUntilRelease_ = true;
          resetPettingSession_ = true;
        } else post(EventType::Pet);
      } else {
        suppressTouchUntilRelease_ = true;
      }
      // Tool controls consume the hold; it must not also count as a physical petting session.
      break;

    case GestureType::Pet:
      // Tool modes own touch input. A genuine pet must exit the tool first,
      // otherwise it is swallowed while also keeping the inactivity timer alive.
      if (mode_ != UiMode::Face) enterMode(UiMode::Face, now);
      lastInteractionAt_ = now;
      post(EventType::Pet);
      break;

    case GestureType::Tickle:
      // Likewise, tickling is a normal character interaction, not a tool command.
      if (mode_ != UiMode::Face) enterMode(UiMode::Face, now);
      lastInteractionAt_ = now;
      post(EventType::Tickle);
      break;

    default: break;
  }
  return n;
}

int UiController::update(uint32_t now, Event* out, int maxOut) {
  // Chance results disappear after 2.5 s, while the selected tool remains active until
  // five seconds of inactivity so another head tap can rerun the operation.
  if (toolResultVisible_ && static_cast<int32_t>(now - toolResultUntil_) >= 0) {
    toolResultVisible_ = false;
    // asked by voice: the answer was shown — back to the face at once
    if (voiceChance_ && (mode_ == UiMode::Dice || mode_ == UiMode::CoinFlip)) mode_ = UiMode::Face;
    voiceChance_ = false;
  }

  if (savedShown_ && static_cast<int32_t>(now - savedUntil_) >= 0) savedShown_ = false;

  if (mode_ != UiMode::Face && timer_.state() != TimerState::Alerting) {
    const bool keepRunningStopwatchVisible = mode_ == UiMode::Stopwatch && stopwatchRunning_;
    // update 38: the question and setting a number wait longer (nothing is saved then)
    const uint32_t idle = mode_ == UiMode::BirthdayAsk ? cfg::kBirthdayAskIdleMs
                          : editStage_ != 0             ? cfg::kUiEditIdleMs
                                                        : cfg::kUiModeIdleMs;
    if (!keepRunningStopwatchVisible && now - lastInteractionAt_ >= idle) {
      if (mode_ == UiMode::TimerSetup && timer_.state() == TimerState::Setup) timer_.cancel();
      toFace();
    }
  }

  const int n = timer_.update(now, out, maxOut);
  if (timer_.state() == TimerState::Alerting && mode_ != UiMode::Face) toFace();
  else if (timer_.state() == TimerState::Alerting) toolResultVisible_ = false;
  return n;
}

UiMode UiController::mode(uint32_t now) const {
  (void)now;
  return mode_;
}

UiView UiController::view(uint32_t now, int hour, int minute) const {
  UiView v;
  v.mode = mode_;
  v.clockHour = hour;
  v.clockMinute = minute;
  v.setupMinutes = timer_.setupMinutes();
  v.timerRunning = timer_.state() == TimerState::Running;
  v.timerRemainingMs = timer_.remainingMs(now);
  if (v.timerRunning && mode_ == UiMode::TimerSetup) {
    v.setupMinutes = static_cast<int>((v.timerRemainingMs + 59999u) / 60000u);
  }
  v.timerProgress = timer_.progress(now);
  v.timerAlert = timer_.state() == TimerState::Alerting;
  v.stopwatchElapsedMs = stopwatchElapsed(now);
  v.stopwatchRunning = stopwatchRunning_;
  v.stopwatchLapMs = stopwatchLastLapMs_;
  v.stopwatchLapVisible = stopwatchHasLap_ && static_cast<int32_t>(now - stopwatchLapVisibleUntil_) < 0;
  v.diceValue = diceValue_;
  v.diceValue2 = diceValue2_;
  v.coinHeads = coinHeads_;
  v.toolAnimationStart = toolAnimationStart_;
  v.toolResultVisible = toolResultVisible_;
  v.editStage = editStage_;
  v.editA = editA_;
  v.editB = editB_;
  v.savedFlash = savedShown_ && static_cast<int32_t>(now - savedUntil_) < 0;
  v.birthdayMonth = bMonth_;
  v.birthdayDay = bDay_;
  if (mode_ == UiMode::Clock && editStage_ == 0) {  // a just-saved time shows at once
    v.clockHour = savedShown_ ? setHour_ : hour;
    v.clockMinute = savedShown_ ? setMinute_ : minute;
  }
  return v;
}

}  // namespace robot
