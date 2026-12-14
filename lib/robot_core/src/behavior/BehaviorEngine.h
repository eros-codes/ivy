// =============================================================================
// BehaviorEngine.h — مغز رفتار: لایه‌ی ۱ (وضعیت فعالیت)، لایه‌ی ۲ (حال درونی)
// و لایه‌ی ۳ (واکنش‌ها) + جدول رویداد × وضعیت (spec §2 و §10)
// =============================================================================
#pragma once
#include <cstdint>

#include "audio/SoundLibrary.h"
#include "behavior/Emotions.h"
#include "behavior/Habituation.h"
#include "behavior/Memory.h"
#include "behavior/Mood.h"
#include "behavior/Reaction.h"
#include "display/Expression.h"
#include "events/Event.h"
#include "haptics/HapticPatterns.h"
#include "util/Random.h"

namespace robot {

enum class Activity : uint8_t { Sleep, Idle, Engaged, DrowsySleep };

// What kind of sleep (decided when it falls asleep) — update 16.
enum class SleepKind : uint8_t {
  Night,     // fell asleep at night: wakes in the morning (rested, night over, lights on)
  DarkNap,   // a daytime nap in a dark room (nobody home): wakes when the light comes on
  TiredNap,  // a daytime nap in a bright room (tired): ≤ 45 min, wakes on seeing someone
};

// Just woken up — update 16.
enum class WakeMood : uint8_t {
  None,
  Drowsy,  // half-open eyes, then they slowly open
  Upset,   // woken badly at night: as cross as it gets (and sleepy), until petted or ~5 min
};
const char* activityName(Activity a);

// What the robot does on its own when nobody has bothered it for a while (desk companion).
enum class Solo : uint8_t { None, Coding, Reading, Tea, Drawing, Count };
const char* soloName(Solo s);

// Daily routine: meals (each followed by brushing teeth) and a bath every second evening.
enum class Routine : uint8_t { None, Meal, Bath };
enum class RoutinePhase : uint8_t { None, Eat, Yum, Burp, Brush, Bath, BathShake, BathClean };
enum class MealKind : uint8_t { Breakfast, Lunch, Dinner, Count };
// Three dishes per meal: breakfast 1..3, lunch 4..6, dinner 7..9.
enum class Dish : uint8_t { None, Toast, Egg, Cereal, Kabab, Noodles, Burger, Soup, Pizza, Salad, Count };
const char* routineName(Routine r);
const char* routinePhaseName(RoutinePhase p);
const char* mealName(MealKind m);
const char* dishName(Dish d);

// Why it is still awake (BehaviorEngine::whyAwake, update 27).
enum WhyAwake : uint16_t {
  kAwakeNotSleepTime = 1 << 0,  // not night (or the clock isn't set), not dark, not tired
  kAwakeRecentlyUsed = 1 << 1,  // touched / spoken to / a tool used less than ~8 min ago
  kAwakeSomeoneAround = 1 << 2, // a nap (or night with the light on): someone moved in the last 5 min
  // (1 << 3 was "a timer is running": no timer since update 52)
  kAwakeMusic = 1 << 4,         // music is playing
  kAwakeRoutine = 1 << 5,       // finishing a meal / brushing / the bath
  kAwakeWakingUp = 1 << 6,      // just woken (still drowsy, or cross)
};

struct BehaviorContext {
  uint32_t now = 0;
  int minuteOfDay = 12 * 60;
  bool lightAvailable = false;
  bool darkLong = false;    // dark for ≥ kDarkBeforeSleepMs
  bool darkNight = false;   // dark for ≥ kNightDarkMs (update 41: at night the light going off counts sooner)
  bool brightLong = false;  // bright for ≥ kBrightBeforeWakeMs
  bool lightOn = false;     // bright for ≥ kLightOnMs (a light just switched on)
  bool toolActive = false;  // the clock, dice or coin is on the screen (asked by voice)
  bool toolInUse = false;   // ...and it was asked for just now
  // The clock can be trusted (update 27). A clock that lost its power runs from a wrong time:
  // then the night rules (sleep, quiet sounds, the night's wake-up) wait until it is set, and
  // only the light sensor and tiredness decide.
  bool clockKnown = true;
  bool headDown = false;    // a hand is on the head pad right now (debounced)
  bool backDown = false;    // ... on the back pad
};

struct FaceDirective {
  Expression expr = Expression::Neutral;
  float sleepyLids = 0.0f;
  bool gazeOverride = false;
  float gazeX = 0.0f;
  float gazeY = 0.0f;
  float bounceBpm = 0.0f;
  uint32_t bounceBeatAt = 0;  // ≠0: time of a real beat (ms) — the bounce locks onto the song
  float bounceAmp = 0.0f;
  bool stir = false;
  uint32_t blinkRequest = 0;
  float sway = 0.0f;        // slow side-to-side lean (head pat), pixels
  uint8_t purr = 0;         // tremble while the back is petted: 1 small, 2 stronger (long petting)
  float squish = 0.0f;      // 0..1 eyes pressed a little flatter (long head pat)
  bool blush = false;       // "///" under the eyes (long petting)
  uint32_t heartAt = 0;     // a heart floats up from this moment (0 = none)
  uint32_t hopAt = 0;       // a little hop starts at this moment (0 = none)
  uint32_t alertAt = 0;     // "!" between the eyes from this moment (voice: "Hi ESP" heard; 0 = none)
  uint32_t questionAt = 0;  // "?" between the eyes from this moment (update 42: the command not understood)
  uint32_t leanBackAt = 0;  // someone came too close: the face leans back from this moment (0 = none)
  uint32_t shadesAt = 0;    // update 44 (the song): sunglasses from this moment...
  uint32_t shadesUntil = 0; // ...until this one (0 = none)
  // Copying the person's head (update 19), as in a mirror: -1..1 each, 0 = not copying.
  float headRoll = 0.0f;    // + = the right side (as the user sees it) lower
  float headYaw = 0.0f;     // + = turned to the user's right
  float headPitch = 0.0f;   // + = looking down
  Solo solo = Solo::None;   // busy with its own thing → props on screen
  uint32_t soloStart = 0;
  uint8_t soloVariant = 0;  // drawing: which picture comes first
  uint32_t drawPictureMs = 0;  // drawing: how long one picture takes (0 = cfg::kDrawPictureMs)
  // Daily routine on screen (not shown while it is set aside).
  RoutinePhase routine = RoutinePhase::None;
  uint32_t routineStart = 0;  // when this phase started (animation clock)
  float routineProgress = 0.0f;  // 0..1 through the phase
  Dish dish = Dish::None;
  float foodLeft = 1.0f;    // 0..1, shrinks bite by bite
  uint32_t biteAt = 0;      // the eyes bob from this moment (0 = none)
};

class BehaviorEngine {
 public:
  void begin(uint32_t now, uint32_t seed);
  void handle(const Event& e, const BehaviorContext& ctx);
  void update(const BehaviorContext& ctx);

  Activity activity() const { return state_; }
  bool peekWaiting() const { return peek_; }
  const Mood& mood() const { return mood_; }
  const Emotions& emotions() const { return emo_; }  // update 54
  bool musicOn() const { return music_; }
  bool backNap() const { return backNap_; }  // update 46
  bool batteryLow() const { return batteryLow_; }
  bool batteryCritical() const { return batteryCritical_; }
  ReactionKind activeReaction() const {
    return reactions_.active() ? reactions_.current().kind : ReactionKind::None;
  }
  uint32_t lastInteractionAt() const { return lastInteraction_; }
  // The birthday party just ended with all candles out (update 38): a happy robot, a bit more
  // attached (the daily cap applies), and it counts as being played with.
  void birthdayCheer(const BehaviorContext& ctx);
  // Update 52.3: the end of the "we won!" show: overjoyed, the grudges forgotten.
  void victoryCheer(const BehaviorContext& ctx);
  FaceDirective face(uint32_t now) const;

  bool popSound(SoundRequest& out);
  bool popHaptic(HapticId& out);

  static bool isNight(int minuteOfDay);
  static bool night(const BehaviorContext& ctx) { return ctx.clockKnown && isNight(ctx.minuteOfDay); }
  // Update 41: 02:00–06:00 — asleep whatever the light; 00:00–06:00 — drowsy while awake.
  static bool lateNight(const BehaviorContext& ctx);
  static bool bedtime(const BehaviorContext& ctx);
  // The light is off: dark for a while (at night ~1 min is enough).
  static bool lightsOff(const BehaviorContext& ctx);
  bool isSleepTime(const BehaviorContext& ctx) const;
  // Why it isn't falling asleep right now (update 27): a mask of WhyAwake bits, 0 = nothing
  // keeps it up (it is dozing off, asleep, or about to).
  uint16_t whyAwake(const BehaviorContext& ctx) const;
  bool needAlone(const BehaviorContext& ctx) const;
  bool isMorning(const BehaviorContext& ctx) const;

  // ---- memory layer (persists across reboots)
  // A new day began (midnight, or — update 28 — found on waking up from being switched off;
  // days = how many days went by, for the every-other-day bath).
  void onNewDay(const BehaviorContext& ctx, uint32_t days = 1);
  uint16_t calendarDay() const { return calendarDay_; }
  void setCalendarDay(uint16_t d) {
    if (d != calendarDay_) dirty_ = true;
    calendarDay_ = d;
  }
  PersistentState exportState() const;
  void importState(const PersistentState& s);
  bool stateDirty() const { return dirty_; }
  void clearDirty() { dirty_ = false; }
  float affection() const { return affection_; }
  bool lonely() const { return lonely_; }
  bool upsideDown() const { return upsideDown_; }

  Solo solo() const { return solo_; }
  Routine routine() const { return routine_; }
  RoutinePhase routinePhase() const { return phase_; }
  bool routineAside() const { return aside_; }
  MealKind currentMeal() const { return meal_; }
  Dish currentDish() const { return dish_; }
  bool mealDoneToday(MealKind m) const { return (mealsDone_ >> static_cast<int>(m)) & 1u; }
  int wakeMinute() const { return wakeMinute_; }
  int mealMinute(MealKind m) const;  // today's time (minute of day), jitter included
  int bathMinute() const;
  bool bathDueToday() const;
  bool sleepyAfterLunch(uint32_t now) const {
    return postLunch_ && static_cast<int32_t>(postLunchUntil_ - now) > 0;
  }
  SleepKind sleepKind() const { return sleepKind_; }
  // Asleep in a light daytime nap: the camera keeps watching slowly (a face wakes it up).
  // (update 46: not on its back - the camera sees only the ceiling; it sleeps until stood up)
  bool napWatching() const {
    return state_ == Activity::Sleep && !sleepKindPending_ && sleepKind_ == SleepKind::TiredNap && !backNap_;
  }
  WakeMood wakeMood() const { return wake_; }
  // Update 52.4: hurt or cross right now - something a "sorry" would be for. (While it is, a
  // command heard as "i am sad" is taken as a sorry: the two sound alike.)
  bool wantsSorry(uint32_t now) const;
  float anger() const { return anger_; }  // 1 = as cross as it gets (only while WakeMood::Upset)

  // Test / simulator / serial-console helpers.
  void debugStartSolo(uint32_t now);   // next activity right now
  void debugHiccups(uint32_t now);     // a hiccup bout right now
  // Test hooks for the serial console (update 42, tools/python/sleep_test.py):
  // pretend it has been asleep `ms` longer (false: not asleep) …
  bool debugAddSleep(uint32_t ms) {
    if (state_ != Activity::Sleep) return false;
    sleepStart_ -= ms;
    sleepAfterBoot_ = false;
    return true;
  }
  uint32_t sleptMs(uint32_t now) const { return state_ == Activity::Sleep ? now - sleepStart_ : 0; }
  // … that nobody has touched it or moved in front of it for `ms` …
  void debugIdle(uint32_t ms, uint32_t now) {
    lastInteraction_ = now - ms;
    if (havePerson_) lastPersonAt_ = now - ms;
  }
  // … and test mode: no meals / bath (they'd keep it up in the middle of a test), and not
  // "just switched on" (that changes the rules of the first sleep).
  void setTestMode(bool on, uint32_t now);
  // Update 52.4: someone showing up gets a hello (not every passer-by: one a minute at most). GREET=0.
  // (Its sad goodbye, LEAVE=, went in update 53.2.)
  void setCameraGreetings(bool hello) { arrivalHello_ = hello; }
  // Update 55: reacting to being picked up / set down (LIFT=0 switches it off).
  void setLiftReactions(bool on) { liftOn_ = on; }
  bool testMode() const { return testMode_; }
  void debugStartMeal(uint32_t now, int meal = -1);  // -1: the next meal kind in turn
  void debugStartBath(uint32_t now);
  void forceActivity(Activity a, uint32_t now) { enter(a, now); }
  void setEnergy(float e) { mood_.energy = e; }
  void setAffection(float a) { affection_ = a; }

 private:
  void enter(Activity a, uint32_t now);
  void wakeFromSleep(const BehaviorContext& ctx, bool bad, bool surprise);
  void updateWake(const BehaviorContext& ctx, float dtMs);
  float wakeLids(uint32_t now) const;
  bool react(ReactionKind kind, Expression expr, uint32_t durMs, SoundId snd, HapticId hap,
             const BehaviorContext& ctx, float volMul = 1.0f, bool stir = false);
  float volumeFor(const BehaviorContext& ctx) const;
  float energyCap() const;
  void applyMood(const Event& e, float hab, float sens);
  void lookAt(float dirX, float dirY, uint32_t now, uint32_t holdMs = cfg::kGazeHoldMs);
  void lookAtPerson(const Event& e, uint32_t now);
  void rememberPerson(const Event& e, uint32_t now);
  bool busy() const;
  bool busyGlance(uint32_t now);
  void changeAffection(float delta);
  bool handleHandling(const Event& e, const BehaviorContext& ctx);  // toss / drop / flip
  void playGreeting(const BehaviorContext& ctx);

  void handleAwake(const Event& e, const BehaviorContext& ctx, bool wasIdle, float hab, int recentTaps, bool wasHappy);
  void handleSleep(const Event& e, const BehaviorContext& ctx);
  void handleDrowsySleep(const Event& e, const BehaviorContext& ctx);
  void handleCommon(const Event& e, const BehaviorContext& ctx);
  void handleVoice(const Event& e, const BehaviorContext& ctx);
  // update 25: asked to do something else → whatever it was doing stops
  void dropCurrentTask(uint32_t now);
  void voiceMeal(int kind, Dish dish, const BehaviorContext& ctx);  // kind -1: the one it's time for
  void voiceSolo(Solo kind, int picture, uint32_t now);              // picture -1: its own choice
  bool voiceNapGrace(uint32_t now) const { return anyVoiceNap_ && static_cast<int32_t>(now - voiceNapUntil_) < 0; }
  void updatePetting(const BehaviorContext& ctx, float dtMs);
  void smileFor(uint32_t now, uint32_t ms) {
    if (!anyAfterglow_ || static_cast<int32_t>(now + ms - afterglowUntil_) > 0) afterglowUntil_ = now + ms;
    anyAfterglow_ = true;
  }
  void updateHiccups(const BehaviorContext& ctx);
  void updateSolo(const BehaviorContext& ctx);
  void startSolo(Solo kind, uint32_t now);
  void endSolo(uint32_t now);
  void queueSound(SoundId id, float volume);
  void rollRoutineDay();
  void updateRoutine(const BehaviorContext& ctx, float dtMs);
  // dish None: one of the meal's three. counts: it is today's meal (false: a snack in between —
  // the day's meals stay as they were; update 25).
  void startMeal(MealKind m, uint32_t now, Dish dish = Dish::None, bool counts = true);
  void startBath(uint32_t now);
  void setPhase(RoutinePhase p, uint32_t now, uint32_t durMs);
  void endRoutine(uint32_t now, bool finished);
  void noteMorningWake(int minute);

  Activity state_ = Activity::Idle;
  uint32_t stateEnter_ = 0;
  uint32_t begunAt_ = 0;        // when it was switched on (begin)
  bool sleepAfterBoot_ = false; // this sleep began soon after switching on (update 23)
  uint32_t lastInteraction_ = 0;
  uint32_t lastStimulus_ = 0;
  uint32_t drowsyDeadline_ = 0;
  uint32_t nextYawnAt_ = 0;
  uint32_t lastUpdate_ = 0;

  Mood mood_;
  Emotions emo_;  // update 54: the seven feelings (the grudge lives here now)
  float hurtSaved_ = 0.0f;  // the grudge as last marked for saving
  bool liftOn_ = true;      // update 55
  bool lifted_ = false;     // held in a hand right now
  Habituation hab_;
  ReactionPlayer reactions_;
  Random rng_;

  bool music_ = false;
  float bpm_ = 110.0f;
  uint32_t beatAt_ = 0;    // last beat time heard (MusicTempo), 0 = none yet
  bool hype_ = false;      // the song is at a high point (MusicTempo dirX): bounce on every beat
  bool hypeFaster_ = false;  // (update 40) decided once per high point: twice as fast, or a bigger bounce
  bool batteryLow_ = false;
  bool batteryCritical_ = false;

  float gazeX_ = 0.0f, gazeY_ = 0.0f;
  uint32_t gazeUntil_ = 0;
  uint32_t blinkReq_ = 0;

  // memory
  float affection_ = cfg::kAffectionInitial;
  float gainedToday_ = 0.0f;
  uint16_t interactionsToday_ = 0;
  bool greetedToday_ = false;
  bool morningGreetingPending_ = false;
  uint32_t dayIndex_ = 0;
  uint32_t totalPets_ = 0;
  bool dirty_ = false;
  bool lonely_ = false;
  uint32_t lastPositiveAt_ = 0;
  uint32_t nextLonelySighAt_ = 0;

  // where the person is: face (preferred) or the head estimate from motion
  bool havePerson_ = false;
  float personX_ = 0.0f, personY_ = 0.0f;
  uint32_t lastPersonAt_ = 0;
  uint32_t lastFaceAt_ = 0;
  bool anyFace_ = false;
  float anchorX_ = 0.0f, anchorY_ = 0.0f;  // where it last turned to look (movement following)
  bool anyAnchor_ = false;
  uint32_t leanBackAt_ = 0;   // last time it leaned back from a face too close
  // copying the face, peekaboo (update 19)
  float poseRoll_ = 0.0f, poseYaw_ = 0.0f, posePitch_ = 0.0f;
  uint32_t poseAt_ = 0;
  bool smiling_ = false;
  bool peek_ = false;         // the person is hiding: waiting for them
  uint32_t peekSince_ = 0;
  float peekX_ = 0.0f, peekY_ = 0.0f;
  bool tooClose_ = false;     // the face is (still) too close: no second lean-back until it got small
  uint32_t nextFaceGlanceAt_ = 0;
  uint32_t lastBusyGlanceAt_ = 0;
  bool anyBusyGlance_ = false;

  // being handled
  bool lastFlightToss_ = false;
  bool upsideDown_ = false;
  int upsideProtests_ = 0;
  uint32_t nextUpsideProtestAt_ = 0;

  // touch & petting session (award: blush → hearts → a smile afterwards)
  bool touchHead_ = false, touchBack_ = false;
  uint32_t touchStart_ = 0;
  bool petActive_ = false;
  float petAccumMs_ = 0.0f;
  uint32_t petLastTouch_ = 0;
  bool awardReached_ = false;
  uint32_t lastHeartAt_ = 0;
  // voice commands (update 24)
  uint32_t listenUntil_ = 0;     // listening for a command after "Hi ESP"
  uint32_t alertAt_ = 0;         // the "!" between the eyes from this moment
  uint32_t questionAt_ = 0;      // the "?" (update 42)
  bool testMode_ = false;        // update 42: see setTestMode()
  uint32_t danceUntil_ = 0;      // "dance"
  uint32_t songAt_ = 0;          // update 44: the song (two claps) started — sunglasses on...
  uint32_t songUntil_ = 0;       // ...until this moment
  uint32_t blushUntil_ = 0;      // "I love you"
  bool voiceSleep_ = false;      // "go to sleep": drowsy because it was asked to
  bool backNap_ = false;    // update 46: asleep because it was laid on its back (until stood up)
  uint32_t voiceNapUntil_ = 0;   // …asleep: until then only a touch wakes it
  bool anyVoiceNap_ = false;
  uint32_t afterglowUntil_ = 0;
  bool anyAfterglow_ = false;
  uint32_t lastTickleAt_ = 0;
  bool anyTickle_ = false;

  // sleep: a timer, not a clock
  uint32_t sleepStart_ = 0;
  bool sleepAtNight_ = false;
  bool sleepKindPending_ = false;  // night sleep or nap: decided on the first update while asleep
  SleepKind sleepKind_ = SleepKind::Night;
  bool nightWoken_ = false;        // woken in the night: gets sleepy again sooner
  // waking up (update 16)
  WakeMood wake_ = WakeMood::None;
  uint32_t drowsyUntil_ = 0;       // half-open eyes until then…
  uint32_t easeUntil_ = 0;         // …then they open, until then
  float anger_ = 0.0f;
  bool upsetDrowsy_ = false;
  uint32_t upsetSince_ = 0;
  uint32_t lidsOpenAt_ = 0;        // stopped being sleepy while still cross: the eyes open from here
  uint32_t lastSootheAt_ = 0;
  bool arrivalHello_ = true;     // update 52.4: see setCameraGreetings()
  uint32_t lastArrivalHelloAt_ = 0;
  uint32_t nextHmphAt_ = 0;
  uint32_t grumbleAt_ = 0;         // nap woken badly: the short grumble after the surprise
  bool lastNight_ = false;  // night(ctx) at the last update
  bool bedtime_ = false;    // bedtime(ctx) at the last update (drowsy after midnight)

  // hiccups
  uint32_t nextHiccupBoutAt_ = 0;
  int hiccupsLeft_ = 0;
  uint32_t nextHicAt_ = 0;
  uint32_t hopAt_ = 0;

  // own activities
  Solo solo_ = Solo::None;
  uint32_t soloStart_ = 0, soloEnd_ = 0, nextSoloAt_ = 0;
  Solo lastSolo_ = Solo::None;
  Expression soloMimic_ = Expression::Neutral;
  uint32_t soloMimicUntil_ = 0, nextSoloMimicAt_ = 0;
  uint8_t soloVariant_ = 0;
  uint32_t drawPictureMs_ = 0;  // this drawing's picture time (set in the constructor, startSolo, voiceSolo)
  bool drawNamed_ = false;      // a picture asked for by name: shown proudly with a sound
  uint32_t lastProudCycle_ = 0;

  // daily routine
  Routine routine_ = Routine::None;
  RoutinePhase phase_ = RoutinePhase::None;
  MealKind meal_ = MealKind::Breakfast;
  Dish dish_ = Dish::None;
  bool snack_ = false;     // this meal is a snack asked for by voice, not one of the day's (update 25)
  bool soloAsked_ = false; // this hobby was asked for by voice: it keeps at it even when tired
  float phaseClock_ = 0.0f;      // ms of this phase actually done (pauses while petted, reacting, set aside)
  uint32_t phaseDur_ = 0;
  uint32_t phaseStart_ = 0;      // animation clock for the face
  uint32_t bites_ = 0, bitesTaken_ = 0;
  uint32_t biteAt_ = 0;
  uint32_t nextSingAt_ = 0;
  bool aside_ = false;
  uint32_t asideSince_ = 0;
  uint32_t calmUntil_ = 0;       // shaken / hit during the routine: set aside until then
  bool anyRough_ = false;
  int wakeMinute_ = -1;          // this morning's wake (minute of day), -1 = not seen
  int8_t mealJitter_[3] = {0, 0, 0};
  int8_t bathJitter_ = 0;
  uint8_t mealsDone_ = 0;        // bit per MealKind: eaten or skipped today
  bool bathTriedToday_ = false;
  uint8_t bathDay_ = 0;          // low byte of dayIndex_ of the last bath
  uint16_t calendarDay_ = 0;     // days since 2000-01-01 it last lived through; 0 = not known
  int lastDebugMeal_ = -1;
  bool postLunch_ = false;
  uint32_t postLunchUntil_ = 0;
  int routineMinute_ = 12 * 60;

  static constexpr int kSoundQ = 4;
  SoundRequest sounds_[kSoundQ];
  int soundCount_ = 0;
  HapticId haptic_ = HapticId::None;
  bool hapticPending_ = false;
};

}  // namespace robot
