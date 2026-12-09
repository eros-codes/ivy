// =============================================================================
// UiController.h — the clock, dice and coin a voice command shows for a moment,
// and the way touch reaches the character.
// Update 52: no touch menu any more (no double tap, no timer, stopwatch or setting numbers by
// touch). Touch is only for the character: taps, holding, petting, tickling.
// =============================================================================
#pragma once
#include <cstdint>

#include "behavior/BehaviorEngine.h"
#include "config/Config.h"
#include "display/FaceRenderer.h"
#include "events/Event.h"
#include "ui/GestureRecognizer.h"
#include "util/Random.h"

namespace robot {

class UiController {
 public:
  void begin(uint32_t now, uint32_t seed);
  // Converts a gesture into behavior events. A touch while a tool is on the screen puts the face
  // back and still counts as that touch.
  int route(const GestureEvent& g, Activity act, uint32_t now, Event* out, int maxOut);
  // The tools go away by themselves.
  void update(uint32_t now);

  UiMode mode(uint32_t now) const;
  // A tool is on the screen (it closes by itself in a few seconds).
  bool toolInUse(uint32_t now) const { return mode_ != UiMode::Face && now - shownAt_ < cfg::kUiModeIdleMs; }

  // Voice commands: one look, one roll, one toss — then straight back to the face.
  void voiceShowClock(uint32_t now) { show(UiMode::Clock, now); }
  void voiceRollDice(uint32_t now);
  void voiceFlipCoin(uint32_t now);

  UiView view(uint32_t now, int hour, int minute) const;

 private:
  void show(UiMode mode, uint32_t now);

  UiMode mode_ = UiMode::Face;
  uint32_t shownAt_ = 0;

  int diceValue_ = 1;
  int diceValue2_ = 1;
  bool coinHeads_ = true;
  bool toolResultVisible_ = false;
  uint32_t toolAnimationStart_ = 0;
  uint32_t toolResultUntil_ = 0;
  Random rng_;
};

}  // namespace robot
