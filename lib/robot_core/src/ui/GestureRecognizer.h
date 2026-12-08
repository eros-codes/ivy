// =============================================================================
// GestureRecognizer.h — تبدیل وضعیت خام دو الکترود لمسی به ژست‌ها
// سر: tap / دنباله‌ی ۲ و ۳ ضربه / نگه داشتن ۲ ثانیه
// پشت: tap / نگه داشتن (ناز) — کشیدن سر→پشت: ناز
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class GestureType : uint8_t {
  HeadTap,     // immediate, on release of a short head touch
  HeadTapSeq,  // after the sequence window closes; count = 1..3
  BackTap,
  BackTapSeq, // after the back-tap sequence window closes; count = 1..3
  Pet,
  HeadHold,
  Tickle,      // head ↔ back touched in quick alternation (H B H B ...)
};

struct GestureEvent {
  GestureType type;
  int count;
  uint32_t t;
};

const char* gestureName(GestureType g);

class GestureRecognizer {
 public:
  // Call every 10–30 ms with the raw touch state of both pads.
  int update(uint32_t now, bool headRaw, bool backRaw, GestureEvent* out, int maxOut);
  bool headDown() const { return head_; }
  bool backDown() const { return back_; }
  // True while a touch or a tap sequence is in progress: the platform must not
  // enter light sleep then, or tap durations would be measured wrongly.
  bool busy() const { return head_ || back_ || headRaw_ || backRaw_ || seq_ > 0 || backSeq_ > 0 || tickling_; }
  // A tickle is going on (update 41): no tap, double tap, hold or pet counts meanwhile.
  bool tickling() const { return tickling_; }

 private:
  void onHeadDown(uint32_t t);
  void onHeadUp(uint32_t t, GestureEvent* out, int maxOut, int& n);
  void onBackDown(uint32_t t, GestureEvent* out, int maxOut, int& n);
  void onBackUp(uint32_t t, GestureEvent* out, int maxOut, int& n);
  static void emitGesture(GestureType type, int count, uint32_t t, GestureEvent* out, int maxOut, int& n);

  bool head_ = false, back_ = false;          // debounced
  bool headRaw_ = false, backRaw_ = false;    // last raw
  uint32_t headRawSince_ = 0, backRawSince_ = 0;

  uint32_t headDownAt_ = 0;
  uint32_t headUpAt_ = 0;
  bool everHead_ = false;
  bool headHoldFired_ = false;
  bool headStrokeUsed_ = false;

  uint32_t backDownAt_ = 0;
  bool backStroke_ = false;
  bool backPetFired_ = false;
  bool backStrokeCandidate_ = false;  // recent head→back transition; defer until tap sequence resolves
  uint32_t lastPetAt_ = 0;

  int seq_ = 0;
  uint32_t seqLastAt_ = 0;
  int backSeq_ = 0;
  uint32_t backSeqLastAt_ = 0;

  // tickle: alternating pad touch-downs
  void onAnyDown(int pad, uint32_t t, GestureEvent* out, int maxOut, int& n);
  int lastPad_ = 0;  // 1 = head, 2 = back
  uint32_t lastDownAt_ = 0;
  int alternations_ = 0;
  uint32_t lastTickleAt_ = 0;
  bool anyTickle_ = false;
  bool tickling_ = false;  // update 41: a tickle session, until a pause of kTickleSessionGapMs
};

}  // namespace robot
