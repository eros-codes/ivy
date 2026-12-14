// Daily routine: meals (+ brushing teeth), the bath every second evening, the drawing hobby.
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <string>

#include "TestHarness.h"
#include "behavior/BehaviorEngine.h"
#include "config/Config.h"
#include "Robot.h"
#include "display/FaceRenderer.h"
#include "voice/VoiceCommands.h"

using namespace robot;

namespace {
BehaviorContext day(uint32_t now, int minute = 12 * 60) {
  BehaviorContext c;
  c.now = now;
  c.minuteOfDay = minute;
  c.lightAvailable = true;
  c.brightLong = true;
  return c;
}

// Steps 100 ms at a time; counts sounds and haptics on the way.
struct Run {
  int chomps = 0, yums = 0, burps = 0, scrubs = 0, sparkles = 0, sings = 0;
  int doubleBuzz = 0;
  void step(BehaviorEngine& b, BehaviorContext& c, int n = 1) {
    for (int i = 0; i < n; ++i) {
      c.now += 100;
      b.update(c);
      SoundRequest s;
      while (b.popSound(s)) {
        chomps += s.id == SoundId::Chomp;
        yums += s.id == SoundId::Yum;
        burps += s.id == SoundId::Burp;
        scrubs += s.id == SoundId::Scrub;
        sparkles += s.id == SoundId::Sparkle;
        sings += s.id == SoundId::Sing;
      }
      HapticId h;
      while (b.popHaptic(h)) doubleBuzz += h == HapticId::DoubleBuzz;
    }
  }
};

// Awake, greeted, nothing pending.
void settled(BehaviorEngine& b, BehaviorContext& c) {
  b.begin(c.now, 7);
  b.handle(makeEvent(EventType::Tap, c.now), c);
  Run r;
  r.step(b, c, 50);
}

// Lets it sleep through the night and wake up at `wakeMinute`.
void nightThenWake(BehaviorEngine& b, BehaviorContext& c, int wakeMinute) {
  c.minuteOfDay = 23 * 60 + 30;
  b.forceActivity(Activity::Sleep, c.now);
  c.lightAvailable = false;
  Run r;
  r.step(b, c, 10);
  c.minuteOfDay = wakeMinute;
  c.now += cfg::kNightSleepMs + 60000;
  b.update(c);
}
}  // namespace

// ---- update 28: the meals / bath review -------------------------------------------------
TEST(NoMealsOrBathByAClockThatLostItsPower) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  c.minuteOfDay = b.mealMinute(MealKind::Lunch) + 5;
  c.clockKnown = false;  // the time it shows may be anything
  Run r;
  r.step(b, c, 600);
  CHECK(b.routine() == Routine::None);
  c.clockKnown = true;  // set again: lunch
  r.step(b, c, 20);
  CHECK(b.routine() == Routine::Meal);
}

TEST(NoDinnerOrBathStartsInTheNight) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.onNewDay(c, 2);                  // a bath is due today
  nightThenWake(b, c, 11 * 60 + 30); // a late morning: dinner ~22:30, the bath ~23:30
  CHECK(b.bathMinute() >= 23 * 60);
  c.lightAvailable = true;
  c.brightLong = true;
  Run r;
  c.minuteOfDay = 23 * 60 + 10;  // dinner due (40 min late) — but it's night
  r.step(b, c, 30);
  CHECK(b.routine() == Routine::None);
  CHECK(b.mealDoneToday(MealKind::Dinner));  // skipped, not waiting
  c.minuteOfDay = b.bathMinute() + 5;
  r.step(b, c, 30);
  CHECK(b.routine() == Routine::None);
}

TEST(AMealWaitsWhileItDoesWhatYouAsked) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.handle(makeEvent(EventType::VoiceCommand, c.now, static_cast<float>(VoiceCommand::Read), 0.4f), c);
  c.minuteOfDay = b.mealMinute(MealKind::Lunch) + 2;
  Run r;
  r.step(b, c, 100);
  CHECK(b.solo() == Solo::Reading);  // still reading, as asked
  CHECK(b.routine() == Routine::None);
  b.handle(makeEvent(EventType::Tap, c.now), c);  // done reading
  r.step(b, c, 50);
  CHECK(b.routine() == Routine::Meal);  // now lunch
}

TEST(ALongDarkNapDoesntMoveTheMeals) {
  BehaviorEngine b;
  BehaviorContext c = day(1000, 10 * 60);
  settled(b, c);
  c.darkLong = true;  // nobody home all day, the room dark
  c.brightLong = false;
  b.forceActivity(Activity::Sleep, c.now);
  Run r;
  r.step(b, c, 10);
  c.now += 7UL * 3600UL * 1000UL;
  c.minuteOfDay = 17 * 60;  // back at five: the light comes on
  c.darkLong = false;
  c.lightOn = true;
  c.brightLong = true;
  r.step(b, c, 5);
  CHECK(b.activity() == Activity::Idle);
  CHECK(b.wakeMinute() < 0);  // the meals keep their usual times (no breakfast at 17:30)
  CHECK(std::abs(b.mealMinute(MealKind::Dinner) - 20 * 60) <= 15);
}

TEST(SwitchedOffOvernightItStillKnowsItsANewDay) {
  PersistentState saved;
  {
    Robot r;
    r.begin(1000, 5);
    r.setCalendarDay(9802);
    uint32_t now = 1000;
    for (int i = 0; i < 100; ++i) r.tick(now += 10, 18 * 3600);
    r.postEvent(makeEvent(EventType::Pet, now));  // greeted today
    for (int i = 0; i < 100; ++i) r.tick(now += 10, 18 * 3600 + 2);
    saved = r.persistentState();
    CHECK(saved.greetedToday == 1);
    CHECK(saved.calendarDay == 9802);
  }
  Robot r;  // switched off at 18:00, on again at 9 the next morning
  r.begin(500, 6);
  r.restoreState(saved);
  r.setCalendarDay(9803);
  uint32_t now = 500;
  for (int i = 0; i < 10; ++i) r.tick(now += 10, 9 * 3600);
  const PersistentState s = r.persistentState();
  CHECK(s.dayIndex == saved.dayIndex + 1);
  CHECK(s.greetedToday == 0);  // a morning greeting again
  CHECK(s.calendarDay == 9803);
}

TEST(AClockSetBackwardsIsntANewDay) {
  Robot r;
  r.begin(1000, 5);
  r.setCalendarDay(9803);
  uint32_t now = 1000;
  for (int i = 0; i < 10; ++i) r.tick(now += 10, 10 * 3600);
  const uint32_t days = r.persistentState().dayIndex;
  r.setCalendarDay(9802);  // T= with yesterday's date
  for (int i = 0; i < 10; ++i) r.tick(now += 10, 10 * 3600);
  CHECK(r.persistentState().dayIndex == days);
}

TEST(OlderSavesStillLoad) {  // the date took two bytes that were reserved
  PersistentState old;
  old.calendarDay = 0;
  CHECK(old.valid());
  // update 38 appended the birthday: a 28-byte save from before still loads, birthday unknown
  CHECK(sizeof(PersistentState) == 44);  // update 54: + hurt, scar
  CHECK(PersistentState::kSizeUpdate28 == 28);
  PersistentState before;
  before.affection = 0.7f;
  before.dayIndex = 12;
  before.calendarDay = 9800;
  unsigned char blob[36];
  std::memset(blob, 0xEE, sizeof(blob));  // whatever follows in flash isn't read
  std::memcpy(blob, &before, 28);
  PersistentState got;
  CHECK(PersistentState::load(blob, 28, got));
  CHECK(got.affection == 0.7f && got.dayIndex == 12 && got.calendarDay == 9800);
  CHECK(got.birthdayMonth == 0 && got.birthdayDay == 0 && got.birthdayFlags == 0 && got.partyDay == 0);
  CHECK(!PersistentState::load(blob, 30, got));  // any other size: not ours
}

TEST(MealTimesFollowTheMorningWake) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  b.begin(c.now, 3);
  // no morning seen: the default times, give or take 15 minutes
  CHECK(std::abs(b.mealMinute(MealKind::Breakfast) - 8 * 60) <= 15);
  CHECK(std::abs(b.mealMinute(MealKind::Lunch) - (13 * 60 + 30)) <= 15);
  CHECK(std::abs(b.mealMinute(MealKind::Dinner) - 20 * 60) <= 15);
  nightThenWake(b, c, 7 * 60);
  CHECK(b.activity() == Activity::Idle);  // up in the morning
  CHECK(b.wakeMinute() == 7 * 60);
  CHECK(std::abs(b.mealMinute(MealKind::Breakfast) - (7 * 60 + 25)) <= 10);  // update 41
  CHECK(std::abs(b.mealMinute(MealKind::Lunch) - (12 * 60 + 30)) <= 15);
  CHECK(std::abs(b.mealMinute(MealKind::Dinner) - 18 * 60) <= 15);
  // a nap later on doesn't move them
  const int lunch = b.mealMinute(MealKind::Lunch);
  c.minuteOfDay = 14 * 60;
  b.forceActivity(Activity::Sleep, c.now);
  Run r;
  r.step(b, c, 10);
  c.now += cfg::kTiredNapMaxMs + 60000;
  b.update(c);
  CHECK(b.wakeMinute() == 7 * 60);
  CHECK(b.mealMinute(MealKind::Lunch) == lunch);
}

TEST(TheTimesChangeAlittleEveryDay) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  b.begin(c.now, 11);
  bool differs = false;
  const int first = b.mealMinute(MealKind::Lunch);
  for (int d = 0; d < 10; ++d) {
    b.onNewDay(c);
    differs |= b.mealMinute(MealKind::Lunch) != first;
    CHECK(std::abs(b.mealMinute(MealKind::Lunch) - (13 * 60 + 30)) <= 15);
  }
  CHECK(differs);
}

TEST(EatsLunchByItselfThenBrushesTeeth) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  CHECK(b.routine() == Routine::None);
  c.minuteOfDay = b.mealMinute(MealKind::Lunch);
  Run r;
  r.step(b, c);
  CHECK(b.routine() == Routine::Meal);
  CHECK(b.currentMeal() == MealKind::Lunch);
  const int dish = static_cast<int>(b.currentDish());
  CHECK(dish >= 4 && dish <= 6);  // kabab, noodles or burger
  CHECK(b.face(c.now).routine == RoutinePhase::Eat);
  CHECK(b.face(c.now).foodLeft > 0.99f);

  const uint32_t start = c.now;
  float lastLeft = 1.0f;
  bool shrank = false, bob = false, brushed = false;
  while (b.routine() != Routine::None && c.now - start < 200000) {
    r.step(b, c);
    const FaceDirective d = b.face(c.now);
    if (d.routine == RoutinePhase::Eat) {
      CHECK(d.foodLeft <= lastLeft + 1e-4f);  // never grows back
      shrank |= d.foodLeft < lastLeft;
      lastLeft = d.foodLeft;
      bob |= d.biteAt != 0;
    }
    brushed |= d.routine == RoutinePhase::Brush;
  }
  const uint32_t took = c.now - start;
  CHECK(took >= 60000 && took <= 120000);  // 1–2 minutes
  CHECK(shrank && bob && brushed);
  CHECK(r.chomps >= static_cast<int>(cfg::kMealBitesMin) && r.chomps <= static_cast<int>(cfg::kMealBitesMax));
  CHECK(r.yums == 1);
  CHECK(r.scrubs >= 1);
  CHECK(r.sparkles == 1);
  CHECK(b.mealDoneToday(MealKind::Lunch));
  CHECK(b.sleepyAfterLunch(c.now));  // a little sleepy after lunch
  CHECK(b.face(c.now).sleepyLids >= cfg::kPostLunchLids);
  // it doesn't eat lunch twice
  r.step(b, c, 600);
  CHECK(b.routine() == Routine::None);
}

TEST(YumShowsHappyEyesAndSometimesAburp) {
  int burps = 0;
  for (uint32_t seed = 0; seed < 20; ++seed) {
    BehaviorEngine b;
    BehaviorContext c = day(1000);
    b.begin(c.now, seed);
    b.debugStartMeal(c.now, 0);
    Run r;
    bool happyYum = false;
    while (b.routine() != Routine::None) {
      r.step(b, c);
      if (b.routinePhase() == RoutinePhase::Yum) happyYum |= b.face(c.now).expr == Expression::Happy;
      if (b.routinePhase() == RoutinePhase::Burp && b.face(c.now).blush) ++burps;
    }
    CHECK(happyYum);
  }
  CHECK(burps > 0);  // sometimes, not always
}

TEST(ThreeDishesPerMealPickedAtRandom) {
  bool seen[10] = {};
  for (uint32_t seed = 0; seed < 60; ++seed) {
    BehaviorEngine b;
    b.begin(1000, seed);
    for (int m = 0; m < 3; ++m) {
      b.debugStartMeal(1000, m);
      const int d = static_cast<int>(b.currentDish());
      CHECK(d >= 1 + 3 * m && d <= 3 + 3 * m);
      seen[d] = true;
    }
  }
  for (int d = 1; d <= 9; ++d) CHECK(seen[d]);
}

TEST(PettingDoesNotStopTheMeal) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 1);
  Run r;
  r.step(b, c, 120);  // eating for a while
  const float before = b.face(c.now).routineProgress;
  c.backDown = true;
  bool happy = false, blush = false;
  for (int i = 0; i < 60; ++i) {  // 6 s of petting
    r.step(b, c);
    const FaceDirective d = b.face(c.now);
    CHECK(b.routine() == Routine::Meal);
    CHECK(d.routine == RoutinePhase::Eat);  // the food stays in front of it
    happy |= d.expr == Expression::Happy;
    blush |= d.blush;
  }
  CHECK(happy && blush);
  CHECK(b.face(c.now).routineProgress - before < 0.01f);  // paused while being petted
  c.backDown = false;
  r.step(b, c, 50);
  CHECK(b.face(c.now).routineProgress > before + 0.01f);  // and carries on
}

TEST(TapDuringMealIsAsmallReaction) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 2);
  Run r;
  r.step(b, c, 100);
  b.handle(makeEvent(EventType::Tap, c.now), c);
  CHECK(b.activeReaction() == ReactionKind::Touch || b.activeReaction() == ReactionKind::None);
  CHECK(b.routine() == Routine::Meal);
  r.step(b, c, 30);
  CHECK(b.routine() == Routine::Meal);
  CHECK(b.routinePhase() == RoutinePhase::Eat);
}

TEST(UsingAtoolSetsTheFoodAsideAndItComesBack) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 0);
  Run r;
  r.step(b, c, 150);
  const float before = b.face(c.now).routineProgress;
  c.toolActive = true;
  r.step(b, c, 1200);  // 2 minutes on the stopwatch
  CHECK(b.routine() == Routine::Meal);
  CHECK(b.routineAside());
  CHECK(b.face(c.now).routine == RoutinePhase::None);  // no plate on the screen
  c.toolActive = false;
  r.step(b, c);
  CHECK(!b.routineAside());
  CHECK(b.face(c.now).routine == RoutinePhase::Eat);
  CHECK(std::fabs(b.face(c.now).routineProgress - before) < 0.01f);  // right where it was
}

TEST(ToolForMoreThanTenMinutesSkipsTheMeal) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  const float affection = b.affection();
  c.minuteOfDay = b.mealMinute(MealKind::Lunch);
  Run r;
  r.step(b, c);
  CHECK(b.routine() == Routine::Meal);
  c.toolActive = true;
  r.step(b, c, 10 * 600 + 50);
  CHECK(b.routine() == Routine::None);
  CHECK(b.mealDoneToday(MealKind::Lunch));
  c.toolActive = false;
  r.step(b, c, 100);
  CHECK(b.routine() == Routine::None);   // skipped, not resumed
  CHECK(r.scrubs == 0);                  // no brushing either
  CHECK(!b.sleepyAfterLunch(c.now));
  CHECK(b.affection() == affection);     // no penalty for a missed meal
  CHECK(b.face(c.now).expr != Expression::Sad);
}

TEST(ShakenWhileEatingAngryThenBackAfterAcalmMinute) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 1);
  Run r;
  r.step(b, c, 100);
  b.handle(makeEvent(EventType::StrongShake, c.now, 1.0f), c);
  CHECK(b.face(c.now).expr == Expression::Angry);
  r.step(b, c);
  CHECK(b.routineAside());
  r.step(b, c, 400);  // 40 s: still sulking
  CHECK(b.routineAside());
  b.handle(makeEvent(EventType::LightHit, c.now, 0.5f), c);  // hit again: the minute starts over
  r.step(b, c, 450);
  CHECK(b.routineAside());
  r.step(b, c, 200);
  CHECK(!b.routineAside());
  CHECK(b.routine() == Routine::Meal);
}

TEST(TossingEndsTheMeal) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 2);
  Run r;
  r.step(b, c, 100);
  b.handle(makeEvent(EventType::Tossed, c.now), c);
  CHECK(b.routine() == Routine::None);
  r.step(b, c, 600);
  CHECK(b.routine() == Routine::None);
}

TEST(AsleepAtMealTimeEatsLaterOrSkipsIfVeryLate) {
  {
    BehaviorEngine b;
    BehaviorContext c = day(1000);
    settled(b, c);
    const int lunch = b.mealMinute(MealKind::Lunch);
    b.forceActivity(Activity::Sleep, c.now);
    c.minuteOfDay = lunch + 5;
    Run r;
    r.step(b, c, 50);
    CHECK(b.routine() == Routine::None);  // waits
    b.forceActivity(Activity::Idle, c.now);
    c.minuteOfDay = lunch + 40;
    r.step(b, c);
    CHECK(b.routine() == Routine::Meal);
    CHECK(b.currentMeal() == MealKind::Lunch);
  }
  {
    BehaviorEngine b;
    BehaviorContext c = day(1000);
    settled(b, c);
    const int lunch = b.mealMinute(MealKind::Lunch);
    b.forceActivity(Activity::Sleep, c.now);
    c.minuteOfDay = lunch + 10;
    Run r;
    r.step(b, c, 50);
    b.forceActivity(Activity::Idle, c.now);
    c.minuteOfDay = lunch + cfg::kMealLateMaxMin + 5;
    r.step(b, c, 20);
    CHECK(b.routine() == Routine::None);
    CHECK(b.mealDoneToday(MealKind::Lunch));
  }
}

TEST(FinishesDinnerBeforeFallingAsleep) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 2);
  c.darkLong = true;  // lights off
  Run r;
  bool slept = false;
  while (b.routine() != Routine::None) {
    r.step(b, c);
    slept |= b.activity() != Activity::Idle && b.activity() != Activity::Engaged;
  }
  CHECK(!slept);
  CHECK(r.sparkles == 1);  // teeth brushed too
}

TEST(GlancesAtApersonWhileEating) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 1);
  Run r;
  r.step(b, c, 100);
  Event e = makeEvent(EventType::FaceSeen, c.now);
  e.dirX = 0.8f;
  b.handle(e, c);
  CHECK(b.face(c.now).gazeOverride);
  r.step(b, c, 20);  // 2 s later: back to the food
  CHECK(!b.face(c.now).gazeOverride);
  CHECK(b.routine() == Routine::Meal);
}

TEST(BusyRobotGlancesOnceThenKeepsItsEyesOnTheWork) {
  // Eating: someone new gets one quick glance; after that, faces and movement don't pull the
  // eyes away from the food (no following, no "glancing back" every few seconds).
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.debugStartMeal(c.now, 1);
  Run r;
  r.step(b, c, 10);
  Event face = makeEvent(EventType::FaceSeen, c.now, 0.2f, 0.7f, -0.2f);
  b.handle(face, c);
  CHECK(b.face(c.now).gazeOverride);
  r.step(b, c, 20);
  int stolen = 0, steps = 0;
  for (int i = 0; i < 300 && b.routine() == Routine::Meal; ++i, ++steps) {  // them sitting there, moving a bit
    face.t = c.now;
    face.dirX = 0.7f - 0.01f * i;
    b.handle(face, c);
    b.handle(makeEvent(EventType::PersonMoved, c.now, 0.0f, face.dirX, -0.2f), c);
    r.step(b, c, 1);
    stolen += b.face(c.now).gazeOverride ? 1 : 0;
  }
  CHECK(steps >= 250);  // ≥ 25 s of eating watched
  CHECK(stolen == 0);
}

TEST(BathEverySecondEvening) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  CHECK(!b.bathDueToday());  // a brand new robot is clean
  b.onNewDay(c);
  CHECK(!b.bathDueToday());
  b.onNewDay(c);
  CHECK(b.bathDueToday());
  const int dinner = b.mealMinute(MealKind::Dinner);
  CHECK(b.bathMinute() >= dinner + 60 && b.bathMinute() <= dinner + 80);
  // dinner first
  c.minuteOfDay = dinner;
  Run r;
  r.step(b, c);
  CHECK(b.routine() == Routine::Meal);
  while (b.routine() != Routine::None) r.step(b, c);
  c.minuteOfDay = b.bathMinute();
  r.step(b, c);
  CHECK(b.routine() == Routine::Bath);
  bool happy = false, sway = false, shake = false, clean = false;
  const uint32_t start = c.now;
  while (b.routine() != Routine::None && c.now - start < 120000) {
    r.step(b, c);
    const FaceDirective d = b.face(c.now);
    happy |= d.routine == RoutinePhase::Bath && d.expr == Expression::Happy;
    sway |= d.routine == RoutinePhase::Bath && d.bounceBpm > 0.0f;
    shake |= d.routine == RoutinePhase::BathShake;
    clean |= d.routine == RoutinePhase::BathClean;
  }
  CHECK(happy && sway && shake && clean);
  CHECK(r.sings >= 3);
  CHECK(r.doubleBuzz >= 1);  // shakes itself dry
  CHECK(r.sparkles >= 1);
  CHECK(!b.bathDueToday());
  CHECK(b.exportState().bathDay == static_cast<uint8_t>(b.exportState().dayIndex));
  b.onNewDay(c);
  CHECK(!b.bathDueToday());
  b.onNewDay(c);
  CHECK(b.bathDueToday());
}

TEST(MissedBathHappensTheNextNight) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  b.onNewDay(c);
  b.onNewDay(c);
  CHECK(b.bathDueToday());
  b.forceActivity(Activity::Sleep, c.now);  // asleep all evening
  c.minuteOfDay = b.bathMinute() + 10;
  Run r;
  r.step(b, c, 20);
  b.forceActivity(Activity::Idle, c.now);
  c.minuteOfDay = b.bathMinute() + cfg::kBathLateMaxMin + 5;
  r.step(b, c, 20);
  CHECK(b.routine() == Routine::None);
  b.onNewDay(c);
  CHECK(b.bathDueToday());  // tomorrow then
}

TEST(BathDayIsRemembered) {
  BehaviorEngine a;
  a.begin(0, 1);
  PersistentState s = a.exportState();
  s.dayIndex = 10;
  s.bathDay = 9;
  a.importState(s);
  CHECK(!a.bathDueToday());
  CHECK(a.exportState().bathDay == 9);
  s.bathDay = 8;
  a.importState(s);
  CHECK(a.bathDueToday());
}

TEST(DrawingHobbyFinishesWholePicturesAndShowsThemProudly) {
  CHECK(std::string(soloName(Solo::Drawing)) == "drawing");
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  while (b.solo() != Solo::Drawing) b.debugStartSolo(c.now);
  const uint32_t start = c.now;
  bool proudHappy = false, hop = false, drawingNeutral = false;
  Run r;
  while (b.solo() == Solo::Drawing && c.now - start < 20UL * 60UL * 1000UL) {
    r.step(b, c, 5);
    const FaceDirective d = b.face(c.now);
    const uint32_t local = (c.now - b.face(c.now).soloStart) % (cfg::kDrawPictureMs + cfg::kDrawProudMs);
    if (local >= cfg::kDrawPictureMs) proudHappy |= d.expr == Expression::Happy;
    else if (local > 1000) drawingNeutral |= d.expr == Expression::Neutral;
    hop |= d.hopAt != 0;
  }
  CHECK(proudHappy && hop && drawingNeutral);
  const uint32_t took = c.now - start;
  CHECK(took % (cfg::kDrawPictureMs + cfg::kDrawProudMs) < 1000);  // stopped between pictures
}

TEST(NoMealDuringAnotherTool) {
  BehaviorEngine b;
  BehaviorContext c = day(1000);
  settled(b, c);
  c.toolActive = true;
  c.minuteOfDay = b.mealMinute(MealKind::Lunch);
  Run r;
  r.step(b, c, 100);
  CHECK(b.routine() == Routine::None);  // waits for the face to come back
  c.toolActive = false;
  r.step(b, c);
  CHECK(b.routine() == Routine::Meal);
}

// ------------------------------------------------------------- drawing ----
namespace {
int lit(const FrameBuffer& fb, int y0, int y1) {
  int n = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = 0; x < FrameBuffer::W; ++x) n += fb.getPixel(x, y) ? 1 : 0;
  return n;
}
void show(FaceRenderer& r, const FaceInput& in, FrameBuffer& fb, uint32_t& t) {
  for (int i = 0; i < 30; ++i) r.render(t += 33, in, fb);
}
}  // namespace

TEST(FoodShrinksBiteByBite) {
  for (uint8_t dish = 1; dish <= 9; ++dish) {
    FaceRenderer r;
    FrameBuffer fb;
    uint32_t t = 1;
    r.begin(5, t);
    FaceInput in;
    in.routine = 1;
    in.dish = dish;
    in.foodLeft = 1.0f;
    show(r, in, fb, t);
    const int full = lit(fb, 44, 64);
    in.foodLeft = 0.3f;
    show(r, in, fb, t);
    const int some = lit(fb, 44, 64);
    in.foodLeft = 0.0f;
    show(r, in, fb, t);
    const int empty = lit(fb, 44, 64);
    CHECK(full > some);
    CHECK(some > empty);
    CHECK(empty > 10);  // the plate / bowl stays
  }
}

// Update 26: no black box around the dish any more, just a 1-pixel outline that hugs what is
// left of it. So the eyes (looking down at the food) are only hidden right next to the food,
// and where it has been eaten they come back.
TEST(TheFoodHasNoBoxAroundItJustAnOutline) {
  auto frame = [](int dish, float left, FrameBuffer& fb) {
    FaceRenderer r;  // the same start every time: the same eyes, blinks and gaze
    uint32_t t = 1;
    r.begin(5, t);
    FaceInput in;
    in.routine = 1;
    in.dish = static_cast<uint8_t>(dish);
    in.foodLeft = left;
    for (int i = 0; i < 60; ++i) r.render(t += 33, in, fb);
  };
  // eye pixels that are dark with the dish in front (0 = no dish drawn)
  auto hidden = [&](int dish, float left) {
    FrameBuffer bare, withFood;
    frame(0, left, bare);
    frame(dish, left, withFood);
    int n = 0;
    for (int y = 0; y < FrameBuffer::H; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x) n += bare.getPixel(x, y) && !withFood.getPixel(x, y) ? 1 : 0;
    return n;
  };
  for (int dish = 1; dish <= 9; ++dish) {
    const int full = hidden(dish, 1.0f), eaten = hidden(dish, 0.0f);
    CHECK(full <= 30);       // only the outline (the old box hid up to ~95 eye pixels)
    CHECK(eaten <= full);    // eaten food gives the eyes back...
    CHECK(eaten <= 16);      // ...all but the bowl's own outline
  }
}

TEST(SmallLaptopLeavesTheEyesVisible) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  in.solo = 1;
  in.soloStart = 1;
  show(r, in, fb, t);
  // the lid is ~60 px wide, nothing at the far sides
  for (int y = 44; y < 58; ++y) {
    CHECK(!fb.getPixel(20, y));
    CHECK(!fb.getPixel(108, y));
  }
  // the eyes are still solid down to just above the lid
  for (int y = 14; y < 42; ++y) {
    CHECK(fb.getPixel(40, y));
    CHECK(fb.getPixel(88, y));
  }
}

TEST(TheCarIsAPictureOfItsOwn) {  // update 26
  FrameBuffer car, house;
  for (int k = 0; k < 2; ++k) {
    FaceRenderer r;
    FaceInput in;
    in.solo = 4;
    in.soloStart = 1;
    in.soloVariant = static_cast<uint8_t>(k == 0 ? 6 : 0);
    uint32_t t = 4000;
    r.begin(5, t);
    t = cfg::kDrawPictureMs + 1000;  // finished, shown proudly
    show(r, in, k == 0 ? car : house, t);
  }
  int differ = 0;
  for (int y = 40; y < FrameBuffer::H; ++y)
    for (int x = 0; x < FrameBuffer::W; ++x) differ += car.getPixel(x, y) != house.getPixel(x, y) ? 1 : 0;
  CHECK(differ > 20);
}

TEST(DrawingAppearsStrokeByStroke) {
  for (uint8_t pic = 0; pic < cfg::kDrawPictureCount; ++pic) {  // (update 26: the car too)
    FaceRenderer r;
    FrameBuffer fb;
    FaceInput in;
    in.solo = 4;
    in.soloStart = 1;
    in.soloVariant = pic;
    uint32_t t = 4000;
    r.begin(5, t);
    show(r, in, fb, t);
    const int early = lit(fb, 47, 64);
    t = 70000;
    show(r, in, fb, t);
    const int late = lit(fb, 47, 64);
    CHECK(late > early);
  }
}

TEST(DiceEyesShowTheirOwnNumbers) {
  FaceRenderer r;
  FrameBuffer a, b;
  uint32_t t = 10000;
  r.begin(5, t);
  FaceInput in;
  in.ui.mode = UiMode::Dice;
  in.ui.toolResultVisible = true;
  in.ui.toolAnimationStart = 1;
  in.ui.diceValue = 6;
  in.ui.diceValue2 = 1;
  r.render(t, in, a);
  // a six on the left (pips in the corners), a one on the right (centre pip only)
  CHECK(!a.getPixel(40 - 9, 28 - 9));
  CHECK(a.getPixel(88 - 9, 28 - 9));
  CHECK(!a.getPixel(88, 28));
  CHECK(a.getPixel(40, 28));
  in.ui.diceValue2 = 6;
  r.render(t + 33, in, b);
  CHECK(!b.getPixel(88 - 9, 28 - 9));
}

// Update 41: breakfast 25 ± 10 min after the morning wake.
TEST(BreakfastIsAboutTwentyFiveMinutesAfterWaking) {
  int lo = 1000, hi = -1000;
  for (uint32_t seed = 1; seed <= 40; ++seed) {
    BehaviorEngine b;
    BehaviorContext c = day(1000);
    b.begin(c.now, seed);
    b.handle(makeEvent(EventType::Tap, c.now), c);
    nightThenWake(b, c, 7 * 60);
    const int after = b.mealMinute(MealKind::Breakfast) - 7 * 60;
    lo = after < lo ? after : lo;
    hi = after > hi ? after : hi;
  }
  CHECK(lo >= 15 && hi <= 35);
  CHECK(hi - lo >= 10);  // it does vary from day to day
}
