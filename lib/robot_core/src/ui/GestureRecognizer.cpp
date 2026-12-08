#include "ui/GestureRecognizer.h"

#include "config/Config.h"

namespace robot {

const char* gestureName(GestureType g) {
  switch (g) {
    case GestureType::HeadTap: return "HeadTap";
    case GestureType::HeadTapSeq: return "HeadTapSeq";
    case GestureType::BackTap: return "BackTap";
    case GestureType::BackTapSeq: return "BackTapSeq";
    case GestureType::Pet: return "Pet";
    case GestureType::HeadHold: return "HeadHold";
    case GestureType::Tickle: return "Tickle";
    default: return "?";
  }
}

void GestureRecognizer::emitGesture(GestureType type, int count, uint32_t t, GestureEvent* out, int maxOut, int& n) {
  if (n < maxOut) out[n++] = GestureEvent{type, count, t};
}

int GestureRecognizer::update(uint32_t now, bool headRaw, bool backRaw, GestureEvent* out, int maxOut) {
  int n = 0;

  // --- Debounce: a raw change must stay stable for kTouchDebounceMs.
  if (headRaw != headRaw_) { headRaw_ = headRaw; headRawSince_ = now; }
  if (backRaw != backRaw_) { backRaw_ = backRaw; backRawSince_ = now; }

  if (headRaw_ != head_ && now - headRawSince_ >= cfg::kTouchDebounceMs) {
    head_ = headRaw_;
    if (head_) {
      onHeadDown(headRawSince_);
      onAnyDown(1, headRawSince_, out, maxOut, n);
    }
    else onHeadUp(headRawSince_, out, maxOut, n);
  }
  if (backRaw_ != back_ && now - backRawSince_ >= cfg::kTouchDebounceMs) {
    back_ = backRaw_;
    if (back_) {
      onAnyDown(2, backRawSince_, out, maxOut, n);  // first: a tickle overrides the stroke below
      onBackDown(backRawSince_, out, maxOut, n);
    }
    else onBackUp(backRawSince_, out, maxOut, n);
  }

  // --- A tickle ends once the touches stop (both pads free, a short pause).
  if (tickling_ && !head_ && !back_ && now - lastDownAt_ > cfg::kTickleSessionGapMs) {
    tickling_ = false;
    alternations_ = 0;
    lastPad_ = 0;
  }

  // --- Head held for 2 s: cancel / pet (decided by the UI layer).
  if (head_ && !tickling_ && !headHoldFired_ && !headStrokeUsed_ && now - headDownAt_ >= cfg::kHeadHoldMs) {
    headHoldFired_ = true;
    seq_ = 0;
    emitGesture(GestureType::HeadHold, 1, now, out, maxOut, n);
  }

  // --- Back held: petting, repeated while the hand stays.
  if (back_ && !tickling_) {
    if (!backPetFired_ && !backStroke_ && now - backDownAt_ >= cfg::kBackHoldPetMs) {
      backPetFired_ = true;
      backStrokeCandidate_ = false;
      lastPetAt_ = now;
      emitGesture(GestureType::Pet, 1, now, out, maxOut, n);
    } else if (backPetFired_ && now - lastPetAt_ >= cfg::kPetRepeatMs) {
      lastPetAt_ = now;
      emitGesture(GestureType::Pet, 1, now, out, maxOut, n);
    }
  }

  // --- Tap sequence closes after a short gap.
  if (seq_ > 0 && !head_ && now - seqLastAt_ > cfg::kTapSequenceGapMs) {
    emitGesture(GestureType::HeadTapSeq, seq_ > 3 ? 3 : seq_, now, out, maxOut, n);
    seq_ = 0;
  }
  if (backSeq_ > 0 && !back_ && now - backSeqLastAt_ > cfg::kTapSequenceGapMs) {
    if (backStrokeCandidate_ && backSeq_ == 1) {
      emitGesture(GestureType::Pet, 1, now, out, maxOut, n);
    } else {
      emitGesture(GestureType::BackTapSeq, backSeq_ > 3 ? 3 : backSeq_, now, out, maxOut, n);
    }
    backSeq_ = 0;
    backStrokeCandidate_ = false;
  }
  return n;
}

// Tickle (update 41). To start: head and back in turn, each touch soon after the last; a
// missed touch (the head pad didn't catch one) or a doubled one only takes one step back
// instead of starting over. Once started it lasts while touches keep coming — any pad, any
// order, fast or slow — and during it nothing else counts: before, the last finger on the back
// ended as a back double tap (→ the dice), and a missed touch restarted the giggles.
void GestureRecognizer::onAnyDown(int pad, uint32_t t, GestureEvent* out, int maxOut, int& n) {
  const bool soon = lastPad_ != 0 && t - lastDownAt_ <= (tickling_ ? cfg::kTickleSessionGapMs : cfg::kTickleGapMs);
  if (!soon) {
    tickling_ = false;
    alternations_ = 0;
  } else if (pad != lastPad_) {
    ++alternations_;
  } else if (!tickling_ && alternations_ > 0) {
    --alternations_;
  }
  lastPad_ = pad;
  lastDownAt_ = t;
  if (!tickling_ && alternations_ >= cfg::kTickleAlternations) tickling_ = true;
  if (!tickling_) return;
  seq_ = 0;  // a tickle is never a tap, a double tap or a stroke
  backSeq_ = 0;
  backStrokeCandidate_ = false;
  headHoldFired_ = true;   // ...nor a hold or a pet, even when a finger stays a moment
  backPetFired_ = true;
  if (!anyTickle_ || t - lastTickleAt_ >= cfg::kTickleRepeatMs) {
    anyTickle_ = true;
    lastTickleAt_ = t;
    emitGesture(GestureType::Tickle, 1, t, out, maxOut, n);
  }
}

void GestureRecognizer::onHeadDown(uint32_t t) {
  headDownAt_ = t;
  backSeq_ = 0;  // do not combine taps from different pads into one back sequence
  backStrokeCandidate_ = false;
  everHead_ = true;
  headHoldFired_ = false;
  headStrokeUsed_ = false;
}

void GestureRecognizer::onHeadUp(uint32_t t, GestureEvent* out, int maxOut, int& n) {
  headUpAt_ = t;
  const uint32_t dur = t - headDownAt_;
  if (tickling_ || headHoldFired_ || headStrokeUsed_) return;
  if (dur < cfg::kTapMaxMs) {
    emitGesture(GestureType::HeadTap, 1, t, out, maxOut, n);
    ++seq_;
    seqLastAt_ = t;
  } else if (dur >= cfg::kHeadLongTouchPetMs) {
    seq_ = 0;  // a hold/pet cannot leave an earlier tap waiting to become a false single-click
    emitGesture(GestureType::Pet, 1, t, out, maxOut, n);
  } else {
    seq_ = 0;  // a non-tap press cancels the pending tap sequence
  }
}

void GestureRecognizer::onBackDown(uint32_t t, GestureEvent* out, int maxOut, int& n) {
  backDownAt_ = t;
  backStroke_ = false;
  backPetFired_ = false;
  if (tickling_) {  // part of a tickle: not a stroke, a pet or a tap (update 41)
    backPetFired_ = true;
    backStrokeCandidate_ = false;
    return;
  }

  // A second back press means the user may be completing a double-click.
  // Clear the previous deferred stroke candidate so it cannot swallow navigation.
  backStrokeCandidate_ = false;
  const int pendingHeadTapCount = seq_;
  seq_ = 0;  // touching the back ends a head-tap sequence

  // Overlapping head+back contact is an unambiguous stroke and can react immediately.
  if (head_) {
    backStroke_ = true;
    backPetFired_ = true;
    lastPetAt_ = t;
    headStrokeUsed_ = true;
    emitGesture(GestureType::Pet, 1, t, out, maxOut, n);
    return;
  }

  // A released-head → back transition is ambiguous with a back double-click.
  // Defer the pet decision until the tap-sequence window closes. If a second
  // back tap arrives first, navigation wins; if not, the single transition is petting.
  const bool justLeftHead = pendingHeadTapCount == 1 && everHead_ &&
                             t - headDownAt_ < cfg::kStrokeWindowMs &&
                             t - headUpAt_ < cfg::kStrokeGapMs;
  backStrokeCandidate_ = justLeftHead;
}

void GestureRecognizer::onBackUp(uint32_t t, GestureEvent* out, int maxOut, int& n) {
  if (tickling_ || backStroke_ || backPetFired_) {
    backSeq_ = 0;  // a stroke or pet cannot finish a pending back-tap sequence
    backStrokeCandidate_ = false;
    return;
  }
  if (t - backDownAt_ < cfg::kTapMaxMs) {
    emitGesture(GestureType::BackTap, 1, t, out, maxOut, n);  // raw tap; UI waits for sequence result
    ++backSeq_;
    backSeqLastAt_ = t;
  } else {
    backSeq_ = 0;  // a press that was not a tap cancels the pending sequence
    backStrokeCandidate_ = false;
  }
}

}  // namespace robot
