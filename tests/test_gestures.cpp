// Touch gestures + UI routing + timer (spec §3).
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

TEST(DoubleTapShowsClock) {
  Bot b;
  b.tapHead(2);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.run(5500);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(ToolNavigationTapsDoNotAwardPettingAffection) {
  Bot b;
  const float before = b.r.behavior().affection();
  b.tapHead(2); b.run(1800);  // allow the physical touch session to close
  CHECK(b.r.status().uiMode == UiMode::Clock);
  CHECK_NEAR(b.r.behavior().affection(), before, 0.0001f);

  Bot c;
  const float beforeBack = c.r.behavior().affection();
  c.tapBack(2); c.run(1800);
  CHECK(c.r.status().uiMode == UiMode::Dice);
  CHECK_NEAR(c.r.behavior().affection(), beforeBack, 0.0001f);
}

TEST(TimeToolNavigationCyclesClockTimerStopwatchFace) {
  Bot b;
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::TimerSetup);
  CHECK(b.r.status().setupMinutes == 0);  // the navigation double-tap is not counted as +5
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Face);
  CHECK(b.r.status().timerState == TimerState::Off);
}

TEST(ChanceToolNavigationCyclesDiceCoinBirthdayFace) {  // update 38: the birthday after the coin
  Bot b;
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::CoinFlip);
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Birthday);
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(BackDoubleTapImmediatelyAfterHeadDoubleTapNavigatesToDice) {
  Bot b;
  b.tapHead(2); // finish the head sequence, but do not wait an extra idle interval
  b.tapBack(2);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);
}

TEST(BackDoubleTapAfterRecentSingleHeadTapStillNavigates) {
  Bot b;
  b.tapHead(1);
  b.tapBack(2);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);
}

TEST(PettingWhileInChanceToolReturnsToFace) {
  Bot b;
  b.tapBack(2);
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);

  // A back hold is a pet. It should leave the tool mode and restore normal behavior.
  b.run(1000, false, true);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(TimerSetupAdjustsAndStartsOnlyOnHeadHold) {
  Bot b;
  b.tapHead(2); b.run(500);  // clock
  b.tapHead(2); b.run(500);  // timer setup
  CHECK(b.r.status().uiMode == UiMode::TimerSetup);
  b.tapHeadSingle();
  b.tapHeadSingle();
  b.tapHeadSingle();
  CHECK(b.r.status().setupMinutes == 15);
  b.tapBackSingle();
  CHECK(b.r.status().setupMinutes == 10);
  CHECK(b.r.status().timerState == TimerState::Setup);
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Running);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.run(10 * 60 * 1000);
  CHECK(b.r.status().timerState == TimerState::Alerting);
  b.tapHeadSingle();
  CHECK(b.r.status().timerState == TimerState::Off);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(TimerSetupTimeoutCancelsInsteadOfStarting) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();
  CHECK(b.r.status().setupMinutes == 5);
  b.run(5200);
  CHECK(b.r.status().uiMode == UiMode::Face);
  CHECK(b.r.status().timerState == TimerState::Off);
}

TEST(HeadHoldCancelsRunningTimer) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Running);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Off);
}


TEST(CancelingRunningTimerWithHeadHoldDoesNotAwardPetting) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();
  b.holdHead();  // starts timer; the hold is a UI action, not petting
  CHECK(b.r.status().timerState == TimerState::Running);
  const float affectionBeforeCancel = b.r.behavior().affection();
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Off);
  b.run(1800);  // let any pending touch session settle
  CHECK_NEAR(b.r.behavior().affection(), affectionBeforeCancel, 0.0001f);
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

TEST(DoubleHeadTapIsNotAlsoATap) {
  Bot b;
  b.run(2000);
  const int before = b.r.behavior().exportState().interactionsToday;
  b.tapHead(2);
  b.run(600);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  CHECK(b.r.behavior().exportState().interactionsToday == before);
}

TEST(CancelingTimerLeavesNoPettingSmile) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Running);
  b.run(6000);
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Off);
  b.run(300);
  const Expression e = b.r.behavior().face(b.now).expr;
  CHECK(e != Expression::Content && e != Expression::Happy);
}

TEST(TimerAlertAckByPetDoesNotStartPetting) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Running);
  b.run(5 * 60 * 1000 + 500);
  CHECK(b.r.status().timerState == TimerState::Alerting);
  const uint32_t pets = b.r.behavior().exportState().totalPets;
  b.run(3000, false, true);  // the hand on the back silences the alarm and stays there
  CHECK(b.r.status().timerState == TimerState::Off);
  CHECK(!b.r.behavior().face(b.now).blush);
  b.run(2000);
  CHECK(b.r.behavior().exportState().totalPets == pets);
}

TEST(RunningStopwatchAtNightKeepsTheRobotAwake) {
  Bot b;
  b.sec = 23 * 3600 + 30 * 60;
  b.r.setLight(0.0f, true);
  b.run(2000);
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.tapHeadSingle();  // start
  b.run(12 * 60 * 1000);
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  CHECK(b.r.status().activity == Activity::Idle || b.r.status().activity == Activity::Engaged);
}

TEST(AForgottenStopwatchDoesntKeepItUpAllNight) {  // update 27
  Bot b;
  b.sec = 23 * 3600 + 30 * 60;
  b.r.setLight(0.0f, true);
  b.run(2000);
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.tapHeadSingle();  // start, and forget it
  b.run(45 * 60 * 1000);
  CHECK(b.r.status().activity == Activity::Sleep);
  CHECK(b.r.status().uiMode == UiMode::Face);  // put away for the night...
  CHECK(b.r.ui().view(b.now, 0, 0).stopwatchRunning);  // ...still counting
}

TEST(StopwatchRunsPersistsAndCanRecordLap) {
  Bot b;
  b.tapHead(2); b.run(500);  // Clock
  b.tapHead(2); b.run(500);  // Timer setup
  b.tapHead(2); b.run(500);  // Stopwatch; empty timer setup is discarded
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.tapHeadSingle();         // start
  CHECK(b.r.ui().view(b.now, 12, 34).stopwatchRunning);
  b.run(1500);
  b.tapBackSingle();         // lap
  auto v = b.r.ui().view(b.now, 12, 34);
  CHECK(v.stopwatchLapVisible);
  CHECK(v.stopwatchLapMs >= 1000 && v.stopwatchLapMs <= 2500);
  b.tapHead(2);              // direct navigation to face while stopwatch keeps running
  b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Face);
  CHECK(b.r.ui().view(b.now, 12, 34).stopwatchRunning);
  b.tapHead(2); b.run(500);  // clock
  b.tapHead(2); b.run(500);  // timer view
  b.tapHead(2); b.run(500);  // stopwatch again
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.run(6000);               // running stopwatch stays visible despite idle
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.tapHeadSingle();         // stop
  CHECK(!b.r.ui().view(b.now, 12, 34).stopwatchRunning);
  b.holdHead();              // reset while stopped
  CHECK(b.r.ui().view(b.now, 12, 34).stopwatchElapsedMs == 0);
}

TEST(TwoEyesAreTwoSeparateDice) {
  Bot b;
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  int differ = 0;
  for (int i = 0; i < 12; ++i) {
    b.tapHeadSingle();
    const auto v = b.r.ui().view(b.now, 12, 34);
    CHECK(v.diceValue >= 1 && v.diceValue <= 6);
    CHECK(v.diceValue2 >= 1 && v.diceValue2 <= 6);
    differ += v.diceValue != v.diceValue2;
    b.run(300);
  }
  CHECK(differ >= 3);  // equal sometimes (1 in 6), different usually
}

TEST(DiceResultFadesButToolRemainsSelectedBriefly) {
  Bot b;
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.tapHeadSingle();
  auto v = b.r.ui().view(b.now, 12, 34);
  CHECK(v.toolResultVisible);
  CHECK(v.diceValue >= 1 && v.diceValue <= 6);
  b.run(2600);
  v = b.r.ui().view(b.now, 12, 34);
  CHECK(!v.toolResultVisible);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.run(2500);
  CHECK(b.r.status().uiMode == UiMode::Face);
}


TEST(CrossFamilyDoubleTapSwitchesDirectlyToFirstTool) {
  Bot b;
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.tapBack(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Clock);
}

TEST(StopwatchStoppedTimesOutButPreservesElapsedValue) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();  // start
  b.run(1200);
  b.tapHeadSingle();  // stop
  const uint32_t stopped = b.r.ui().view(b.now, 12, 34).stopwatchElapsedMs;
  CHECK(stopped >= 1000);
  b.run(5200);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.tapHead(2); b.run(500);  // clock
  b.tapHead(2); b.run(500);  // timer setup
  b.tapHead(2); b.run(500);  // stopwatch again
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  CHECK(b.r.ui().view(b.now, 12, 34).stopwatchElapsedMs == stopped);
}

TEST(TimerRunningIsNotOverwrittenWhenReenteringTimerTool) {
  Bot b;
  b.tapHead(2); b.run(500);
  b.tapHead(2); b.run(500);
  b.tapHeadSingle();
  b.holdHead();
  CHECK(b.r.status().timerState == TimerState::Running);
  b.tapHead(2); b.run(500); // clock
  b.tapHead(2); b.run(500); // timer view while existing timer runs
  CHECK(b.r.status().uiMode == UiMode::TimerSetup);
  CHECK(b.r.status().timerState == TimerState::Running);
  CHECK(b.r.ui().view(b.now, 12, 34).timerRunning);
}


TEST(ClockIdleTimeoutRestartsAfterInteraction) {
  Bot b;
  b.tapHead(2); b.run(500);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.run(3000);
  b.tapBackSingle();
  b.run(4000);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.run(1300);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(TimerAlertPreemptsOtherToolsAndAcknowledgementReturnsToFace) {
  Bot b;
  b.tapHead(2); b.run(500); // clock
  b.tapHead(2); b.run(500); // timer setup
  b.tapHeadSingle();        // 5 minutes
  b.holdHead();             // start timer
  CHECK(b.r.status().timerState == TimerState::Running);
  b.tapHead(2); b.run(500); // clock
  b.tapHead(2); b.run(500); // timer view while running
  b.tapHead(2); b.run(500); // stopwatch
  CHECK(b.r.status().uiMode == UiMode::Stopwatch);
  b.run(5 * 60 * 1000);
  CHECK(b.r.status().timerState == TimerState::Alerting);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.tapBack(2); b.run(500); // this gesture acknowledges; it must not enter Dice
  CHECK(b.r.status().timerState == TimerState::Off);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(CoinFlipCanBeRepeatedWithSingleHeadTap) {
  Bot b;
  b.tapBack(2); b.run(500); // Dice
  b.tapBack(2); b.run(500); // Coin flip
  CHECK(b.r.status().uiMode == UiMode::CoinFlip);
  b.tapHeadSingle();
  auto first = b.r.ui().view(b.now, 12, 34);
  CHECK(first.toolResultVisible);
  const uint32_t firstStart = first.toolAnimationStart;
  b.run(900);
  b.tapHeadSingle();
  auto second = b.r.ui().view(b.now, 12, 34);
  CHECK(second.toolResultVisible);
  CHECK(second.toolAnimationStart != firstStart);
  CHECK(b.r.status().uiMode == UiMode::CoinFlip);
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
