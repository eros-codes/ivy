#include "ui/UiController.h"

#include "config/Config.h"

namespace robot {

void UiController::begin(uint32_t now, uint32_t seed) {
  mode_ = UiMode::Face;
  shownAt_ = now;
  diceValue_ = 1;
  diceValue2_ = 1;
  coinHeads_ = true;
  toolResultVisible_ = false;
  toolAnimationStart_ = 0;
  toolResultUntil_ = 0;
  rng_.setSeed(seed ^ 0x71A2B3C4u);
}

void UiController::show(UiMode next, uint32_t now) {
  mode_ = next;
  shownAt_ = now;
  toolResultVisible_ = false;
}

void UiController::voiceRollDice(uint32_t now) {
  show(UiMode::Dice, now);
  // two separate dice, one per eye
  diceValue_ = static_cast<int>(rng_.range(1, 6));
  diceValue2_ = static_cast<int>(rng_.range(1, 6));
  toolAnimationStart_ = now;
  toolResultUntil_ = now + cfg::kToolResultShowMs;
  toolResultVisible_ = true;
}

void UiController::voiceFlipCoin(uint32_t now) {
  show(UiMode::CoinFlip, now);
  coinHeads_ = rng_.chance(0.5f);
  toolAnimationStart_ = now;
  toolResultUntil_ = now + cfg::kToolResultShowMs;
  toolResultVisible_ = true;
}

int UiController::route(const GestureEvent& g, Activity act, uint32_t now, Event* out, int maxOut) {
  int n = 0;
  auto post = [&](EventType t) {
    if (n < maxOut) out[n++] = makeEvent(t, now);
  };
  const bool awake = act == Activity::Idle || act == Activity::Engaged;
  // A touch puts the face back at once (the clock, dice or coin was only a glance).
  mode_ = UiMode::Face;
  toolResultVisible_ = false;

  switch (g.type) {
    case GestureType::HeadTap:
      // The tap itself reacts when its sequence closes (one event however many taps came: a
      // quick double or triple tap is one touch for the character). Meanwhile an instant blink
      // so the touch feels noticed.
      if (awake) post(EventType::TouchMicro);
      break;
    case GestureType::BackTap: break;
    case GestureType::HeadTapSeq:
    case GestureType::BackTapSeq: post(EventType::Tap); break;
    case GestureType::HeadHold:
      // Holding the head is petting (awake) — asleep it's a touch that may wake it.
      post(awake ? EventType::Pet : EventType::Tap);
      break;
    case GestureType::Pet: post(EventType::Pet); break;
    case GestureType::Tickle: post(EventType::Tickle); break;
  }
  return n;
}

void UiController::update(uint32_t now) {
  if (mode_ == UiMode::Face) return;
  if (mode_ == UiMode::Dice || mode_ == UiMode::CoinFlip) {
    // the answer was shown: back to the face at once
    if (toolResultVisible_ && static_cast<int32_t>(now - toolResultUntil_) >= 0) {
      toolResultVisible_ = false;
      mode_ = UiMode::Face;
    }
    return;
  }
  if (now - shownAt_ >= cfg::kUiModeIdleMs) mode_ = UiMode::Face;
}

UiMode UiController::mode(uint32_t now) const {
  (void)now;
  return mode_;
}

UiView UiController::view(uint32_t now, int hour, int minute) const {
  (void)now;
  UiView v;
  v.mode = mode_;
  v.clockHour = hour;
  v.clockMinute = minute;
  v.diceValue = diceValue_;
  v.diceValue2 = diceValue2_;
  v.coinHeads = coinHeads_;
  v.toolAnimationStart = toolAnimationStart_;
  v.toolResultVisible = toolResultVisible_;
  return v;
}

}  // namespace robot
