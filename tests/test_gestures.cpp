// Touch gestures and how they reach the character (spec §3; update 52: no touch menu).
#include "Robot.h"
#include "TestHarness.h"
#include "ui/GestureRecognizer.h"

using namespace robot;

namespace {
struct Script {
  GestureRecognizer g;
  uint32_t now = 1000;
  GestureEvent ev[64];
  int n = 0;
  void run(uint32_t ms, bool head, bool back) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      n += g.update(now, head, back, ev + n, 64 - n);
    }
  }
  int count(GestureType t) const {
    int c = 0;
    for (int i = 0; i < n; ++i) c += ev[i].type == t ? 1 : 0;
    return c;
  }
  int seqCount() const {
    for (int i = 0; i < n; ++i)
      if (ev[i].type == GestureType::HeadTapSeq) return ev[i].count;
    return 0;
  }
  int backSeqCount() const {
    for (int i = 0; i < n; ++i)
      if (ev[i].type == GestureType::BackTapSeq) return ev[i].count;
    return 0;
  }
};
}  // namespace

TEST(SingleHeadTap) {
  Script s;
  s.run(100, true, false);
  s.run(600, false, false);
  CHECK(s.count(GestureType::HeadTap) == 1);
  CHECK(s.seqCount() == 1);
}

TEST(DoubleAndTripleTap) {
  Script s;
  s.run(80, true, false); s.run(120, false, false);
  s.run(80, true, false); s.run(600, false, false);
  CHECK(s.seqCount() == 2);
  Script t;
  for (int i = 0; i < 3; ++i) { t.run(80, true, false); t.run(120, false, false); }
  t.run(600, false, false);
  CHECK(t.seqCount() == 3);
}

TEST(StrokeHeadToBackIsPet) {
  Script s;
  s.run(150, true, false);
  s.run(150, false, false);
  s.run(200, false, true);
  s.run(600, false, false);
  CHECK(s.count(GestureType::Pet) == 1);
  CHECK(s.count(GestureType::HeadTapSeq) == 0);
}

TEST(BackHoldPetsAndRepeats) {
  Script s;
  s.run(2500, false, true);
  s.run(200, false, false);
  CHECK(s.count(GestureType::Pet) == 2);
  CHECK(s.count(GestureType::BackTap) == 0);
}

TEST(HeadHoldTwoSeconds) {
  Script s;
  s.run(2300, true, false);
  s.run(600, false, false);
  CHECK(s.count(GestureType::HeadHold) == 1);
  CHECK(s.count(GestureType::HeadTap) == 0);
  CHECK(s.count(GestureType::Pet) == 0);
}

TEST(HeadTapFollowedByLongPetDoesNotBecomeAFalseSingleTap) {
  Script s;
  s.run(80, true, false); s.run(120, false, false);  // one short tap is pending
  s.run(900, true, false); s.run(100, false, false); // long press / pet
  s.run(500, false, false);
  CHECK(s.count(GestureType::Pet) == 1);
  CHECK(s.seqCount() == 0);
}

TEST(BackTap) {
  Script s;
  s.run(100, false, true);
  s.run(500, false, false);
  CHECK(s.count(GestureType::BackTap) == 1);
  CHECK(s.backSeqCount() == 1);
}

TEST(DoubleBackTapSequence) {
  Script s;
  s.run(80, false, true); s.run(120, false, false);
  s.run(80, false, true); s.run(600, false, false);
  CHECK(s.backSeqCount() == 2);
}

TEST(BounceIsDebounced) {
  Script s;
  s.run(10, true, false);  // shorter than the debounce time
  s.run(600, false, false);
  CHECK(s.n == 0);
}

// ---------------------------------------------------------- full robot ----
namespace {
struct Bot {
  Robot r;
  uint32_t now = 1000;
  uint32_t sec = 12 * 3600;
  Bot() { r.begin(now, 42); r.setLight(0.8f, true); }
  void run(uint32_t ms, bool head = false, bool back = false) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      if (now % 1000 == 0) ++sec;
      r.setTouch(head, back);
      r.tick(now, sec);
    }
  }
  void tapHead(int times) {
    for (int i = 0; i < times; ++i) { run(80, true); run(120); }
  }
  void tapBack(int times) {
    for (int i = 0; i < times; ++i) { run(80, false, true); run(120); }
  }
  void tapHeadSingle() { run(80, true); run(120); run(400); }
  void tapBackSingle() { run(80, false, true); run(120); run(400); }
  void holdHead() { run(2300, true); run(100); }
};
}  // namespace

// Update 52: touch is only for the character — a double tap opens nothing any more.
TEST(DoubleTapsOpenNoTool) {
  Bot b;
  b.run(2000);
  b.tapHead(2);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.tapBack(2);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.tapHead(3);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(SingleHeadTapOnFaceReactsLikeATap) {
  Bot b;
  b.run(2000);
  const int before = b.r.behavior().exportState().interactionsToday;
  b.run(80, true);
  b.run(30);
  // The instant blink, before the tap sequence is resolved.
  CHECK(b.r.behavior().face(b.now).blinkRequest > 0);
  b.run(600);
  CHECK(b.r.behavior().exportState().interactionsToday == before + 1);  // a real tap
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(AQuickDoubleTapIsOneTouchForTheCharacter) {
  Bot b;
  b.run(2000);
  const int before = b.r.behavior().exportState().interactionsToday;
  b.tapHead(2);
  b.run(600);
  CHECK(b.r.behavior().exportState().interactionsToday == before + 1);
  b.tapBack(2);
  b.run(600);
  CHECK(b.r.behavior().exportState().interactionsToday == before + 2);
}

TEST(TwoEyesAreTwoSeparateDice) {
  Bot b;
  b.run(500);
  int differ = 0;
  for (int i = 0; i < 12; ++i) {
    b.r.ui().voiceRollDice(b.now);
    CHECK(b.r.status().uiMode == UiMode::Dice);
    const auto v = b.r.ui().view(b.now, 12, 34);
    CHECK(v.diceValue >= 1 && v.diceValue <= 6);
    CHECK(v.diceValue2 >= 1 && v.diceValue2 <= 6);
    differ += v.diceValue != v.diceValue2;
    b.run(300);
  }
  CHECK(differ >= 3);  // equal sometimes (1 in 6), different usually
}

TEST(TheDiceResultShowsThenTheFaceComesBack) {
  Bot b;
  b.r.ui().voiceRollDice(b.now);
  auto v = b.r.ui().view(b.now, 12, 34);
  CHECK(v.toolResultVisible);
  b.run(cfg::kToolResultShowMs - 200);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.run(400);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(RobotRendersSomething) {
  Bot b;
  b.run(100);
  b.r.render(b.now);
  int lit = 0;
  for (int i = 0; i < FrameBuffer::kBytes; ++i) lit += b.r.frame().data()[i] != 0;
  CHECK(lit > 20);
}

TEST(NoLightSleepWhileTouched) {
  // A touch that wakes the sleeping robot must be measured at full tick rate. (From the night's
  // sleep only a pet wakes it — update 41 — so: a stroke of the head.)
  Bot b;
  b.r.behavior().forceActivity(Activity::Sleep, b.now);
  b.sec = 2 * 3600;
  b.r.setLight(0.05f, true);
  b.run(100);
  CHECK(b.r.powerHints().lightSleep);
  b.run(30, true);                       // finger on the head pad
  CHECK(!b.r.powerHints().lightSleep);
  b.run(900, true);
  b.run(30);                             // released: a long touch = a pet
  b.run(600);
  CHECK(b.r.status().activity != Activity::Sleep);
}

// ---------------------------------------------------- update 41: tickling --
namespace {
// One tickle touch: the finger on a pad for `on` ms, then off for `off` ms.
void touch(Script& s, bool head, uint32_t on = 110, uint32_t off = 90) {
  s.run(on, head, !head);
  s.run(off, false, false);
}
}  // namespace

TEST(TickleThatEndsOnTheBackIsNotADoubleBackTap) {
  // H B H B H B, then the head pad misses one touch: B B — before, that was a back double tap.
  Script s;
  for (int i = 0; i < 3; ++i) { touch(s, true); touch(s, false); }
  touch(s, false);
  s.run(2000, false, false);
  CHECK(s.count(GestureType::Tickle) >= 1);
  CHECK(s.count(GestureType::BackTapSeq) == 0);
  CHECK(s.count(GestureType::HeadTapSeq) == 0);
  CHECK(s.count(GestureType::Pet) == 0);
  CHECK(!s.g.tickling());
}

TEST(TickleEndingOnTheBackStaysOnTheFace) {
  Bot b;
  b.run(500);
  for (int i = 0; i < 4; ++i) {
    b.run(110, true);
    b.run(90);
    b.run(110, false, true);
    b.run(90);
  }
  b.run(110, false, true);  // a second back touch in a row (the head pad missed one)
  b.run(90);
  b.run(2500);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(AMissedTouchDoesntRestartTheTickle) {
  // Once going, the tickle keeps coming through a missed touch, a quick double touch on one
  // pad and a slower pause: one Tickle about every 0.8 s, no gap of more than ~1.2 s.
  Script s;
  for (int i = 0; i < 2; ++i) { touch(s, true); touch(s, false); }
  const int started = s.count(GestureType::Tickle);
  CHECK(started >= 1);
  touch(s, true);
  touch(s, true, 60, 40);   // doubled (too fast for the other pad)
  touch(s, false, 110, 600);  // a slower one
  touch(s, false);          // the head missed
  touch(s, true);
  touch(s, false);
  CHECK(s.g.tickling());
  uint32_t last = 0, maxGap = 0;
  for (int i = 0; i < s.n; ++i) {
    if (s.ev[i].type != GestureType::Tickle) continue;
    if (last) maxGap = s.ev[i].t - last > maxGap ? s.ev[i].t - last : maxGap;
    last = s.ev[i].t;
  }
  CHECK(maxGap <= 1300);
  CHECK(s.count(GestureType::Tickle) >= started + 1);
}

TEST(OneMissedTouchDoesntStopATickleFromStarting) {
  // H B B H B: the doubled back takes one step back instead of starting the count over.
  Script s;
  touch(s, true);
  touch(s, false);
  touch(s, false);
  touch(s, true);
  touch(s, false);
  touch(s, true);
  CHECK(s.count(GestureType::Tickle) >= 1);
}

TEST(AStrokeIsStillAPetNotATickle) {
  Script s;
  s.run(300, true, false);   // head → back, once
  s.run(60, false, false);
  s.run(1200, false, true);
  s.run(800, false, false);
  CHECK(s.count(GestureType::Tickle) == 0);
  CHECK(s.count(GestureType::Pet) >= 1);
}

TEST(TwoBackTapsAfterATickleAreADoubleTapAgain) {
  Script s;
  for (int i = 0; i < 3; ++i) { touch(s, true); touch(s, false); }
  s.run(1500, false, false);  // the tickle is over
  CHECK(!s.g.tickling());
  const int before = s.n;
  s.run(80, false, true);
  s.run(120, false, false);
  s.run(80, false, true);
  s.run(600, false, false);
  int dbl = 0;
  for (int i = before; i < s.n; ++i) dbl += s.ev[i].type == GestureType::BackTapSeq && s.ev[i].count == 2;
  CHECK(dbl == 1);
}
