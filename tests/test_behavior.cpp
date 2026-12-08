// Mood, activity state machine and the event × state table (spec §2, §4, §10).
#include <initializer_list>

#include "TestHarness.h"
#include "behavior/BehaviorEngine.h"
#include "config/Config.h"

using namespace robot;

namespace {
BehaviorContext ctxAt(uint32_t now, int hour, int minute, bool dark, bool bright, bool timer = false) {
  BehaviorContext c;
  c.now = now;
  c.minuteOfDay = hour * 60 + minute;
  c.lightAvailable = true;
  c.darkLong = dark;
  c.brightLong = bright;
  c.timerActive = timer;
  return c;
}
void runFor(BehaviorEngine& b, BehaviorContext& c, uint32_t ms, uint32_t step = 1000) {
  for (uint32_t t = 0; t < ms; t += step) {
    c.now += step;
    b.update(c);
  }
}
void send(BehaviorEngine& b, BehaviorContext& c, EventType t, float intensity = 0.0f) {
  b.handle(makeEvent(t, c.now, intensity), c);
}
}  // namespace

TEST(MoodDecaysTowardsBaseline) {
  Mood m;
  m.reset(0.8f);
  m.add(0.6f, 0.0f, 0.0f, 1.0f);  // valence 0.8
  m.update(45000.0f, false, 1.0f); // one half-life
  CHECK_NEAR(m.valence, 0.5f, 0.02f);
}

TEST(MoodExpressionPriorities) {
  Mood m;
  m.reset(0.2f);
  CHECK(m.expression() == Expression::Sleepy);
  m.energy = 0.8f; m.valence = -0.5f; m.arousal = 0.7f;
  CHECK(m.expression() == Expression::Angry);
  m.valence = -0.35f; m.arousal = 0.3f;
  CHECK(m.expression() == Expression::Sad);
  m.valence = 0.5f; m.arousal = 0.7f;
  CHECK(m.expression() == Expression::Excited);
  m.valence = 0.35f; m.arousal = 0.4f;
  CHECK(m.expression() == Expression::Happy);
  m.valence = 0.0f; m.arousal = 0.2f;
  CHECK(m.expression() == Expression::Calm);
  m.arousal = 0.4f;
  CHECK(m.expression() == Expression::Neutral);
}

TEST(EnergyDrainsAwakeAndRestoresAsleep) {
  Mood m;
  m.reset(1.0f);
  m.update(10.0f * 3600000.0f, false, 1.0f);
  CHECK_NEAR(m.energy, 0.2f, 0.01f);
  m.update(5.0f * 3600000.0f, true, 1.0f);
  CHECK_NEAR(m.energy, 0.8f, 0.01f);
}

// ---- update 41: it goes to bed with you ---------------------------------------------------
// At night: the light off (~1 min) and nobody touching it for a minute → a yawn → asleep.
TEST(LightOffAtNightSleepsInAboutTwoMinutes) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, false, true);
  runFor(b, c, 20 * 60 * 1000);  // 23:30, the light on, nobody about: up
  CHECK(b.activity() == Activity::Idle);
  CHECK((b.whyAwake(c) & kAwakeNotSleepTime) != 0);
  c.brightLong = false;
  c.darkNight = true;            // switched off (dark ≥ 1 min)
  runFor(b, c, 2000);
  CHECK(b.activity() == Activity::DrowsySleep);
  runFor(b, c, cfg::kNightDarkDrowsyMs);
  CHECK(b.activity() == Activity::Sleep);
}

TEST(TouchedJustBeforeTheLightGoesOffItWaitsAMinute) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, false, false);
  c.darkNight = true;
  send(b, c, EventType::Pet);
  runFor(b, c, 50 * 1000);
  CHECK(b.activity() != Activity::DrowsySleep && b.activity() != Activity::Sleep);
  CHECK((b.whyAwake(c) & kAwakeRecentlyUsed) != 0);
  runFor(b, c, 15 * 1000);
  CHECK(b.activity() == Activity::DrowsySleep);
}

TEST(BeforeTwoTheLightOnKeepsItUpButDrowsyAfterMidnight) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, false, true);
  CHECK(!b.isSleepTime(c));
  runFor(b, c, 25 * 60 * 1000, 10000);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.face(c.now).sleepyLids < 0.05f);  // 23:30: not drowsy yet
  c.minuteOfDay = 30;                        // 00:30
  runFor(b, c, 60 * 60 * 1000, 10000);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.face(c.now).sleepyLids >= cfg::kBedtimeLids - 0.01f);  // lids a little down
  // and it yawns now and then
  BehaviorEngine b2;
  b2.begin(0, 1);
  BehaviorContext c2 = ctxAt(0, 0, 30, false, true);
  int yawns = 0;
  for (int i = 0; i < 600; ++i) {
    c2.now += 1000;
    b2.update(c2);
    if (b2.activeReaction() == ReactionKind::Yawn && b2.face(c2.now).expr == Expression::Yawn) {
      ++yawns;
      runFor(b2, c2, cfg::kDurYawn + 500, 100);
    }
  }
  CHECK(yawns >= 3 && yawns <= 12);
}

TEST(AfterTwoItSleepsWhateverTheLightAndWhoeverIsUp) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 2, 10, false, true);  // 02:10, the light on
  CHECK(b.isSleepTime(c));
  for (int i = 0; i < 9; ++i) {  // someone moving about in front of the camera
    b.handle(makeEvent(EventType::PersonMoved, c.now, 1.0f, 0.1f, 0.0f), c);
    runFor(b, c, 60 * 1000);
  }
  CHECK(b.activity() == Activity::DrowsySleep);
  runFor(b, c, 90 * 1000 + 1000);
  CHECK(b.activity() == Activity::Sleep);
  runFor(b, c, 3 * 3600 * 1000, 10000);  // and it stays asleep with the light on
  CHECK(b.activity() == Activity::Sleep);
}

TEST(InTheDarkAtNightItDoesntWaitForTheRoomToBeEmpty) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, true, false);
  c.darkNight = true;
  for (int i = 0; i < 3; ++i) {  // someone tossing in bed, seen by the camera
    b.handle(makeEvent(EventType::PersonMoved, c.now, 0.0f, 0.1f, 0.0f), c);
    runFor(b, c, 60 * 1000);
  }
  CHECK(b.activity() == Activity::DrowsySleep || b.activity() == Activity::Sleep);
}

TEST(LightBackOnWhileDozingOffAtElevenWakesItAgain) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, true, false);
  c.darkNight = true;
  runFor(b, c, 62 * 1000);
  CHECK(b.activity() == Activity::DrowsySleep);
  c.darkNight = false;
  c.darkLong = false;
  c.brightLong = true;
  c.lightOn = true;
  runFor(b, c, 1000);
  CHECK(b.activity() == Activity::Idle);
}

TEST(AClockThatLostItsPowerHasNoNightRules) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, false, true);
  c.clockKnown = false;  // the time it shows may be anything
  CHECK(!BehaviorEngine::night(c));
  CHECK(!b.isSleepTime(c));
  runFor(b, c, 30 * 60 * 1000);
  CHECK(b.activity() == Activity::Idle);
  CHECK((b.whyAwake(c) & kAwakeNotSleepTime) != 0);
  c.darkLong = true;  // the light sensor still puts it to sleep
  c.brightLong = false;
  runFor(b, c, 90 * 1000 + 2000);
  CHECK(b.activity() == Activity::Sleep);
}

TEST(WhyAwakeNamesWhatKeepsItUp) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, true, false, true);  // night, dark, a timer running
  runFor(b, c, 10 * 60 * 1000);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.whyAwake(c) == kAwakeTimer);
  send(b, c, EventType::Tap);
  CHECK((b.whyAwake(c) & kAwakeRecentlyUsed) != 0);
  c.timerActive = false;
  runFor(b, c, 60 * 1000 + 1000);  // the light off at night: a minute is enough
  CHECK(b.activity() == Activity::DrowsySleep);
  CHECK(b.whyAwake(c) == 0);
}

TEST(TimerBlocksSleep) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, true, false, true);
  runFor(b, c, 20 * 60 * 1000);
  CHECK(b.activity() == Activity::Idle);
}

TEST(MusicKeepsRobotFromFallingAsleep) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 30, true, false);
  b.forceActivity(Activity::DrowsySleep, 0);
  send(b, c, EventType::MusicStarted, 120.0f);
  runFor(b, c, 5 * 60 * 1000);
  CHECK(b.activity() == Activity::DrowsySleep);
  send(b, c, EventType::MusicStopped);
  runFor(b, c, 2 * 60 * 1000 + 2000);
  CHECK(b.activity() == Activity::Sleep);
}

TEST(FaceWhileDeepAsleepDoesNothing) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 2, 0, true, false);
  b.forceActivity(Activity::Sleep, 0);
  b.handle(makeEvent(EventType::FaceSeen, c.now, 0.2f, 0.0f, 0.0f), c);
  CHECK(b.activity() == Activity::Sleep);
}

TEST(GreetingReplacesOnlyItsOwnTapSound) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 9, 0, false, true);
  runFor(b, c, 2000);
  SoundRequest s;
  while (b.popSound(s)) {}
  b.handle(makeEvent(EventType::Pet, c.now), c);  // greeting on the first pet of the day
  int n = 0;
  bool greetingSound = false;
  while (b.popSound(s)) {
    ++n;
    greetingSound = greetingSound || s.id == SoundId::Wake || s.id == SoundId::Trill;
  }
  CHECK(n == 1);
  CHECK(greetingSound);
}

TEST(LampAtNightDoesNotWake) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 2, 0, false, true);
  b.forceActivity(Activity::Sleep, 0);
  runFor(b, c, 60 * 60 * 1000, 10000);
  CHECK(b.activity() == Activity::Sleep);
}

TEST(HigherPriorityInterruptsLowerNot) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 12, 0, false, true);
  send(b, c, EventType::StrongHit, 4.0f);
  CHECK(b.activeReaction() == ReactionKind::StrongHit);
  send(b, c, EventType::PersonMoved, 1.0f);  // lower priority: must not interrupt
  CHECK(b.activeReaction() == ReactionKind::StrongHit);
  c.now += 100;
  send(b, c, EventType::TimerFinished);       // lower than strong hit
  CHECK(b.activeReaction() == ReactionKind::StrongHit);
}

TEST(RepeatedHitsMakeAngerLast) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 12, 0, false, true);
  send(b, c, EventType::StrongHit, 4.0f);
  runFor(b, c, 3000, 100);
  CHECK(b.face(c.now).expr != Expression::Angry);  // one hit: brief anger only
  send(b, c, EventType::StrongHit, 4.0f);
  runFor(b, c, 3000, 100);
  CHECK(b.face(c.now).expr == Expression::Angry);  // second hit: anger lingers (mood)
  for (int i = 0; i < 3; ++i) send(b, c, EventType::Pet);
  runFor(b, c, 2000, 100);
  CHECK(b.mood().valence > -0.4f);  // petting melts it
}

TEST(TooManyTapsGetAnnoying) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 12, 0, false, true);
  ReactionKind last = ReactionKind::None;
  for (int i = 0; i < 10; ++i) {
    c.now += 1100;
    b.update(c);
    send(b, c, EventType::Tap);
    last = b.activeReaction();
  }
  CHECK(last == ReactionKind::Annoyed);
}

TEST(EngagedReturnsToIdle) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 12, 0, false, true);
  send(b, c, EventType::Tap);
  CHECK(b.activity() == Activity::Engaged);
  runFor(b, c, 11000);
  CHECK(b.activity() == Activity::Idle);
}

TEST(NightSoundsAreQuiet) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 23, 10, false, true);
  send(b, c, EventType::StrongHit, 4.0f);
  SoundRequest s;
  CHECK(b.popSound(s));
  CHECK(s.volume <= cfg::kVolumeQuiet + 0.01f);
}

TEST(MusicTempoMovesTheBounceOnly) {
  BehaviorEngine b;
  BehaviorContext c = ctxAt(1000, 15, 0, false, true);
  b.update(c);
  // no music yet: a tempo update means nothing
  b.handle(makeEvent(EventType::MusicTempo, c.now - 100, 128.0f), c);
  CHECK(b.face(c.now).bounceBpm == 0.0f);
  send(b, c, EventType::MusicStarted, 100.0f);
  runFor(b, c, 2000, 100);
  CHECK_NEAR(b.face(c.now).bounceBpm, 100.0f, 0.01f);
  CHECK(b.face(c.now).bounceBeatAt == 0);  // no beat heard yet: free-running bounce
  const uint32_t beat = c.now - 80;
  b.handle(makeEvent(EventType::MusicTempo, beat, 128.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 128.0f, 0.01f);
  CHECK(b.face(c.now).bounceBeatAt == beat);
  runFor(b, c, 5000, 100);                 // no fresh beat for a while → back to free-running
  CHECK(b.face(c.now).bounceBeatAt == 0);
  CHECK_NEAR(b.face(c.now).bounceBpm, 128.0f, 0.01f);
}

TEST(HighPointOfTheSongBouncesFaster) {
  BehaviorEngine b;
  BehaviorContext c = ctxAt(1000, 15, 0, false, true);
  b.update(c);
  send(b, c, EventType::MusicStarted, 70.0f);
  runFor(b, c, 2000, 100);
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 70.0f, 0.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 70.0f, 0.01f);
  const float calmAmp = b.face(c.now).bounceAmp;
  // high point: every beat (140), same size
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 70.0f, 1.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 140.0f, 0.01f);
  CHECK_NEAR(b.face(c.now).bounceAmp, calmAmp, 0.01f);
  // a song at 100: 200 would only shake — same speed, a bigger bounce instead
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 100.0f, 1.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 100.0f, 0.01f);
  CHECK(b.face(c.now).bounceAmp > calmAmp);
  // calm again
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 70.0f, 0.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 70.0f, 0.01f);
  // a new song starts calm
  send(b, c, EventType::MusicStopped);
  send(b, c, EventType::MusicStarted, 70.0f);
  CHECK_NEAR(b.face(c.now).bounceBpm, 70.0f, 0.01f);
}


// Update 40: a song near the speed limit (2 × 80 = 160) wobbles a little in the measured tempo;
// the high point doesn't flip between "twice as fast" and "bigger" with every wobble.
TEST(NearTheSpeedLimitTheHighPointDoesntFlip) {
  BehaviorEngine b;
  BehaviorContext c = ctxAt(1000, 15, 0, false, true);
  b.update(c);
  send(b, c, EventType::MusicStarted, 79.5f);
  runFor(b, c, 2000, 100);
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 79.5f, 1.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 159.0f, 0.01f);  // twice as fast
  for (float wobble : {80.6f, 79.8f, 81.2f, 80.1f}) {
    b.handle(makeEvent(EventType::MusicTempo, c.now - 50, wobble, 1.0f), c);
    CHECK_NEAR(b.face(c.now).bounceBpm, 2.0f * wobble, 0.01f);  // still twice as fast
  }
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 88.0f, 1.0f), c);  // a real change: 176
  CHECK_NEAR(b.face(c.now).bounceBpm, 88.0f, 0.01f);  // → the bigger bounce instead
  // the other way round: starting just above the limit, it stays big through the wobble
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 81.0f, 0.0f), c);
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 81.0f, 1.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 81.0f, 0.01f);
  b.handle(makeEvent(EventType::MusicTempo, c.now - 50, 79.6f, 1.0f), c);
  CHECK_NEAR(b.face(c.now).bounceBpm, 79.6f, 0.01f);
}

// ------------------------------------------------ sleep & waking (update 16) --
namespace {
// Asleep since 23:30 (dark room, light sensor): a night's sleep.
void nightSleep(BehaviorEngine& b, BehaviorContext& c) {
  c = ctxAt(1000, 23, 30, true, false);
  runFor(b, c, 1000);
  b.forceActivity(Activity::Sleep, c.now);
  runFor(b, c, 2000);
  CHECK(b.sleepKind() == SleepKind::Night);
}
}  // namespace

// Update 41: up after 8 hours, light or no light (before, a dark room kept it asleep 12 h).
TEST(MorningWakeIsAfterEightHoursWideAwake) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(1000, 22, 0, false, true);
  runFor(b, c, 40 * 60 * 1000, 10000);  // up for a while (not just switched on)
  c = ctxAt(c.now, 23, 30, true, false);
  b.forceActivity(Activity::Sleep, c.now);
  runFor(b, c, 2000);
  CHECK(b.sleepKind() == SleepKind::Night);
  b.setEnergy(0.4f);
  runFor(b, c, 7 * 3600 * 1000 + 50 * 60 * 1000, 60000);  // 7 h 50 min, the room still dark
  c.minuteOfDay = 7 * 60 + 20;
  CHECK(b.activity() == Activity::Sleep);
  for (int i = 0; i < 15 * 60 && b.activity() == Activity::Sleep; ++i) runFor(b, c, 1000);  // 8 h
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.mood().energy > 0.95f);                          // full of beans
  CHECK(b.wakeMood() == WakeMood::Drowsy);                 // a yawn and a stretch…
  runFor(b, c, 12 * 1000, 100);
  CHECK(b.wakeMood() == WakeMood::None);                   // …but up in seconds, not half a minute
  c.darkLong = false;                                      // a bright morning:
  c.brightLong = true;
  runFor(b, c, 20 * 60 * 1000, 1000);                      // it doesn't doze off again
  CHECK(b.activity() == Activity::Idle || b.activity() == Activity::Engaged);
}

TEST(AtNightOnlyAPetWakesIt) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 2 * 3600 * 1000, 60000);
  send(b, c, EventType::Tap);
  CHECK(b.activity() == Activity::Sleep);
  send(b, c, EventType::Tickle);
  CHECK(b.activity() == Activity::Sleep);
  c.darkLong = false;  // the light on (a trip to the bathroom)
  c.darkNight = false;
  c.lightOn = true;
  c.brightLong = true;
  c.minuteOfDay = 3 * 60;
  runFor(b, c, 10 * 60 * 1000, 1000);
  CHECK(b.activity() == Activity::Sleep);
  send(b, c, EventType::Pet);
  CHECK(b.activity() == Activity::Idle);
}

TEST(PettedAtThreeItsStillTheNight) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3 * 3600 * 1000 + 30 * 60 * 1000, 60000);
  c.minuteOfDay = 3 * 60;
  b.setEnergy(0.6f);
  send(b, c, EventType::Pet);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.mood().energy < 0.9f);  // not the morning's full energy
  runFor(b, c, 4 * 60 * 1000, 1000);
  CHECK(b.activity() == Activity::DrowsySleep || b.activity() == Activity::Sleep);  // back to sleep
}

TEST(PettedAtSevenAfterSixHoursItsTheMorning) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  b.setEnergy(0.6f);
  runFor(b, c, 6 * 3600 * 1000 + 30 * 60 * 1000, 60000);
  c.minuteOfDay = 7 * 60;
  c.darkLong = false;
  c.darkNight = false;
  send(b, c, EventType::Pet);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.mood().energy > 0.95f);
  runFor(b, c, 15 * 60 * 1000, 1000);
  CHECK(b.activity() == Activity::Idle || b.activity() == Activity::Engaged);
}

TEST(NoLightSensorWakesInTheMorningAndStaysUp) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  c.lightAvailable = false;
  c.darkLong = false;
  c.minuteOfDay = 6 * 60 + 40;
  runFor(b, c, 7 * 3600 * 1000 + 60000, 60000);  // 7 h after 23:30, night over
  CHECK(b.activity() == Activity::Idle);
  runFor(b, c, 10 * 60 * 1000, 1000);  // nobody comes: it doesn't go back to sleep for hours
  CHECK(b.activity() == Activity::Idle || b.activity() == Activity::Engaged);
}

TEST(GoodWakeIsDrowsyThenOpensItsEyes) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3600 * 1000, 60000);
  send(b, c, EventType::Pet);  // woken gently
  CHECK(b.activity() == Activity::Idle);
  runFor(b, c, 5000, 100);
  CHECK(b.face(c.now).sleepyLids >= cfg::kWakeLids - 0.01f);  // half-open eyes
  runFor(b, c, 9000, 100);                                     // 14 s
  CHECK(b.face(c.now).sleepyLids >= cfg::kWakeLids - 0.01f);
  runFor(b, c, 8000, 100);                                     // 22 s: opening
  const float mid = b.face(c.now).sleepyLids;
  CHECK(mid > 0.05f && mid < cfg::kWakeLids - 0.05f);
  runFor(b, c, 9000, 100);                                     // 31 s: wide awake
  CHECK(b.face(c.now).sleepyLids < 0.05f);
  CHECK(b.wakeMood() == WakeMood::None);
}

TEST(KnockAtNightWakesItCrossUntilPetted) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3600 * 1000, 60000);
  send(b, c, EventType::StrongHit, 4.0f);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.face(c.now).expr == Expression::Surprised);  // "OoO!"
  runFor(b, c, 2000, 100);
  FaceDirective d = b.face(c.now);
  CHECK(d.expr == Expression::Angry);            // as cross as it gets…
  CHECK(d.sleepyLids >= cfg::kUpsetLids - 0.01f);  // …and sleepy
  CHECK(d.gazeOverride);                          // sulking: looking away
  runFor(b, c, 20000, 100);
  CHECK(b.wakeMood() == WakeMood::Upset);         // nobody pets it: stays cross
  bool hmph = false;
  SoundRequest snd;
  while (b.popSound(snd)) hmph = hmph || snd.id == SoundId::Hmph;
  CHECK(hmph);
  // two short strokes (2 s each) make up for it
  for (int k = 0; k < 2; ++k) {
    c.backDown = true;
    runFor(b, c, 2100, 100);
    c.backDown = false;
    runFor(b, c, 1500, 100);
  }
  CHECK(b.wakeMood() == WakeMood::Drowsy);  // made up, still sleepy…
  CHECK(b.face(c.now).expr != Expression::Angry);
  runFor(b, c, 14000, 100);                 // …10 s more, then the eyes open
  CHECK(b.wakeMood() == WakeMood::None);
  CHECK(b.face(c.now).sleepyLids < 0.05f);
}

TEST(OneLongPetCountsLikeTwoShortOnes) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3600 * 1000, 60000);
  send(b, c, EventType::StrongShake);
  runFor(b, c, 2000, 100);
  CHECK(b.wakeMood() == WakeMood::Upset);
  c.headDown = true;
  runFor(b, c, 2000, 100);
  CHECK(b.wakeMood() == WakeMood::Upset);  // half way: grumpy now, not furious
  CHECK(b.face(c.now).expr == Expression::Grumpy || b.face(c.now).expr == Expression::Angry);
  runFor(b, c, 2200, 100);
  c.headDown = false;
  runFor(b, c, 200, 100);
  CHECK(b.wakeMood() == WakeMood::Drowsy);
}

TEST(CrossTooLongIsNoLongerSleepy) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3600 * 1000, 60000);
  send(b, c, EventType::LightHit);
  runFor(b, c, 31000, 100);
  CHECK(b.wakeMood() == WakeMood::Upset);
  runFor(b, c, 4000, 100);
  CHECK(b.face(c.now).sleepyLids < 0.05f);  // wide awake now — and still cross
  CHECK(b.face(c.now).expr == Expression::Angry);
  c.backDown = true;                        // petting only calms it; no sleepy phase after
  runFor(b, c, 4500, 100);
  c.backDown = false;
  runFor(b, c, 200, 100);
  CHECK(b.wakeMood() == WakeMood::None);
}

TEST(CrossCalmsDownByItselfInAboutFiveMinutes) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3600 * 1000, 60000);
  send(b, c, EventType::StrongHit, 4.0f);
  runFor(b, c, 4 * 60 * 1000, 1000);
  CHECK(b.wakeMood() == WakeMood::Upset);
  runFor(b, c, 70 * 1000, 1000);
  CHECK(b.wakeMood() == WakeMood::None);
}

TEST(GentleShakeOnlyStirs) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 3600 * 1000, 60000);
  send(b, c, EventType::GentleShake);
  CHECK(b.activity() == Activity::Sleep);
  CHECK(b.face(c.now).stir);
}

TEST(WokenInTheNightGetsSleepySooner) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c;
  nightSleep(b, c);
  runFor(b, c, 2 * 3600 * 1000, 60000);  // 01:30
  send(b, c, EventType::Pet);
  runFor(b, c, 3 * 60 * 1000, 1000);
  CHECK(b.activity() == Activity::DrowsySleep || b.activity() == Activity::Sleep);  // not 8 min, ~2
}

TEST(DarkNapEndsWhenTheLightComesOn) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 14, 0, true, false);
  runFor(b, c, 13 * 60 * 1000 + 2000);
  CHECK(b.activity() == Activity::Sleep);  // dark + nobody around → a nap, even at 14:00
  CHECK(b.sleepKind() == SleepKind::DarkNap);
  runFor(b, c, 3 * 3600 * 1000, 60000);  // no time limit while it's dark
  CHECK(b.activity() == Activity::Sleep);
  c.darkLong = false;
  c.lightOn = true;  // you're back
  runFor(b, c, 1000);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.wakeMood() == WakeMood::Drowsy);
}

TEST(TiredNapIsShortAndLight) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 15, 0, false, true);
  b.setEnergy(0.05f);  // exhausted, in a bright room
  runFor(b, c, 10 * 60 * 1000 + 2000);
  CHECK(b.activity() == Activity::Sleep);
  CHECK(b.sleepKind() == SleepKind::TiredNap);
  CHECK(b.napWatching());  // the camera keeps a slow watch
  b.handle(makeEvent(EventType::FaceSeen, c.now, 0.2f, 0.3f, -0.2f), c);
  CHECK(b.activity() == Activity::Idle);  // someone came: up
  CHECK(b.wakeMood() == WakeMood::Drowsy);
  // left alone, a tired nap ends by itself after 45 min
  BehaviorEngine b2;
  b2.begin(0, 1);
  BehaviorContext c2 = ctxAt(0, 15, 0, false, true);
  b2.setEnergy(0.05f);
  runFor(b2, c2, 10 * 60 * 1000 + 2000);
  CHECK(b2.activity() == Activity::Sleep);
  runFor(b2, c2, 44 * 60 * 1000, 10000);
  CHECK(b2.activity() == Activity::Sleep);
  runFor(b2, c2, 2 * 60 * 1000, 10000);
  CHECK(b2.activity() != Activity::Sleep);
}

TEST(NoNapWhileSomeoneIsAround) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 15, 0, false, true);
  b.setEnergy(0.05f);
  for (int i = 0; i < 20; ++i) {  // 20 min, someone moving about now and then
    runFor(b, c, 60 * 1000, 1000);
    b.handle(makeEvent(EventType::PersonMoved, c.now, 0.0f, 0.2f, 0.0f), c);
  }
  CHECK(b.activity() != Activity::Sleep && b.activity() != Activity::DrowsySleep);
}

TEST(NapWokenRudelyJustGrumbles) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 14, 0, true, false);
  runFor(b, c, 13 * 60 * 1000 + 2000);
  CHECK(b.activity() == Activity::Sleep);
  send(b, c, EventType::StrongHit, 4.0f);
  CHECK(b.face(c.now).expr == Expression::Surprised);
  runFor(b, c, 1200, 100);
  CHECK(b.face(c.now).expr == Expression::Angry);  // one grumble…
  CHECK(b.wakeMood() != WakeMood::Upset);          // …not the night's long sulk
  runFor(b, c, 15000, 100);
  CHECK(b.wakeMood() == WakeMood::None);
  CHECK(b.face(c.now).expr != Expression::Angry);
}

// ---- update 42: the test hooks of the serial console ---------------------------------------
TEST(TestHooksPretendSleepAndIdleTime) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(1000, 2, 30, false, true);  // 02:30, the light on
  b.setTestMode(true, c.now);
  runFor(b, c, 2000);
  CHECK(b.activity() == Activity::Idle);
  b.debugIdle(10 * 60 * 1000, c.now);  // "nobody touched it for 10 minutes"
  runFor(b, c, 2000);
  CHECK(b.activity() == Activity::DrowsySleep);
  runFor(b, c, 92 * 1000);
  CHECK(b.activity() == Activity::Sleep);
  CHECK(b.debugAddSleep(0));
  b.setEnergy(0.5f);
  CHECK(b.debugAddSleep(8UL * 3600UL * 1000UL));  // "it has slept 8 hours"
  runFor(b, c, 1000);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.mood().energy > 0.95f);
  CHECK(!b.debugAddSleep(1000));  // awake: nothing to add to
}

TEST(TestModeHasNoMeals) {
  BehaviorEngine b;
  BehaviorContext c = ctxAt(1000, 12, 0, false, true);
  b.begin(c.now, 3);
  b.setTestMode(true, c.now);
  c.minuteOfDay = b.mealMinute(MealKind::Lunch) + 2;
  runFor(b, c, 60 * 1000);
  CHECK(b.routine() == Routine::None);
  b.setTestMode(false, c.now);
  runFor(b, c, 60 * 1000);
  CHECK(b.routine() == Routine::Meal);
}

// Update 51: the eyes came late — the person's place reached them only twice a second. Now every
// camera frame (PersonTrack) moves the eyes that are already on the person, with no reaction.
TEST(EyesOnSomeoneFollowEveryCameraFrame) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = ctxAt(0, 15, 0, false, true);  // the afternoon, the light on
  runFor(b, c, 2000);
  // nobody known yet: a lone PersonTrack changes nothing
  b.handle(makeEvent(EventType::PersonTrack, c.now, 0.0f, 0.8f, 0.0f), c);
  CHECK(!b.face(c.now).gazeOverride || std::fabs(b.face(c.now).gazeX - 0.8f) > 0.3f);
  b.handle(makeEvent(EventType::PersonMoved, c.now, 1.0f, 0.1f, 0.0f), c);
  runFor(b, c, 100);
  CHECK(b.face(c.now).gazeOverride);
  CHECK_NEAR(b.face(c.now).gazeX, 0.1f, 0.05f);
  for (int i = 1; i <= 5; ++i) {  // walking to the right, one frame every 66 ms
    c.now += 66;
    b.handle(makeEvent(EventType::PersonTrack, c.now, 0.0f, 0.1f + 0.1f * i, 0.0f), c);
    b.update(c);
    CHECK_NEAR(b.face(c.now).gazeX, 0.1f + 0.1f * i, 0.02f);
  }
}
