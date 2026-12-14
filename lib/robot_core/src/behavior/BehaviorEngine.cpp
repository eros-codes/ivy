#include "behavior/BehaviorEngine.h"

#include "voice/VoiceCommands.h"

#include <cmath>

#include "config/Config.h"
#include "util/MathUtil.h"

namespace robot {

const char* activityName(Activity a) {
  switch (a) {
    case Activity::Sleep: return "SLEEP";
    case Activity::Idle: return "IDLE";
    case Activity::Engaged: return "ENGAGED";
    case Activity::DrowsySleep: return "DROWSY_SLEEP";
    default: return "?";
  }
}

const char* soloName(Solo s) {
  switch (s) {
    case Solo::None: return "none";
    case Solo::Coding: return "coding";
    case Solo::Reading: return "reading";
    case Solo::Tea: return "tea";
    case Solo::Drawing: return "drawing";
    default: return "?";
  }
}

// ---------------------------------------------------------------- setup -----
void BehaviorEngine::begin(uint32_t now, uint32_t seed) {
  rng_.setSeed(seed);
  mood_.reset(cfg::kEnergyInitial);
  emo_.reset();  // update 54 (the grudge and its scar come back with importState)
  state_ = Activity::Idle;
  stateEnter_ = now;
  begunAt_ = now;
  lastInteraction_ = now;
  lastStimulus_ = now;
  lastUpdate_ = now;
  nextYawnAt_ = now + rng_.range(cfg::kYawnIntervalMinMs, cfg::kYawnIntervalMaxMs);
  lastPositiveAt_ = now;
  lonely_ = false;
  morningGreetingPending_ = false;
  upsideDown_ = false;
  reactions_.clear();
  soundCount_ = 0;
  hapticPending_ = false;
  petActive_ = false;
  solo_ = Solo::None;
  drawPictureMs_ = cfg::kDrawPictureMs;
  drawNamed_ = false;
  nextSoloAt_ = now + rng_.range(cfg::kSoloIdleMinMs, cfg::kSoloIdleMaxMs);
  hiccupsLeft_ = 0;
  nextHiccupBoutAt_ = now + rng_.range(cfg::kHiccupFirstMinMs, cfg::kHiccupFirstMaxMs);
  routine_ = Routine::None;
  phase_ = RoutinePhase::None;
  aside_ = false;
  anyRough_ = false;
  rollRoutineDay();
}

bool BehaviorEngine::isNight(int m) {
  // Night window wraps around midnight (23:00 → 06:00).
  if (cfg::kNightStartMinute > cfg::kNightEndMinute)
    return m >= cfg::kNightStartMinute || m < cfg::kNightEndMinute;
  return m >= cfg::kNightStartMinute && m < cfg::kNightEndMinute;
}

namespace {
bool inWindow(int m, int from, int to) {
  return from > to ? (m >= from || m < to) : (m >= from && m < to);
}
}  // namespace

void BehaviorEngine::setTestMode(bool on, uint32_t now) {
  testMode_ = on;
  if (on) {
    begunAt_ = now - cfg::kBootSleepGraceMs - 1000;
    if (routine_ != Routine::None) endRoutine(now, false);
  }
}

bool BehaviorEngine::lateNight(const BehaviorContext& ctx) {
  return ctx.clockKnown && inWindow(ctx.minuteOfDay, cfg::kLateNightFromMinute, cfg::kNightEndMinute);
}

bool BehaviorEngine::bedtime(const BehaviorContext& ctx) {
  return ctx.clockKnown && inWindow(ctx.minuteOfDay, cfg::kBedtimeDrowsyFromMinute, cfg::kNightEndMinute);
}

bool BehaviorEngine::lightsOff(const BehaviorContext& ctx) {
  return ctx.lightAvailable && (ctx.darkLong || (night(ctx) && ctx.darkNight));
}

// Time to sleep (update 41 — it goes to bed with you):
//  the light off for a while (at night ~1 min; by day 5 min: a nap);
//  02:00–06:00 whatever the light (a lamp or a monitor left on doesn't keep it up all night);
//  the night on the clock with no light sensor; or tired out.
// Before 02:00 with the light still on it stays up (update 27 put it to bed at 23:00 with the
// light on as soon as nobody moved in front of the camera for 5 minutes).
bool BehaviorEngine::isSleepTime(const BehaviorContext& ctx) const {
  return lightsOff(ctx) || lateNight(ctx) || (night(ctx) && !ctx.lightAvailable) ||
         mood_.energy < cfg::kSleepEnergyThreshold;
}

bool BehaviorEngine::isMorning(const BehaviorContext& ctx) const {
  const bool brightEnough = ctx.lightAvailable ? ctx.brightLong : true;
  // (update 23: no energy condition — the first person of the morning may come hours later)
  return !night(ctx) && brightEnough;
}

uint16_t BehaviorEngine::whyAwake(const BehaviorContext& ctx) const {
  if (state_ != Activity::Idle && state_ != Activity::Engaged) return 0;
  const uint32_t now = ctx.now;
  uint16_t why = 0;
  if (!isSleepTime(ctx)) why |= kAwakeNotSleepTime;
  // At night with the light off: a minute is enough (you went to bed); woken in the night: two.
  const uint32_t idleNeed = (night(ctx) && lightsOff(ctx)) ? cfg::kNightDarkIdleMs
                            : nightWoken_                  ? cfg::kNightWokenIdleMs
                                                           : cfg::kIdleBeforeSleepMs;
  if (now - lastInteraction_ < idleNeed || ctx.toolInUse) why |= kAwakeRecentlyUsed;
  if (needAlone(ctx) && !(!havePerson_ || now - lastPersonAt_ >= cfg::kNapNoPersonMs)) why |= kAwakeSomeoneAround;
  if (music_) why |= kAwakeMusic;
  if (routine_ != Routine::None) why |= kAwakeRoutine;
  if (wake_ != WakeMood::None) why |= kAwakeWakingUp;
  return why;
}

// A daytime nap waits until nobody has moved about for a while (never in a busy room). At night
// it doesn't: the light off means you went to bed, and after 02:00 it sleeps anyway (update 41).
bool BehaviorEngine::needAlone(const BehaviorContext& ctx) const { return !night(ctx); }

float BehaviorEngine::energyCap() const { return batteryLow_ ? cfg::kEnergyCapLowBattery : 1.0f; }

float BehaviorEngine::volumeFor(const BehaviorContext& ctx) const {
  const bool quiet = night(ctx) || state_ == Activity::Sleep || state_ == Activity::DrowsySleep;
  return quiet ? cfg::kVolumeQuiet : cfg::kVolumeDay;
}

void BehaviorEngine::enter(Activity a, uint32_t now) {
  const bool wasAsleep = state_ == Activity::Sleep;
  state_ = a;
  stateEnter_ = now;
  if (a != Activity::Idle && a != Activity::Engaged && solo_ != Solo::None) endSolo(now);
  if (a != Activity::Idle && a != Activity::Engaged && routine_ != Routine::None) endRoutine(now, false);
  if (a == Activity::DrowsySleep) drowsyDeadline_ = now + cfg::kDrowsyBeforeSleepMs;
  if (a != Activity::DrowsySleep) {
    // asked to sleep: once asleep, people walking by don't wake it for a minute (update 24)
    if (a == Activity::Sleep && voiceSleep_) {
      voiceNapUntil_ = now + cfg::kVoiceNapNoSightMs;
      anyVoiceNap_ = true;
    }
    voiceSleep_ = false;
  }
  if (a == Activity::Sleep && !wasAsleep) {
    listenUntil_ = 0;
    danceUntil_ = 0;
    songUntil_ = 0;
    wake_ = WakeMood::None;
    anger_ = 0.0f;
    grumbleAt_ = 0;
    nightWoken_ = false;
    reactions_.clear();
    music_ = false;  // the microphone is off while sleeping
    gazeUntil_ = now;
    sleepStart_ = now;
    sleepAtNight_ = lastNight_;
    // Fell asleep soon after it was switched on (a power cut, a reset): it doesn't know how
    // long it was up before — no "7 hours of sleep" rule this time (update 23).
    sleepAfterBoot_ = now - begunAt_ <= cfg::kBootSleepGraceMs;
    sleepKindPending_ = true;
    petActive_ = false;
    afterglowUntil_ = now;
  }
}

void BehaviorEngine::lookAt(float dirX, float dirY, uint32_t now, uint32_t holdMs) {
  gazeX_ = clampf(dirX, -1.0f, 1.0f);
  // Look up/down towards the person too, with a slight upward bias.
  gazeY_ = clampf(dirY * cfg::kGazeVerticalScale + cfg::kGazeUpWhenPerson, -1.0f, 1.0f);
  gazeUntil_ = now + holdMs;
}

// Where the person is: the vision already combines their face and their movement (and knows
// when it was the robot that moved), so every person event says where to look.
void BehaviorEngine::rememberPerson(const Event& e, uint32_t now) {
  personX_ = e.dirX;
  personY_ = e.dirY;
  havePerson_ = true;
  lastPersonAt_ = now;
}

void BehaviorEngine::lookAtPerson(const Event& e, uint32_t now) {
  rememberPerson(e, now);
  lookAt(personX_, personY_, now);
}

// Busy with its own thing (eating, bathing, drawing, reading...): the eyes belong to the work.
// Someone showing up gets one quick glance — at most one every kBusyGlanceGapMs — and nothing
// else (following, the periodic glances) pulls the eyes away.
bool BehaviorEngine::busy() const { return solo_ != Solo::None || routine_ != Routine::None; }

bool BehaviorEngine::wantsSorry(uint32_t now) const {
  (void)now;
  return emo_.hurtShows() || wake_ == WakeMood::Upset || mood_.valence < -0.2f;
}

bool BehaviorEngine::busyGlance(uint32_t now) {
  if (anyBusyGlance_ && now - lastBusyGlanceAt_ < cfg::kBusyGlanceGapMs) return false;
  anyBusyGlance_ = true;
  lastBusyGlanceAt_ = now;
  lookAt(personX_, personY_, now, cfg::kFaceGlanceMs);
  return true;
}

// ------------------------------------------------------------- memory -----
void BehaviorEngine::changeAffection(float d) {
  if (d > 0.0f) {
    const float room = cfg::kAffectionDailyGainCap - gainedToday_;
    if (room <= 0.0f) return;
    if (d > room) d = room;
    gainedToday_ += d;
  }
  const float before = affection_;
  affection_ = clampf(affection_ + d, 0.0f, 1.0f);
  if (affection_ != before) dirty_ = true;
}

void BehaviorEngine::birthdayCheer(const BehaviorContext& ctx) {
  changeAffection(cfg::kAffectionBirthday);
  mood_.add(0.6f, 0.3f, 0.0f, energyCap());
  lastInteraction_ = ctx.now;
  lastStimulus_ = ctx.now;
  react(ReactionKind::Touch, Expression::Happy, cfg::kDurHappy, SoundId::None, HapticId::None, ctx);
}

void BehaviorEngine::victoryCheer(const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  changeAffection(cfg::kAffectionBirthday);
  mood_.add(0.8f, 0.4f, 0.0f, energyCap());
  emo_.forgiveAll();  // a win makes it forget (update 54: all but the scar)
  if (wake_ == WakeMood::Upset) wake_ = WakeMood::None;
  anger_ = 0.0f;
  lastInteraction_ = now;
  lastStimulus_ = now;
  blushUntil_ = now + cfg::kDurVoiceLove + 1500;
  lastHeartAt_ = now ? now : 1;
  react(ReactionKind::Touch, Expression::Happy, cfg::kDurVoiceLove + 1500, SoundId::None, HapticId::None, ctx);
}

void BehaviorEngine::onNewDay(const BehaviorContext&, uint32_t days) {
  interactionsToday_ = 0;
  gainedToday_ = 0.0f;
  greetedToday_ = false;
  morningGreetingPending_ = false;
  lonely_ = false;  // a night's sleep heals
  dayIndex_ += days ? days : 1;
  rollRoutineDay();
  dirty_ = true;
}

PersistentState BehaviorEngine::exportState() const {
  PersistentState s;
  s.affection = affection_;
  s.gainedToday = gainedToday_;
  s.interactionsToday = interactionsToday_;
  s.dayIndex = dayIndex_;
  s.totalPets = totalPets_;
  s.greetedToday = greetedToday_ ? 1 : 0;
  s.bathDay = bathDay_;
  s.calendarDay = calendarDay_;
  s.hurt = emo_.level(Emotion::Hurt);  // update 54
  s.scar = emo_.scar();
  return s;
}

void BehaviorEngine::importState(const PersistentState& s) {
  if (!s.valid()) return;
  affection_ = s.affection;
  gainedToday_ = s.gainedToday;
  interactionsToday_ = s.interactionsToday;
  dayIndex_ = s.dayIndex;
  totalPets_ = s.totalPets;
  greetedToday_ = s.greetedToday != 0;
  bathDay_ = s.bathDay;
  calendarDay_ = s.calendarDay;
  emo_.restore(s.hurt, s.scar);  // update 54
  dirty_ = false;
}

void BehaviorEngine::playGreeting(const BehaviorContext& ctx) {
  morningGreetingPending_ = false;
  greetedToday_ = true;
  dirty_ = true;
  if (affection_ >= cfg::kGreetingAffection)
    react(ReactionKind::Greeting, Expression::Excited, 2500, SoundId::Trill, HapticId::Excite, ctx);
  else
    react(ReactionKind::Greeting, Expression::Happy, 2000, SoundId::Wake, HapticId::Wake, ctx);
}

// ------------------------------------------------ toss / drop / flip -------
bool BehaviorEngine::handleHandling(const Event& e, const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const bool sleepy = state_ == Activity::Sleep || state_ == Activity::DrowsySleep;
  switch (e.type) {
    case EventType::Tossed:
    case EventType::Dropped:
      lifted_ = false;  // (update 55) in the air now
      if (state_ == Activity::Sleep) wakeFromSleep(ctx, true, false);  // a rude awakening (the flight face first)
      else if (sleepy) enter(Activity::Idle, now);  // nobody sleeps through being thrown
      else if (state_ == Activity::Idle) enter(Activity::Engaged, now);
      lastFlightToss_ = e.type == EventType::Tossed;
      reactions_.clear();
      if (lastFlightToss_) {
        mood_.add(0.05f, 0.25f, 0.0f, energyCap());
        react(ReactionKind::Toss, Expression::Whee, cfg::kFlightMaxMs, SoundId::Whee, HapticId::None, ctx);
      } else {
        mood_.add(-0.1f, 0.5f, 0.0f, energyCap());
        react(ReactionKind::Drop, Expression::Scared, cfg::kFlightMaxMs, SoundId::Surprise, HapticId::None, ctx);
      }
      return true;

    case EventType::Landed: {
      if (reactions_.active() &&
          (reactions_.current().kind == ReactionKind::Toss || reactions_.current().kind == ReactionKind::Drop))
        reactions_.clear();  // end the flight face
      if (lastFlightToss_) {
        const int recent = hab_.count(EventType::Tossed, now, cfg::kTossDizzyWindowMs);
        if (recent >= cfg::kTossAnnoyCount) {
          mood_.add(-0.2f, 0.1f, 0.0f, energyCap());
          react(ReactionKind::Annoyed, Expression::Angry, cfg::kDurAngry, SoundId::Angry, HapticId::None, ctx, 0.6f);
        } else if (recent >= cfg::kTossDizzyCount) {
          mood_.add(-0.05f, 0.2f, 0.0f, energyCap());
          react(ReactionKind::Landing, Expression::Dizzy, cfg::kDurDizzy, SoundId::Dizzy, HapticId::DoubleBuzz, ctx);
        } else {
          mood_.add(0.05f, 0.1f, 0.0f, energyCap());
          if (e.intensity >= cfg::kBigTossAirtimeS)
            react(ReactionKind::Landing, Expression::Excited, cfg::kDurExcited, SoundId::Trill, HapticId::Excite, ctx);
          else
            react(ReactionKind::Landing, Expression::Happy, cfg::kDurHappy, SoundId::Trill, HapticId::Tick, ctx);
        }
      } else {
        mood_.add(-0.25f, 0.3f, 0.0f, energyCap());
        react(ReactionKind::Landing, Expression::Sad, cfg::kDurSad, SoundId::Oof, HapticId::DoubleBuzz, ctx);
      }
      return true;
    }

    case EventType::UpsideDown:
      if (state_ == Activity::Sleep) wakeFromSleep(ctx, true, false);
      else if (sleepy) enter(Activity::Idle, now);
      upsideDown_ = true;
      upsideProtests_ = 0;
      react(ReactionKind::UpsideDown, Expression::Confused, 2500, SoundId::Confused, HapticId::None, ctx);
      nextUpsideProtestAt_ = now + cfg::kUpsideProtestEveryMs;
      return true;

    // Update 46: laid on its back - a yawn, heavy eyes, and asleep until it's stood up again.
    case EventType::LaidOnBack:
      backNap_ = true;
      if (state_ == Activity::Sleep) return true;  // already asleep: it just stays so
      danceUntil_ = 0;
      songUntil_ = 0;
      wake_ = WakeMood::None;
      react(ReactionKind::Yawn, Expression::Yawn, cfg::kDurYawn, SoundId::Yawn, HapticId::None, ctx, 0.6f);
      voiceSleep_ = true;  // like "go to sleep": people and music don't keep it up
      enter(Activity::DrowsySleep, now);
      voiceSleep_ = true;
      drowsyDeadline_ = now + cfg::kBackNapDrowsyMs;
      return true;

    // Update 55: picked up by hand - "0o0!"; held - curious; set down - a little relieved.
    case EventType::PickedUp:
      lifted_ = true;
      if (!liftOn_) return true;
      if (state_ == Activity::Sleep || sleepy) return true;  // asleep: a gentle lift doesn't wake it
      if (state_ == Activity::Idle) enter(Activity::Engaged, now);
      emo_.thrilled(0.25f);
      if (emo_.hurtShows()) emo_.petted(now, 0.3f);  // hurt: being picked up is a little like a petting
      react(ReactionKind::Startled, Expression::Surprised, cfg::kDurPickedUp, SoundId::Huh, HapticId::None, ctx, 0.5f);
      return true;
    case EventType::PutDown:
      lifted_ = false;
      if (!liftOn_ || state_ == Activity::Sleep || sleepy) return true;
      if (!emo_.hurtShows())
        react(ReactionKind::Relief, Expression::Content, cfg::kDurHappy, SoundId::Purr, HapticId::None, ctx, 0.35f);
      return true;

    case EventType::StoodUp:
      if (!backNap_) return true;
      backNap_ = false;
      if (state_ == Activity::Sleep) wakeFromSleep(ctx, false, false);  // gently: you picked it up
      else if (state_ == Activity::DrowsySleep) enter(Activity::Idle, now);
      return true;

    case EventType::Upright:
      if (upsideDown_) {
        upsideDown_ = false;
        if (reactions_.active() && reactions_.current().kind == ReactionKind::UpsideDown)
          reactions_.clear();  // the protest is over the moment it's upright again
        react(ReactionKind::Relief, Expression::Happy, cfg::kDurHappy, SoundId::Happy, HapticId::Tick, ctx);
      }
      return true;

    default:
      return false;
  }
}

bool BehaviorEngine::react(ReactionKind kind, Expression expr, uint32_t durMs, SoundId snd,
                           HapticId hap, const BehaviorContext& ctx, float volMul, bool stir) {
  Reaction r;
  r.kind = kind;
  r.expr = expr;
  r.durationMs = durMs;
  r.priority = reactionPriority(kind);
  r.sound = snd;
  r.haptic = hap;
  r.stir = stir;
  if (!reactions_.tryStart(r, ctx.now)) return false;
  if (snd != SoundId::None) {
    SoundRequest req;
    req.id = snd;
    req.pitch = rng_.uniform(0.9f, 1.1f);
    req.volume = clampf(volumeFor(ctx) * volMul, 0.0f, 1.0f);
    if (soundCount_ < kSoundQ) sounds_[soundCount_++] = req;
    else sounds_[kSoundQ - 1] = req;
  }
  if (hap != HapticId::None) {
    haptic_ = hap;
    hapticPending_ = true;
  }
  return true;
}

// Waking up from sleep — update 16. Two ways, like anyone:
//  good (a pet, a tap, a tickle, or by itself in the morning): a yawn, half-open eyes for a
//      while, then they slowly open (night: 15 s + 15 s, a nap: 5 s + 5 s);
//  bad (a knock, a hard shake, being dropped): "OoO!", then — at night — as cross as it gets
//      and still sleepy, until it's petted (~4 s in all) or ~5 min pass. A nap: just a grumble.
void BehaviorEngine::wakeFromSleep(const BehaviorContext& ctx, bool bad, bool surprise) {
  const uint32_t now = ctx.now;
  backNap_ = false;  // update 46: awake for whatever reason - the back nap is over
  const uint32_t slept = now - sleepStart_;
  const bool nightNow = night(ctx);
  // Update 41: the night's sleep is over (morning) or it was woken in the middle of it.
  // Morning: 8 h of sleep, or 06:00–12:00 after at least 6 h (or a sleep right after it was
  // switched on — it doesn't know how long it was up — once the night is over).
  const bool nightSleep = state_ == Activity::Sleep && (sleepKind_ == SleepKind::Night || (sleepKindPending_ && nightNow));
  const bool morning = nightSleep && (slept >= cfg::kNightSleepMs || slept >= cfg::kMaxSleepMs ||
                                      (!nightNow && (sleepAfterBoot_ || (slept >= cfg::kMorningMinSleepMs &&
                                                     ctx.minuteOfDay < cfg::kMorningLatestMinute))));
  const bool nightType = !morning && (sleepKind_ == SleepKind::Night || nightNow || slept >= cfg::kNightTypeSleepMs);
  if (morning) {
    noteMorningWake(ctx.minuteOfDay);
    if (!greetedToday_) morningGreetingPending_ = true;
  }
  if (nightNow || (nightSleep && !morning)) nightWoken_ = true;
  reactions_.clear();
  enter(Activity::Idle, now);
  mood_.add(bad ? -0.2f : 0.2f, 0.2f, 0.0f, energyCap());
  if (morning) mood_.energy = energyCap();  // a whole night's sleep: wide awake, full of beans
  lastInteraction_ = now;
  lastStimulus_ = now;
  nextSoloAt_ = now + rng_.range(cfg::kSoloIdleMinMs, cfg::kSoloIdleMaxMs);
  grumbleAt_ = 0;
  if (!bad) {
    wake_ = WakeMood::Drowsy;
    drowsyUntil_ = now + (nightType ? cfg::kWakeDrowsyNightMs : cfg::kWakeDrowsyNapMs);
    easeUntil_ = drowsyUntil_ + (nightType ? cfg::kWakeEaseNightMs : cfg::kWakeEaseNapMs);
    if (nightType) react(ReactionKind::Wake, Expression::Yawn, cfg::kDurYawn + 400, SoundId::Wake, HapticId::Wake, ctx);
    else react(ReactionKind::Wake, Expression::Yawn, cfg::kDurYawn, SoundId::Yawn, HapticId::None, ctx, 0.6f);
    return;
  }
  if (surprise) react(ReactionKind::Startled, Expression::Surprised, 800, SoundId::Surprise, HapticId::None, ctx);
  if (nightType) {
    wake_ = WakeMood::Upset;
    anger_ = 1.0f;
    upsetDrowsy_ = true;
    upsetSince_ = now;
    lidsOpenAt_ = 0;
    nextHmphAt_ = now + 1200;
  } else {  // a nap: "OoO!", one short grumble, a few sleepy seconds
    grumbleAt_ = now + (surprise ? 850 : 1);
    wake_ = WakeMood::Drowsy;
    drowsyUntil_ = now + 850 + cfg::kNapGrumbleMs + cfg::kWakeDrowsyNapMs;
    easeUntil_ = drowsyUntil_ + cfg::kWakeEaseNapMs;
  }
}

void BehaviorEngine::updateWake(const BehaviorContext& ctx, float dtMs) {
  const uint32_t now = ctx.now;
  if (!night(ctx)) nightWoken_ = false;
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  if (!awake) {
    wake_ = WakeMood::None;
    grumbleAt_ = 0;
    return;
  }
  if (grumbleAt_ != 0 && static_cast<int32_t>(now - grumbleAt_) >= 0) {
    grumbleAt_ = 0;
    react(ReactionKind::Annoyed, Expression::Angry, cfg::kNapGrumbleMs, SoundId::Hmph, HapticId::None, ctx);
  }
  if (wake_ == WakeMood::Drowsy) {
    if (static_cast<int32_t>(now - easeUntil_) >= 0) wake_ = WakeMood::None;
    return;
  }
  if (wake_ != WakeMood::Upset) return;
  // Petting soothes it (the time the hand is on it, however it's split up); left alone it
  // calms down by itself, slowly.
  const bool touching = ctx.headDown || ctx.backDown;
  const float dt = dtMs > 1000.0f ? 1000.0f : dtMs;  // (a long pause, e.g. a serial command, is not a second's petting)
  if (touching) {
    anger_ -= dt / cfg::kSootheMs;
    lastSootheAt_ = now ? now : 1;
  } else {
    anger_ -= dt / cfg::kAngerFadeMs;
  }
  // Too cross to be sleepy any more.
  if (upsetDrowsy_ && now - upsetSince_ >= cfg::kUpsetDrowsyMaxMs) {
    upsetDrowsy_ = false;
    lidsOpenAt_ = now ? now : 1;
  }
  if (anger_ > cfg::kAngerShowGrumpy && !touching && static_cast<int32_t>(now - nextHmphAt_) >= 0) {
    queueSound(SoundId::Hmph, volumeFor(ctx) * 0.7f);
    nextHmphAt_ = now + rng_.range(cfg::kHmphMinMs, cfg::kHmphMaxMs);
  }
  if (anger_ > 0.0f) return;
  anger_ = 0.0f;
  if (lastSootheAt_ != 0 && now - lastSootheAt_ <= 1000) {  // made up: a content little purr
    react(ReactionKind::Pet, Expression::Content, 2000, SoundId::Purr, HapticId::PurrSoft, ctx, 0.6f);
  }
  if (upsetDrowsy_) {  // still sleepy for a moment, then the eyes open
    wake_ = WakeMood::Drowsy;
    drowsyUntil_ = now + cfg::kMadeUpDrowsyMs;
    easeUntil_ = drowsyUntil_ + cfg::kLidsOpenMs;
  } else {
    wake_ = WakeMood::None;
  }
}

// How far the eyelids are down because it just woke up (0 = not at all).
float BehaviorEngine::wakeLids(uint32_t now) const {
  if (wake_ == WakeMood::Drowsy) {
    if (static_cast<int32_t>(now - drowsyUntil_) < 0) return cfg::kWakeLids;
    if (static_cast<int32_t>(now - easeUntil_) >= 0 || easeUntil_ == drowsyUntil_) return 0.0f;
    return cfg::kWakeLids * static_cast<float>(easeUntil_ - now) / static_cast<float>(easeUntil_ - drowsyUntil_);
  }
  if (wake_ == WakeMood::Upset) {
    if (upsetDrowsy_) return cfg::kUpsetLids;
    if (lidsOpenAt_ != 0 && now - lidsOpenAt_ < cfg::kLidsOpenMs)
      return cfg::kUpsetLids * (1.0f - static_cast<float>(now - lidsOpenAt_) / cfg::kLidsOpenMs);
  }
  return 0.0f;
}

void BehaviorEngine::queueSound(SoundId id, float volume) {
  SoundRequest req;
  req.id = id;
  req.pitch = rng_.uniform(0.95f, 1.05f);
  req.volume = clampf(volume, 0.0f, 1.0f);
  if (soundCount_ < kSoundQ) sounds_[soundCount_++] = req;
}

// ------------------------------------------------------- own activities ----
void BehaviorEngine::startSolo(Solo kind, uint32_t now) {
  solo_ = kind;
  lastSolo_ = kind;
  soloStart_ = now;
  soloEnd_ = now + rng_.range(cfg::kSoloMinMs, cfg::kSoloMaxMs);
  drawPictureMs_ = cfg::kDrawPictureMs;
  drawNamed_ = false;
  if (kind == Solo::Drawing) {
    // Whole pictures only: it never stops in the middle of one.
    constexpr uint32_t kCycle = cfg::kDrawPictureMs + cfg::kDrawProudMs;
    uint32_t n = (soloEnd_ - now) / kCycle;
    if (n < 2) n = 2;
    soloEnd_ = now + n * kCycle;
    soloVariant_ = static_cast<uint8_t>(rng_.range(0, cfg::kDrawPictureCount - 1));
    lastProudCycle_ = 0;
  }
  soloMimicUntil_ = now;
  nextSoloMimicAt_ = now + rng_.range(cfg::kSoloMimicMinMs, cfg::kSoloMimicMaxMs);
  gazeUntil_ = now;
}

void BehaviorEngine::endSolo(uint32_t now) {
  solo_ = Solo::None;
  soloAsked_ = false;
  nextSoloAt_ = now + rng_.range(cfg::kSoloIdleMinMs, cfg::kSoloIdleMaxMs);
}

void BehaviorEngine::debugStartSolo(uint32_t now) {
  int k = static_cast<int>(lastSolo_) + 1;
  if (k >= static_cast<int>(Solo::Count)) k = 1;
  if (state_ != Activity::Idle && state_ != Activity::Engaged) enter(Activity::Idle, now);
  startSolo(static_cast<Solo>(k), now);
}

void BehaviorEngine::debugHiccups(uint32_t now) {
  hiccupsLeft_ = static_cast<int>(rng_.range(4, 6));
  nextHicAt_ = now;
}

void BehaviorEngine::updateSolo(const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  // Asked for by voice (update 25): it keeps at it even if it's tired, a song plays or it has
  // only just woken up.
  const bool asked = soloAsked_;
  const bool canSolo = awake && (wake_ == WakeMood::None || (asked && wake_ == WakeMood::Drowsy)) &&
                       (!music_ || asked) && !ctx.toolActive && !petActive_ &&
                       hiccupsLeft_ == 0 && !upsideDown_ && (!isSleepTime(ctx) || asked) && !batteryCritical_ &&
                       routine_ == Routine::None;
  if (solo_ != Solo::None) {
    if (!canSolo || static_cast<int32_t>(now - soloEnd_) >= 0) {
      endSolo(now);
      return;
    }
    // Drawing: a picture is finished → a proud little hop. The happy sound only for a
    // picture you asked for by name (update 25.2); its own pictures are shown quietly.
    if (solo_ == Solo::Drawing) {
      const uint32_t kCycle = drawPictureMs_ + cfg::kDrawProudMs;
      const uint32_t t = now - soloStart_;
      const uint32_t cycle = t / kCycle + 1;
      if (t % kCycle >= drawPictureMs_ && cycle != lastProudCycle_) {
        lastProudCycle_ = cycle;
        hopAt_ = now ? now : 1;
        if (drawNamed_) queueSound(SoundId::Happy, volumeFor(ctx) * 0.6f);
      }
    }
    // A short mimic every ~30 s: coding → serious or annoyed; reading → delighted, sad or
    // reading very carefully. Tea and drawing stay calm.
    if (static_cast<int32_t>(now - nextSoloMimicAt_) >= 0) {
      nextSoloMimicAt_ = now + rng_.range(cfg::kSoloMimicMinMs, cfg::kSoloMimicMaxMs);
      Expression m = Expression::Neutral;
      if (solo_ == Solo::Coding) {
        m = rng_.chance(0.6f) ? Expression::Focused : Expression::Angry;
      } else if (solo_ == Solo::Reading) {
        const uint32_t k = rng_.range(0, 2);
        m = k == 0 ? Expression::Excited : (k == 1 ? Expression::Sad : Expression::Focused);
      }
      if (m != Expression::Neutral) {
        soloMimic_ = m;
        soloMimicUntil_ = now + cfg::kSoloMimicMs;
      }
    }
    return;
  }
  if (!canSolo || reactions_.active() || static_cast<int32_t>(now - nextSoloAt_) < 0) return;
  if (rng_.chance(cfg::kSoloChillChance)) {  // just sit there this time
    nextSoloAt_ = now + rng_.range(cfg::kSoloIdleMinMs, cfg::kSoloIdleMaxMs);
    return;
  }
  Solo pick = static_cast<Solo>(rng_.range(1, static_cast<uint32_t>(Solo::Count) - 1));
  if (pick == lastSolo_) pick = static_cast<Solo>(static_cast<int>(pick) % (static_cast<int>(Solo::Count) - 1) + 1);
  startSolo(pick, now);
}

// ------------------------------------------------------------- hiccups -----
void BehaviorEngine::updateHiccups(const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  if (!awake) return;
  if (hiccupsLeft_ == 0) {
    // Not while a tool hides the face: a hiccup nobody can see is just a strange noise.
    if (static_cast<int32_t>(now - nextHiccupBoutAt_) >= 0 && !reactions_.active() && !music_ && solo_ == Solo::None &&
        wake_ == WakeMood::None &&
        !ctx.toolActive && routine_ == Routine::None) {
      hiccupsLeft_ = static_cast<int>(rng_.range(4, 6));
      nextHicAt_ = now;
    }
    return;
  }
  if (static_cast<int32_t>(now - nextHicAt_) < 0) return;
  if (react(ReactionKind::Hiccup, Expression::Surprised, 380, SoundId::Hic, HapticId::Tick, ctx, 0.7f)) {
    hopAt_ = now ? now : 1;
    --hiccupsLeft_;
    nextHicAt_ = now + rng_.range(1500, 3000);
    if (hiccupsLeft_ == 0) nextHiccupBoutAt_ = now + rng_.range(cfg::kHiccupMinMs, cfg::kHiccupMaxMs);
  } else {
    nextHicAt_ = now + 500;  // something more important is on the face: try again soon
  }
}

// ---------------------------------------------- petting session / award ----
void BehaviorEngine::updatePetting(const BehaviorContext& ctx, float dtMs) {
  const uint32_t now = ctx.now;
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  const bool touching = ctx.headDown || ctx.backDown;
  const bool wasTouching = touchHead_ || touchBack_;
  if (touching && !wasTouching) touchStart_ = now;
  // The hand leaves: the laughing eyes open again at once, a smile stays a little while
  // (longer after a long petting).
  if (!touching && wasTouching && awake && now - touchStart_ >= cfg::kPetShowMs) {
    if (reactions_.active() && reactions_.current().kind == ReactionKind::Pet) reactions_.clear();
    smileFor(now, awardReached_ && petActive_ ? cfg::kAfterglowMs : cfg::kAfterglowShortMs);
  }
  touchHead_ = ctx.headDown;
  touchBack_ = ctx.backDown;

  if (touching && awake) {
    if (!petActive_) {
      petActive_ = true;
      petAccumMs_ = 0.0f;
      awardReached_ = false;
      lastHeartAt_ = 0;
      if (solo_ != Solo::None) endSolo(now);
    }
    petAccumMs_ += dtMs > 200.0f ? 200.0f : dtMs;
    petLastTouch_ = now;
    emo_.petted(now, 0.0f);  // update 54: "petted first" (a sorry while petting counts)
    lastInteraction_ = now;
    lastStimulus_ = now;
    if (petAccumMs_ >= cfg::kBlushMs) awardReached_ = true;
    if (petAccumMs_ >= cfg::kHeartMs && (lastHeartAt_ == 0 || now - lastHeartAt_ >= cfg::kHeartEveryMs)) {
      lastHeartAt_ = now ? now : 1;
      haptic_ = HapticId::Tick;
      hapticPending_ = true;
    }
  } else if (petActive_ && (!awake || now - petLastTouch_ > cfg::kPetGapMs)) {
    petActive_ = false;
    if (awake && petAccumMs_ >= cfg::kPetShowMs) {
      if (awardReached_) queueSound(SoundId::Purr, volumeFor(ctx) * 0.6f);
      changeAffection(awardReached_ ? cfg::kAffectionPet : cfg::kAffectionPetShort);
      emo_.petted(now, awardReached_ ? 1.0f : 0.4f);  // update 54
      ++totalPets_;
      dirty_ = true;
    }
  }
}

// --------------------------------------------------------------- mood ------
void BehaviorEngine::applyMood(const Event& e, float hab, float sens) {
  const float cap = energyCap();
  switch (e.type) {
    case EventType::TouchMicro: mood_.add(0.03f, 0.0f, 0.0f, cap); break;
    case EventType::Tap: mood_.add(0.15f * hab, 0.0f, 0.02f, cap); break;
    case EventType::Pet: mood_.add(0.25f, -0.1f, 0.0f, cap); break;
    case EventType::PersonAppeared: mood_.add(0.05f, 0.2f, 0.0f, cap); break;
    case EventType::PersonMoved: mood_.add(0.0f, e.intensity > 0.5f ? 0.15f : 0.05f, 0.0f, cap); break;
    case EventType::MusicStarted: mood_.add(0.1f, 0.3f, 0.0f, cap); break;
    case EventType::GentleShake: mood_.add(0.0f, 0.2f * hab, 0.0f, cap); break;
    case EventType::StrongShake: mood_.add(-0.1f * sens, 0.4f, 0.0f, cap); break;
    case EventType::LightHit: mood_.add(-0.15f * sens, 0.3f, 0.0f, cap); break;
    case EventType::StrongHit: mood_.add(-0.35f * sens, 0.5f, 0.0f, cap); break;
    default: break;
  }
  // Update 54: the same things, felt.
  switch (e.type) {
    case EventType::LightHit: emo_.hit(e.t, 0.4f * sens); break;
    case EventType::StrongHit: emo_.hit(e.t, 1.0f); break;
    case EventType::StrongShake: emo_.frightened(0.5f); break;
    case EventType::Dropped: emo_.frightened(0.8f); break;
    case EventType::LoudSound: emo_.frightened(0.25f * hab); break;
    case EventType::PersonAppeared: emo_.thrilled(0.3f); break;
    case EventType::MusicStarted: emo_.thrilled(0.4f); break;
    case EventType::Tossed: emo_.thrilled(0.3f); break;
    case EventType::Tickle: emo_.thrilled(0.2f); break;
    default: break;
  }
}

// ------------------------------------------------------------- events ------
void BehaviorEngine::handle(const Event& e, const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const EventType t = e.type;

  // The song's tempo and beat, updated while it plays: only the bounce follows it (no mood,
  // no habituation, no reaction — it arrives twice a second).
  if (t == EventType::MusicTempo) {
    if (music_ && e.intensity >= cfg::kMusicMinBpm && e.intensity <= cfg::kMusicMaxBpm) {
      bpm_ = e.intensity;
      if (e.t != 0) beatAt_ = e.t;
      const bool hype = e.dirX > 0.5f;
      // Faster, or (too fast to see) bigger: chosen when the high point starts, and changed
      // during it only by a real change of tempo — a song near the limit (~160) no longer flips
      // between the two with every small wobble of the measured tempo (update 40).
      const float twice = 2.0f * bpm_;
      if (hype && !hype_) hypeFaster_ = twice <= cfg::kBounceMaxBpm;
      else if (hypeFaster_ && twice > cfg::kBounceMaxBpm * (1.0f + cfg::kBounceMaxMargin)) hypeFaster_ = false;
      else if (!hypeFaster_ && twice < cfg::kBounceMaxBpm * (1.0f - cfg::kBounceMaxMargin)) hypeFaster_ = true;
      hype_ = hype;
    }
    return;
  }

  // Update 51: the person's place every camera frame. No reaction, no mood, no habituation: the
  // eyes that already look at them follow at once (before: in steps, twice a second — the eyes
  // came late). Only someone already known; never while busy with its own thing.
  if (t == EventType::PersonTrack) {
    if (!havePerson_) return;
    rememberPerson(e, now);
    if (!busy() && static_cast<int32_t>(gazeUntil_ - now) > 0) {
      gazeX_ = clampf(personX_, -1.0f, 1.0f);
      gazeY_ = clampf(personY_ * cfg::kGazeVerticalScale + cfg::kGazeUpWhenPerson, -1.0f, 1.0f);
    }
    return;
  }

  switch (t) {
    case EventType::MusicStarted:
      music_ = true;
      bpm_ = e.intensity >= cfg::kMusicMinBpm && e.intensity <= cfg::kMusicMaxBpm ? e.intensity : 110.0f;
      beatAt_ = 0;
      hype_ = false;
      break;
    case EventType::MusicStopped: music_ = false; break;
    case EventType::BatteryLow: batteryLow_ = true; batteryCritical_ = false; break;
    case EventType::BatteryCritical: batteryLow_ = true; batteryCritical_ = true; break;
    case EventType::BatteryOk: batteryLow_ = false; batteryCritical_ = false; break;
    default: break;
  }
  if (batteryLow_ && mood_.energy > cfg::kEnergyCapLowBattery) mood_.energy = cfg::kEnergyCapLowBattery;

  const float hab = hab_.habituation(t, now);
  const float sens = hab_.sensitization(t, now);
  const int recentTaps = hab_.count(EventType::Tap, now, cfg::kAnnoyWindowMs);
  hab_.record(t, now);

  const bool interaction = isInteraction(t);
  // Spoken to, its hobby goes on: only a command that asks for something else stops it
  // (dance, look at me, a meal, the bath, another hobby — or a tool on the screen; update 25).
  const bool voice = t == EventType::VoiceWake || t == EventType::VoiceCommand || t == EventType::VoiceUnheard ||
                     t == EventType::VoiceClaps;
  if (interaction) {
    lastInteraction_ = now;
    if (solo_ != Solo::None) {
      if (!voice) endSolo(now);  // "oh! you're here"
    } else nextSoloAt_ = now + rng_.range(cfg::kSoloIdleMinMs, cfg::kSoloIdleMaxMs);
  }
  // A song puts its own hobby away (it listens, it dances) — but not one you asked for (update 30:
  // it did, although the asked one is meant to go on through music).
  if (t == EventType::MusicStarted && solo_ != Solo::None && !soloAsked_) endSolo(now);
  if (isStimulus(t)) lastStimulus_ = now;
  const bool wasHappy = emo_.level(Emotion::Joy) >= cfg::kEmoJoyShow;  // update 54: a hit out of the blue
  applyMood(e, hab, sens);

  // ---- memory: who cares about me, and how much
  bool missedYou = false;
  bool greet = false;
  if (isPositiveAttention(t)) {
    lastPositiveAt_ = now;
    if (interactionsToday_ < 0xFFFF) ++interactionsToday_;
    dirty_ = true;
    if (t == EventType::Tap) changeAffection(cfg::kAffectionTap);
    // Petting affection and totalPets are awarded once when the physical session ends.
    // (update 44: not over the song — its "hello" or "missed you" would take the song's place)
    if (t != EventType::VoiceClaps) {
      if (lonely_) missedYou = true;
      else if (!greetedToday_ && !night(ctx)) greet = true;
    }
  }
  if (t == EventType::LightHit) changeAffection(cfg::kAffectionLightHit);
  if (t == EventType::StrongHit) changeAffection(cfg::kAffectionStrongHit);
  if (t == EventType::Dropped) changeAffection(cfg::kAffectionDrop);

  if ((t == EventType::Tossed || t == EventType::Dropped) && routine_ != Routine::None) endRoutine(now, false);
  // Still cross from being woken badly: another knock makes it as cross as before, and no
  // greeting / "missed you" until it has made up.
  if (wake_ == WakeMood::Upset) {
    if (t == EventType::LightHit || t == EventType::StrongHit || t == EventType::StrongShake || t == EventType::Dropped)
      anger_ = 1.0f;
    missedYou = false;
    greet = false;
  }
  if (handleHandling(e, ctx)) return;
  const int soundsBefore = soundCount_;

  // A light daytime nap: someone comes in (the camera keeps a slow watch) → wakes up gently.
  // Without face detection (update 23) this is how it notices you.
  if (napWatching() && !voiceNapGrace(now) &&
      (t == EventType::PersonAppeared || (t == EventType::PersonMoved && e.intensity > 0.5f))) {
    rememberPerson(e, now);
    wakeFromSleep(ctx, false, false);
    lookAt(personX_, personY_, now);
    nextFaceGlanceAt_ = now + rng_.range(cfg::kFaceGlanceMinMs, cfg::kFaceGlanceMaxMs);
    return;
  }

  if (t == EventType::FaceSeen) {
    const bool isNew = !anyFace_ || now - lastFaceAt_ > cfg::kFaceNewAfterMs;
    if (isNew || e.intensity < cfg::kTooCloseResetSize) tooClose_ = false;
    rememberPerson(e, now);
    lastFaceAt_ = now;
    anyFace_ = true;
    if (napWatching() && !voiceNapGrace(now)) {  // a light daytime nap: someone's here → wakes up (gently)
      wakeFromSleep(ctx, false, false);
      lookAt(personX_, personY_, now);
      nextFaceGlanceAt_ = now + rng_.range(cfg::kFaceGlanceMinMs, cfg::kFaceGlanceMaxMs);
      return;
    }
    const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged || state_ == Activity::DrowsySleep;
    if (!awake) return;
    if (state_ == Activity::DrowsySleep && !night(ctx) && !voiceSleep_) {  // about to nap, and here's someone
      enter(Activity::Idle, now);
      lastInteraction_ = now;
    }
    // Too close: leans back for a moment (also while busy — it doesn't stop what it's doing).
    if (e.intensity >= cfg::kTooCloseFaceSize) {
      if (!tooClose_ && (leanBackAt_ == 0 || now - leanBackAt_ >= cfg::kLeanBackGapMs)) leanBackAt_ = now ? now : 1;
      tooClose_ = true;
    }
    if (reactions_.active() && reactions_.current().kind == ReactionKind::Lonely) reactions_.clear();
    if (morningGreetingPending_ && !greetedToday_ && isMorning(ctx)) playGreeting(ctx);
    if (busy()) {  // eyes on the work: a newcomer gets one quick glance
      if (isNew) busyGlance(now);
    } else if (static_cast<int32_t>(gazeUntil_ - now) > 0) {
      // Already looking at the person: follow the face, don't extend the stare.
      gazeX_ = clampf(personX_, -1.0f, 1.0f);
      gazeY_ = clampf(personY_ * cfg::kGazeVerticalScale + cfg::kGazeUpWhenPerson, -1.0f, 1.0f);
    } else if (isNew) {
      lookAt(personX_, personY_, now, cfg::kGazeHoldMs);  // noticed someone
      nextFaceGlanceAt_ = now + rng_.range(cfg::kFaceGlanceMinMs, cfg::kFaceGlanceMaxMs);
    }
    return;
  }

  // ---- copying the face (update 19): kept, shown in face() while it's fresh
  if (t == EventType::FacePose) {
    poseRoll_ = e.intensity;
    poseYaw_ = e.dirX;
    posePitch_ = e.dirY;
    poseAt_ = now ? now : 1;
    return;
  }
  if (t == EventType::Smile) {
    smiling_ = e.intensity > 0.5f;
    return;
  }
  // ---- peekaboo (update 19): stops its own thing, waits, laughs when you show up
  if (t == EventType::PeekHide) {
    const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
    const bool bigReaction = reactions_.active() && reactions_.current().priority >= 5;
    if (!awake || routine_ != Routine::None || upsideDown_ || bigReaction || wake_ == WakeMood::Upset) return;
    if (solo_ != Solo::None) endSolo(now);
    if (state_ == Activity::Idle) enter(Activity::Engaged, now);
    peek_ = true;
    peekSince_ = now;
    peekX_ = e.dirX;
    peekY_ = e.dirY;
    return;
  }
  if (t == EventType::PeekReveal) {
    if (!peek_) return;
    peek_ = false;
    react(ReactionKind::Peekaboo, Expression::Giggle, cfg::kDurPeekaboo, SoundId::Giggle, HapticId::Excite, ctx);
    hopAt_ = now ? now : 1;
    lastInteraction_ = now;
    lastPositiveAt_ = now;
    changeAffection(cfg::kAffectionPeekaboo);
    lookAt(peekX_, peekY_, now);
    return;
  }
  if (t == EventType::PeekGiveUp) {
    if (!peek_) return;
    peek_ = false;
    if (e.intensity > 0.5f)
      react(ReactionKind::PeekGiveUp, Expression::Sad, cfg::kDurPeekGiveUp, SoundId::None, HapticId::None, ctx);
    return;
  }

  switch (state_) {
    case Activity::Idle:
    case Activity::Engaged: {
      const bool wasIdle = state_ == Activity::Idle;
      if (wasIdle && isStimulus(t)) enter(Activity::Engaged, now);
      // Cross after a rude awakening: touches don't get their usual happy reactions — the time
      // the hand is on it soothes it (updateWake).
      if (wake_ == WakeMood::Upset && (t == EventType::Tap || t == EventType::Pet || t == EventType::Tickle ||
                                       t == EventType::TouchMicro))
        break;
      handleAwake(e, ctx, wasIdle, hab, recentTaps, wasHappy);
      break;
    }
    case Activity::Sleep: handleSleep(e, ctx); break;
    case Activity::DrowsySleep:
      if (interaction && t != EventType::Pet) drowsyDeadline_ = now + cfg::kDrowsyBeforeSleepMs;
      handleDrowsySleep(e, ctx);
      break;
  }

  // Special moments, only once the robot is actually awake.
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  // The special sound replaces the tap/wake one this event queued (never an older sound).
  if (awake && (missedYou || greet) && soundCount_ > soundsBefore) --soundCount_;
  if (awake && missedYou) {
    lonely_ = false;
    // "I missed you!" is also the day's hello (update 31: the next touch got a "good morning"
    // on top of it — the wrong way round).
    greetedToday_ = true;
    morningGreetingPending_ = false;
    dirty_ = true;
    mood_.add(0.4f, 0.3f, 0.0f, energyCap());
    react(ReactionKind::MissedYou, Expression::Excited, 3000, SoundId::Trill, HapticId::Excite, ctx);
  } else if (awake && greet) {
    playGreeting(ctx);
  }
}

void BehaviorEngine::handleAwake(const Event& e, const BehaviorContext& ctx, bool wasIdle, float hab,
                                 int recentTaps, bool wasHappy) {
  const uint32_t now = ctx.now;
  if (routine_ != Routine::None && (e.type == EventType::StrongShake || e.type == EventType::LightHit ||
                                    e.type == EventType::StrongHit)) {
    // Shaken or hit while eating / bathing: angry, puts it aside, comes back after a calm minute.
    reactions_.clear();
    react(ReactionKind::StrongHit, Expression::Angry, cfg::kDurAngry + 500, SoundId::Angry, HapticId::DoubleBuzz, ctx);
    calmUntil_ = now + cfg::kRoutineCalmMs;
    anyRough_ = true;
    return;
  }
  switch (e.type) {
    case EventType::TouchMicro: ++blinkReq_; break;

    case EventType::VoiceWake:
    case EventType::VoiceCommand:
    case EventType::VoiceUnheard:
    case EventType::VoiceClaps: handleVoice(e, ctx); break;

    case EventType::Tap:
      if (recentTaps >= cfg::kAnnoyAngryCount) {
        react(ReactionKind::Annoyed, Expression::Angry, cfg::kDurAngry, SoundId::Angry, HapticId::None, ctx, 0.6f);
      } else if (recentTaps >= cfg::kAnnoyConfusedCount) {
        react(ReactionKind::Annoyed, Expression::Confused, cfg::kDurConfused, SoundId::Confused, HapticId::None, ctx);
      } else if (hab < cfg::kHabituatedMicroOnly) {
        ++blinkReq_;  // habituated: only a tiny blink
      } else if (rng_.chance(0.6f)) {
        // "boop!": a little hop, curious eyes (the smile is kept for real affection)
        if (react(ReactionKind::Touch, Expression::Curious, cfg::kDurHappy, SoundId::Happy, HapticId::Tick, ctx, hab))
          hopAt_ = now ? now : 1;
      } else {
        react(ReactionKind::Touch, Expression::Surprised, cfg::kDurSurprised, SoundId::Surprise, HapticId::Tick, ctx, hab);
      }
      break;

    case EventType::Pet:
      // Petting = the happy face with a little laugh (same for head and back; the back
      // also trembles — see face()). It lingers for a moment after the hand leaves.
      if (anyTickle_ && now - lastTickleAt_ < 1500) break;  // part of a tickle, not a pet
      if (touchHead_ || touchBack_) {  // the hand is still there: laughing eyes (see face())
        react(ReactionKind::Pet, Expression::Happy, cfg::kDurHappy,
              rng_.chance(cfg::kPetLaughChance) ? SoundId::Happy : SoundId::None, HapticId::Purr, ctx, 0.5f);
      } else {  // a quick stroke that is already over: just the smile
        react(ReactionKind::Pet, Expression::Content, cfg::kDurHappy,
              rng_.chance(cfg::kPetLaughChance) ? SoundId::Happy : SoundId::None, HapticId::Purr, ctx, 0.5f);
        smileFor(now, cfg::kAfterglowShortMs);
      }
      break;

    case EventType::Tickle: {
      lastTickleAt_ = now;
      anyTickle_ = true;
      const int recent = hab_.count(EventType::Tickle, now, cfg::kTickleAnnoyWindowMs);
      if (recent >= cfg::kTickleAnnoyCount) {
        react(ReactionKind::Annoyed, Expression::Angry, cfg::kDurAngry, SoundId::Angry, HapticId::None, ctx, 0.6f);
      } else if (recent >= cfg::kTickleGrumpyCount) {
        react(ReactionKind::TickleGrumpy, Expression::Confused, cfg::kDurConfused, SoundId::Confused, HapticId::None, ctx, 0.7f);
      } else if (reactions_.active() && reactions_.current().kind == ReactionKind::Tickle) {
        reactions_.extendUntil(now + 1600);
      } else {
        react(ReactionKind::Tickle, Expression::Giggle, 1600, SoundId::Giggle, HapticId::Excite, ctx, 1.0f, true);
      }
      break;
    }

    case EventType::LoudSound:
      // Update 44: listening after its name, a clap is part of what you're telling it (two claps =
      // the song), not a bang to jump at.
      if (static_cast<int32_t>(listenUntil_ - now) > 0) break;
      // Like a real creature: the first bang makes it jump, the next ones less, then only a
      // blink — and after a quiet minute it is jumpy again.
      if (hab >= cfg::kLoudJumpFullHab) {
        if (react(ReactionKind::SoundJump, Expression::Surprised, 900, SoundId::None, HapticId::Tick, ctx)) {
          hopAt_ = now ? now : 1;
          ++blinkReq_;
        }
      } else if (hab >= cfg::kHabituatedMicroOnly) {
        react(ReactionKind::SoundJump, Expression::Surprised, 500, SoundId::None, HapticId::None, ctx);
      } else {
        ++blinkReq_;
      }
      break;

    case EventType::GentleShake:
      // Update 49: once = a short quiet look; shaken again soon = surprised / confused as before.
      if (hab_.count(EventType::GentleShake, ctx.now, cfg::kShakeConfusedWindowMs) < cfg::kShakeConfusedCount)
        react(ReactionKind::GentleShake, Expression::Surprised, cfg::kDurShakeGlance, SoundId::None, HapticId::None, ctx, hab);
      else if (rng_.chance(0.5f))
        react(ReactionKind::GentleShake, Expression::Surprised, cfg::kDurSurprised, SoundId::Surprise, HapticId::None, ctx, hab);
      else
        react(ReactionKind::GentleShake, Expression::Confused, cfg::kDurConfused, SoundId::Confused, HapticId::None, ctx, hab);
      break;

    case EventType::StrongShake:
      react(ReactionKind::StrongShake, Expression::Dizzy, cfg::kDurDizzy, SoundId::Dizzy, HapticId::DoubleBuzz, ctx);
      break;

    case EventType::LightHit:
      // Update 54: hit while it was happy - "why?!" (sad); already hurt - disappointed.
      if (wasHappy)
        react(ReactionKind::LightHit, Expression::Sad, cfg::kDurSad, SoundId::Sad, HapticId::None, ctx);
      else if (emo_.hurtShows())
        react(ReactionKind::LightHit, Expression::Hurt, cfg::kDurSad, SoundId::Hmph, HapticId::None, ctx, 0.6f);
      else if (rng_.chance(0.5f))
        react(ReactionKind::LightHit, Expression::Sad, cfg::kDurSad, SoundId::Sad, HapticId::None, ctx);
      else
        react(ReactionKind::LightHit, Expression::Surprised, cfg::kDurSurprised, SoundId::Surprise, HapticId::None, ctx);
      break;

    case EventType::StrongHit:
      // Update 54: never combative - a hard knock frightens and hurts it (it was angry before).
      if (wasHappy)
        react(ReactionKind::StrongHit, Expression::Sad, cfg::kDurSad + 1000, SoundId::Sad, HapticId::DoubleBuzz, ctx);
      else
        react(ReactionKind::StrongHit, Expression::Scared, cfg::kDurSad, SoundId::Surprise, HapticId::DoubleBuzz, ctx);
      break;

    case EventType::PersonAppeared:
      if (reactions_.active() && reactions_.current().kind == ReactionKind::Lonely) reactions_.clear();
      if (busy()) {  // busy: a quick glance, then back to work
        rememberPerson(e, now);
        busyGlance(now);
        // ...but the first one of the morning still gets the good-morning (update 23)
        if (morningGreetingPending_ && !greetedToday_ && isMorning(ctx)) playGreeting(ctx);
        break;
      }
      lookAtPerson(e, now);
      anchorX_ = personX_;
      anchorY_ = personY_;
      anyAnchor_ = true;
      ++blinkReq_;  // a blink: "oh — someone's here"
      // The first one in the morning (after a night's sleep) gets the good-morning.
      if (morningGreetingPending_ && !greetedToday_ && isMorning(ctx)) {
        playGreeting(ctx);
        break;
      }
      // Update 52.4: a hello for whoever shows up — warmer the closer you two are. Not for every
      // passer-by (one a minute at most), and not while it's hurt.
      if (arrivalHello_ && (lastArrivalHelloAt_ == 0 || now - lastArrivalHelloAt_ >= cfg::kArrivalHelloGapMs) &&
          !wantsSorry(now)) {
        const bool close = affection_ >= cfg::kGreetingAffection;
        if (react(ReactionKind::Greeting, close ? Expression::Excited : Expression::Happy,
                  close ? cfg::kDurArrivalHello + 500 : cfg::kDurArrivalHello, SoundId::Trill, HapticId::None, ctx,
                  close ? 0.6f : 0.45f)) {
          lastArrivalHelloAt_ = now ? now : 1;
          hopAt_ = now ? now : 1;
          break;
        }
      }
      react(ReactionKind::PersonSeen, Expression::Curious,
            rng_.range(cfg::kDurCuriousMin, cfg::kDurCuriousMax), SoundId::None, HapticId::None, ctx);
      break;

    case EventType::PersonLeft:  // (update 52.4 looked after them a little sad; taken out in 53.2)
      break;


    case EventType::PersonMoved: {
      rememberPerson(e, now);
      if (busy()) break;  // doesn't stare at you while it is busy (but knows where you are)
      // Update 23 — follows movement, not fidgeting: it looks when you move somewhere (or
      // show up after a quiet spell), keeps its eyes on you while you keep going, and lets go
      // ~2.5 s after you settle — small movements in the same place (typing, sipping) don't
      // renew the stare; the glances back every 8–20 s keep it in touch.
      const float dx = personX_ - anchorX_, dy = personY_ - anchorY_;
      const bool shifted = !anyAnchor_ || dx * dx + dy * dy > cfg::kFollowShift * cfg::kFollowShift;
      const bool looking = static_cast<int32_t>(gazeUntil_ - now) > 0;
      if (looking) {  // already looking: the eyes go where you go
        gazeX_ = clampf(personX_, -1.0f, 1.0f);
        gazeY_ = clampf(personY_ * cfg::kGazeVerticalScale + cfg::kGazeUpWhenPerson, -1.0f, 1.0f);
      }
      if (shifted || wasIdle) {
        lookAt(personX_, personY_, now);
        anchorX_ = personX_;
        anchorY_ = personY_;
        anyAnchor_ = true;
        if (reactions_.active() && reactions_.current().kind == ReactionKind::PersonSeen) {
          reactions_.extendUntil(now + rng_.range(cfg::kDurCuriousMin, cfg::kDurCuriousMax));
        } else if (wasIdle || (e.intensity > 0.5f && !looking)) {
          react(ReactionKind::PersonSeen, Expression::Curious,
                rng_.range(cfg::kDurCuriousMin, cfg::kDurCuriousMax), SoundId::None, HapticId::None, ctx);
        }
      }
      break;
    }

    case EventType::MusicStarted:
      react(ReactionKind::Music, Expression::Excited, cfg::kDurExcited, SoundId::Trill, HapticId::Excite, ctx);
      break;

    default: break;
  }
}

// Voice commands (update 24). Awake (or just woken from dozing off) — the microphone is off in
// sleep. The tools (clock, dice, coin) are opened by Robot; here the face answers.
void BehaviorEngine::handleVoice(const Event& e, const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const bool personKnown = havePerson_ && now - lastPersonAt_ <= cfg::kFaceMemoryMs;
  if (e.type == EventType::VoiceWake) {
    // "Hi ESP": "!" between the eyes, a questioning "woo-ee?", and it looks at you, listening.
    listenUntil_ = now + cfg::kVoiceListenMs;
    alertAt_ = now ? now : 1;
    reactions_.clear();
    react(ReactionKind::Voice, Expression::Surprised, cfg::kDurVoiceAlert, SoundId::Huh, HapticId::None, ctx);
    lookAt(personKnown ? personX_ : 0.0f, personKnown ? personY_ : 0.0f, now, cfg::kVoiceListenMs);
    return;
  }
  listenUntil_ = 0;
  gazeUntil_ = now;  // no more "listening" stare
  if (e.type == EventType::VoiceClaps) {  // update 44: two claps after its name — the song, and it dances
    if (wake_ == WakeMood::Upset) {  // still cross from being woken badly: no song
      react(ReactionKind::Voice, Expression::Grumpy, cfg::kNapGrumbleMs, SoundId::Hmph, HapticId::None, ctx, 0.7f);
      return;
    }
    alertAt_ = 0;
    dropCurrentTask(now);
    reactions_.clear();
    const uint32_t len = soundDurationMs(SoundId::Song) + cfg::kSongDanceTailMs;
    danceUntil_ = now + len;
    songAt_ = now ? now : 1;
    songUntil_ = now + len;
    react(ReactionKind::Voice, Expression::Cool, len, SoundId::Song, HapticId::None, ctx, cfg::kSongVolume);
    hopAt_ = now ? now : 1;
    return;
  }
  if (e.type == EventType::VoiceUnheard) {  // listened, didn't understand: puzzled, and a "?" (update 42)
    alertAt_ = 0;
    questionAt_ = now ? now : 1;
    react(ReactionKind::Voice, Expression::Confused, cfg::kDurConfused, SoundId::Confused, HapticId::None, ctx, 0.6f);
    return;
  }
  const VoiceCommand cmd = static_cast<VoiceCommand>(static_cast<int>(e.intensity));
  // Still cross from being woken badly: only "I love you" and "sorry" get through.
  if (wake_ == WakeMood::Upset && cmd != VoiceCommand::Love && cmd != VoiceCommand::Sorry && cmd != VoiceCommand::WeWon) {
    react(ReactionKind::Voice, Expression::Grumpy, cfg::kNapGrumbleMs, SoundId::Hmph, HapticId::None, ctx, 0.7f);
    return;
  }
  switch (cmd) {
    case VoiceCommand::Time:
    case VoiceCommand::Dice:
    case VoiceCommand::Coin:  // the tool is on the screen: a small "okay!"
      react(ReactionKind::Voice, Expression::Happy, 800, SoundId::Happy, HapticId::None, ctx, 0.6f);
      break;
    case VoiceCommand::Dance:
      dropCurrentTask(now);  // (update 25: a meal or a bath stops too — it was asked)
      danceUntil_ = now + cfg::kVoiceDanceMs;
      react(ReactionKind::Voice, Expression::Excited, cfg::kDurExcited, SoundId::Sing, HapticId::Excite, ctx, 0.8f);
      hopAt_ = now ? now : 1;
      break;
    case VoiceCommand::Sleep:
      danceUntil_ = 0;
      songUntil_ = 0;
      if (routine_ != Routine::None) endRoutine(now, false);
      if (solo_ != Solo::None) endSolo(now);
      wake_ = WakeMood::None;
      react(ReactionKind::Yawn, Expression::Yawn, cfg::kDurYawn, SoundId::Yawn, HapticId::None, ctx, 0.6f);
      voiceSleep_ = true;
      enter(Activity::DrowsySleep, now);
      voiceSleep_ = true;  // (enter() keeps it only while dozing off)
      drowsyDeadline_ = now + cfg::kVoiceSleepDrowsyMs;
      break;
    case VoiceCommand::Love:
      if (wake_ == WakeMood::Upset) {  // melts a cross robot a lot
        anger_ -= 0.5f;
        lastSootheAt_ = now ? now : 1;
      }
      changeAffection(cfg::kAffectionVoiceLove);
      emo_.loved();  // update 54 (hurt: it takes it, but the joy waits for a sorry)
      mood_.add(0.3f, 0.1f, 0.0f, energyCap());
      blushUntil_ = now + cfg::kDurVoiceLove;
      lastHeartAt_ = now ? now : 1;
      react(ReactionKind::Voice, Expression::Content, cfg::kDurVoiceLove, SoundId::Purr, HapticId::PurrSoft, ctx, 0.8f);
      break;
    case VoiceCommand::Hello:
      react(ReactionKind::Voice, Expression::Excited, cfg::kDurExcited, SoundId::Trill, HapticId::Excite, ctx);
      hopAt_ = now ? now : 1;
      break;
    case VoiceCommand::HowAreYou:  // shows how it really is
      if (mood_.energy < 0.3f || sleepyAfterLunch(now) || bedtime_) {
        react(ReactionKind::Voice, Expression::Yawn, cfg::kDurYawn, SoundId::Yawn, HapticId::None, ctx, 0.6f);
      } else if (lonely_) {
        lonely_ = false;
        react(ReactionKind::MissedYou, Expression::Excited, 3000, SoundId::Trill, HapticId::Excite, ctx);
      } else if (mood_.valence < -0.2f) {
        react(ReactionKind::Voice, Expression::Sad, cfg::kDurSad, SoundId::Sad, HapticId::None, ctx, 0.6f);
      } else if (mood_.valence > 0.3f || affection_ >= cfg::kGreetingAffection) {
        react(ReactionKind::Voice, Expression::Happy, cfg::kDurHappy + 500, SoundId::Happy, HapticId::Tick, ctx);
        hopAt_ = now ? now : 1;
      } else {
        react(ReactionKind::Voice, Expression::Content, cfg::kDurHappy, SoundId::Purr, HapticId::None, ctx, 0.6f);
      }
      break;
    // ---- update 25: eating, the bath, its hobbies, "look at me" — it stops what it's doing
    case VoiceCommand::Eat: voiceMeal(-1, Dish::None, ctx); break;
    case VoiceCommand::EatToast:
    case VoiceCommand::EatEgg:
    case VoiceCommand::EatCereal:
    case VoiceCommand::EatKabab:
    case VoiceCommand::EatNoodles:
    case VoiceCommand::EatBurger:
    case VoiceCommand::EatSoup:
    case VoiceCommand::EatPizza:
    case VoiceCommand::EatSalad:  // the dishes are in the same order as the commands
      voiceMeal(-1, static_cast<Dish>(static_cast<int>(Dish::Toast) + static_cast<int>(cmd) - static_cast<int>(VoiceCommand::EatToast)), ctx);
      break;
    case VoiceCommand::Bath:
      dropCurrentTask(now);
      reactions_.clear();
      startBath(now);
      react(ReactionKind::Voice, Expression::Happy, 800, SoundId::Happy, HapticId::None, ctx, 0.6f);
      break;
    case VoiceCommand::Read: voiceSolo(Solo::Reading, -1, now); break;
    case VoiceCommand::Tea: voiceSolo(Solo::Tea, -1, now); break;
    case VoiceCommand::Code: voiceSolo(Solo::Coding, -1, now); break;
    case VoiceCommand::Draw: voiceSolo(Solo::Drawing, -1, now); break;
    case VoiceCommand::DrawHouse:
    case VoiceCommand::DrawCat:
    case VoiceCommand::DrawFlower:
    case VoiceCommand::DrawSun:
    case VoiceCommand::DrawHeart:
    case VoiceCommand::DrawSelf:
    case VoiceCommand::DrawCar:  // the pictures are in the same order: house, cat, flower, sun, heart, itself, car
      voiceSolo(Solo::Drawing, static_cast<int>(cmd) - static_cast<int>(VoiceCommand::DrawHouse), now);
      break;
    case VoiceCommand::LookAtMe:
      // One microphone can't tell where the voice came from: where it last saw someone move,
      // or straight ahead (where whoever talks to it usually is).
      dropCurrentTask(now);
      lookAt(personKnown ? personX_ : 0.0f, personKnown ? personY_ : 0.0f, now, cfg::kVoiceLookMs);
      ++blinkReq_;
      react(ReactionKind::Voice, Expression::Happy, cfg::kDurHappy, SoundId::None, HapticId::None, ctx);
      break;
    // ---- update 52.3: talking to it
    case VoiceCommand::Insult: {
      // Hurt, never cross: the closer you are, the more it hurts ("I didn't expect that from
      // you"). Insulted again while still hurt: it sulks.
      // Update 54: the emotion engine keeps the grudge (deeper the closer you are; it fades slowly).
      emo_.insulted(now);
      changeAffection(-cfg::kAffectionInsult);
      mood_.add(-0.35f, -0.1f, 0.0f, energyCap());
      dropCurrentTask(now);
      danceUntil_ = 0;
      blushUntil_ = 0;
      if (emo_.sulking())  // hurt again and again: it sulks
        react(ReactionKind::Voice, Expression::Grumpy, cfg::kDurSulk, SoundId::Hmph, HapticId::None, ctx, 0.6f);
      else if (affection_ >= cfg::kGreetingAffection * 0.5f)  // "I didn't expect that from you"
        react(ReactionKind::Voice, Expression::Hurt, cfg::kDurSad + 1500, SoundId::Sad, HapticId::None, ctx, 0.6f);
      else
        react(ReactionKind::Voice, Expression::Sad, cfg::kDurSad, SoundId::Sad, HapticId::None, ctx, 0.6f);
      break;
    }
    case VoiceCommand::Sorry: {
      const bool hurt = wantsSorry(now);
      if (!hurt) {  // nothing to forgive: "for what?" — curious and a "huh?" (52.3b: the puzzled face and
        // its sound were the same as "I didn't understand", so it looked as if it hadn't heard)
        questionAt_ = now ? now : 1;
        react(ReactionKind::Voice, Expression::Curious, cfg::kDurConfused, SoundId::Huh, HapticId::None, ctx, 0.6f);
        break;
      }
      if (wake_ == WakeMood::Upset) {
        anger_ -= 0.5f;
        lastSootheAt_ = now ? now : 1;
      }
      // Update 54: graded - a small grudge ends with one sorry; a real one takes a few (or petting
      // first); a sulk barely moves for a sorry alone. (Not hurt, only cross or low: comforted.)
      switch (emo_.apologized(now)) {
        case Emotions::Sorry::Softened:
          mood_.add(0.15f, 0.0f, 0.0f, energyCap());
          react(ReactionKind::Voice, emo_.sulking() ? Expression::Grumpy : Expression::Hurt, cfg::kDurSad, SoundId::Hmph,
                HapticId::None, ctx, 0.35f);
          break;
        case Emotions::Sorry::Forgiven:
        case Emotions::Sorry::NothingToForgive:
          mood_.add(0.3f, 0.05f, 0.0f, energyCap());
          react(ReactionKind::Voice, Expression::Content, cfg::kDurHappy + 500, SoundId::Purr, HapticId::PurrSoft, ctx, 0.7f);
          break;
      }
      break;
    }
    case VoiceCommand::Praise:
      emo_.praised();
      if (emo_.hurtShows()) {  // still hurt: a small, unsure smile
        react(ReactionKind::Voice, Expression::Calm, cfg::kDurHappy, SoundId::None, HapticId::None, ctx);
        break;
      }
      changeAffection(cfg::kAffectionVoiceLove);
      mood_.add(0.25f, 0.1f, 0.0f, energyCap());
      blushUntil_ = now + cfg::kDurHappy + 1000;
      react(ReactionKind::Voice, Expression::Happy, cfg::kDurHappy + 1000, SoundId::Sparkle, HapticId::Tick, ctx, 0.8f);
      hopAt_ = now ? now : 1;
      break;
    case VoiceCommand::Kiss:
      if (emo_.hurtShows()) {  // still hurt: turns it down
        react(ReactionKind::Voice, Expression::Grumpy, cfg::kNapGrumbleMs, SoundId::Hmph, HapticId::None, ctx, 0.5f);
        break;
      }
      changeAffection(cfg::kAffectionVoiceLove);
      emo_.loved();
      mood_.add(0.2f, 0.05f, 0.0f, energyCap());
      blushUntil_ = now + cfg::kDurVoiceLove;
      lastHeartAt_ = now ? now : 1;
      react(ReactionKind::Voice, Expression::Content, cfg::kDurVoiceLove, SoundId::Kiss, HapticId::Tick, ctx, 0.8f);
      break;
    case VoiceCommand::AskLove:
      if (emo_.hurtShows()) {
        react(ReactionKind::Voice, Expression::Hurt, cfg::kDurSad, SoundId::Sad, HapticId::None, ctx, 0.5f);
      } else if (affection_ >= cfg::kGreetingAffection) {  // of course!
        blushUntil_ = now + cfg::kDurVoiceLove;
        lastHeartAt_ = now ? now : 1;
        react(ReactionKind::Voice, Expression::Happy, cfg::kDurVoiceLove, SoundId::Trill, HapticId::PurrSoft, ctx, 0.8f);
        hopAt_ = now ? now : 1;
      } else {  // shy: maybe...
        blushUntil_ = now + cfg::kDurHappy;
        react(ReactionKind::Voice, Expression::Content, cfg::kDurHappy, SoundId::Purr, HapticId::None, ctx, 0.5f);
      }
      break;
    case VoiceCommand::Bye:
      react(ReactionKind::Voice, Expression::Sad, cfg::kDurHappy, SoundId::Sad, HapticId::None, ctx, 0.4f);
      break;
    case VoiceCommand::Thanks:
      emo_.praised();
      mood_.add(0.1f, 0.0f, 0.0f, energyCap());
      react(ReactionKind::Voice, Expression::Happy, cfg::kDurHappy, SoundId::Happy, HapticId::None, ctx, 0.6f);
      break;
    case VoiceCommand::ImSad:  // comforts you
      react(ReactionKind::Voice, Expression::Content, cfg::kDurVoiceLove, SoundId::Purr, HapticId::PurrSoft, ctx, 0.5f);
      break;
    case VoiceCommand::WeWon:  // update 52.3: the show (Robot) does the rest; it stops what it was doing
      dropCurrentTask(now);
      lastInteraction_ = now;
      break;
    default: break;
  }
  if (cmd >= VoiceCommand::Eat && cmd <= VoiceCommand::DrawCar && cmd != VoiceCommand::Bath)
    react(ReactionKind::Voice, Expression::Happy, 800, SoundId::Happy, HapticId::None, ctx, 0.6f);  // "okay!"
}

void BehaviorEngine::dropCurrentTask(uint32_t now) {
  if (routine_ != Routine::None) endRoutine(now, false);
  if (solo_ != Solo::None) endSolo(now);
  danceUntil_ = 0;
  songUntil_ = 0;  // (update 44: the sunglasses come off too)
}

// A meal asked for by voice (update 25). It counts as the day's meal when it's about that meal's
// time (and it hasn't eaten it yet); otherwise it's a snack and the day's meals stay as they were.
void BehaviorEngine::voiceMeal(int kind, Dish dish, const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const int minute = ctx.minuteOfDay;
  auto itsTime = [&](MealKind m) {  // (a clock that lost its power can't tell: a snack — update 28)
    const int late = minute - mealMinute(m);
    return ctx.clockKnown && !mealDoneToday(m) && late >= -cfg::kVoiceMealEarlyMin && late <= cfg::kMealLateMaxMin;
  };
  MealKind m;
  if (dish != Dish::None) {
    m = static_cast<MealKind>((static_cast<int>(dish) - 1) / 3);  // breakfast 1..3, lunch 4..6, dinner 7..9
  } else if (kind >= 0) {
    m = static_cast<MealKind>(kind);
  } else {  // "time to eat": the meal it's time for — or what fits the time of day
    m = minute < cfg::kVoiceSnackLunchFromMin ? MealKind::Breakfast
                                             : (minute < cfg::kVoiceSnackDinnerFromMin ? MealKind::Lunch : MealKind::Dinner);
    for (int i = 0; i < static_cast<int>(MealKind::Count); ++i)
      if (itsTime(static_cast<MealKind>(i))) {
        m = static_cast<MealKind>(i);
        break;
      }
  }
  dropCurrentTask(now);
  reactions_.clear();
  startMeal(m, now, dish, itsTime(m));
}

// A hobby asked for by voice (update 25). picture: a drawing asked for by name ("draw a cat"):
// it draws just that one, quicker (30 s), shows it proudly with a happy sound, and that's the
// end of the drawing (update 25.2). "draw something" (picture < 0) draws a few pictures of its
// own, as always (75 s each, shown quietly).
void BehaviorEngine::voiceSolo(Solo kind, int picture, uint32_t now) {
  dropCurrentTask(now);
  startSolo(kind, now);
  soloAsked_ = true;
  if (kind == Solo::Drawing && picture >= 0) {
    soloVariant_ = static_cast<uint8_t>(picture);
    drawPictureMs_ = cfg::kVoiceDrawPictureMs;
    drawNamed_ = true;
    soloEnd_ = now + drawPictureMs_ + cfg::kDrawProudMs;
  }
}

void BehaviorEngine::handleSleep(const Event& e, const BehaviorContext& ctx) {
  // Update 41: from the night's sleep only a pet wakes it (a tap or a brushing hand in the
  // dark only makes it stir); from a nap a tap or a tickle too.
  const bool nightSleep = (sleepKindPending_ ? night(ctx) : sleepKind_ == SleepKind::Night);
  switch (e.type) {
    case EventType::Tap:
    case EventType::Tickle:
      if (nightSleep) {
        react(ReactionKind::Stir, Expression::Sleeping, cfg::kDurStir, SoundId::None, HapticId::None, ctx, 1.0f, true);
        break;
      }
      wakeFromSleep(ctx, false, false);
      break;
    // Woken gently: a pet.
    case EventType::Pet:
      wakeFromSleep(ctx, false, false);
      break;
    // Woken rudely: a knock, a hard shake (being dropped / flipped: handleHandling).
    case EventType::LightHit:
    case EventType::StrongHit:
    case EventType::StrongShake:
      wakeFromSleep(ctx, true, true);
      break;
    // A gentle shake (or a noise, if the microphone were on): it only stirs in its sleep.
    case EventType::GentleShake:
    case EventType::LoudSound:
      react(ReactionKind::Stir, Expression::Sleeping, cfg::kDurStir, SoundId::None, HapticId::None, ctx, 1.0f, true);
      break;
    default: break;  // the microphone is off while sleeping (the camera too, except in a light nap)
  }
}

void BehaviorEngine::handleDrowsySleep(const Event& e, const BehaviorContext& ctx) {
  switch (e.type) {
    // Spoken to while dozing off (update 24): awake again and listening — unless it is
    // "go to sleep" (once more).
    case EventType::VoiceWake:
    case EventType::VoiceCommand:
    case EventType::VoiceUnheard:
    case EventType::VoiceClaps:
      if (e.type == EventType::VoiceCommand && static_cast<int>(e.intensity) == static_cast<int>(VoiceCommand::Sleep)) {
        voiceSleep_ = true;
        if (static_cast<int32_t>(drowsyDeadline_ - (ctx.now + cfg::kVoiceSleepDrowsyMs)) > 0)
          drowsyDeadline_ = ctx.now + cfg::kVoiceSleepDrowsyMs;
        break;
      }
      enter(Activity::Idle, ctx.now);
      handleVoice(e, ctx);
      break;
    // About to nap because nobody was around — and here's someone: not sleepy any more
    // (update 23; at night it only looks).
    case EventType::PersonAppeared:
    case EventType::PersonMoved:
      if (!night(ctx) && !voiceSleep_) {
        enter(Activity::Idle, ctx.now);
        lastInteraction_ = ctx.now;
      }
      lookAtPerson(e, ctx.now);
      break;
    case EventType::Tickle:
      enter(Activity::Idle, ctx.now);
      react(ReactionKind::Tickle, Expression::Giggle, 1600, SoundId::Giggle, HapticId::Excite, ctx, 1.0f, true);
      break;
    case EventType::Tap:
      enter(Activity::Idle, ctx.now);
      react(ReactionKind::Touch, Expression::Happy, cfg::kDurHappy, SoundId::Happy, HapticId::Tick, ctx);
      break;
    case EventType::Pet: {
      react(ReactionKind::Pet, Expression::Calm, cfg::kDurHappy, SoundId::None, HapticId::PurrSoft, ctx);
      // Petting at bedtime: falls asleep sooner (but never in less than 15 s).
      uint32_t earliest = ctx.now + 15000;
      uint32_t sooner = drowsyDeadline_ - cfg::kPetSpeedsSleepMs;
      drowsyDeadline_ = static_cast<int32_t>(sooner - earliest) > 0 ? sooner : earliest;
      break;
    }
    default: handleCommon(e, ctx); break;
  }
}

// Shared reactions for the two drowsy states.
void BehaviorEngine::handleCommon(const Event& e, const BehaviorContext& ctx) {
  switch (e.type) {
    case EventType::GentleShake:
      react(ReactionKind::GentleShake, Expression::Confused, cfg::kDurConfused, SoundId::None, HapticId::None, ctx);
      break;
    case EventType::StrongShake:
      react(ReactionKind::StrongShake, Expression::Dizzy, cfg::kDurDizzy, SoundId::Dizzy, HapticId::DoubleBuzz, ctx);
      break;
    case EventType::LightHit:
      react(ReactionKind::LightHit, Expression::Angry, 1500, SoundId::None, HapticId::None, ctx);
      break;
    case EventType::StrongHit:
      react(ReactionKind::StrongHit, Expression::Angry, cfg::kDurAngry, SoundId::Angry, HapticId::DoubleBuzz, ctx);
      break;
    case EventType::PersonAppeared:
    case EventType::PersonMoved:
      lookAtPerson(e, ctx.now);
      break;
    case EventType::LoudSound:
      react(ReactionKind::SoundJump, Expression::Surprised, 900, SoundId::None, HapticId::None, ctx);
      break;
    default: break;
  }
}

// ------------------------------------------------------------- update ------
void BehaviorEngine::update(const BehaviorContext& ctx) {
  const uint32_t now = ctx.now;
  const float dt = static_cast<float>(now - lastUpdate_);
  lastUpdate_ = now;
  const bool personRecentlySeen = havePerson_ && now - lastPersonAt_ < cfg::kLonelyPresenceGraceMs;
  // Update 54: the feelings first (they move the mood's baseline).
  {
    const bool awakeNow = state_ == Activity::Idle || state_ == Activity::Engaged;
    emo_.update(dt, now, affection_, now - lastPositiveAt_, awakeNow, night(ctx), personRecentlySeen);
    const float h = emo_.level(Emotion::Hurt);  // the grudge is kept across restarts: save when it moved
    if (h > hurtSaved_ + 0.05f || h < hurtSaved_ - 0.05f) {
      hurtSaved_ = h;
      dirty_ = true;
    }
  }
  mood_.setValenceBase(cfg::kValenceBaseMin + cfg::kValenceBaseSpan * affection_ +
                       ((lonely_ && !personRecentlySeen) ? cfg::kLonelyBaselineOffset : 0.0f) + emo_.valenceBias());
  // A nap refreshes faster than a night (otherwise a tired afternoon is a nap every hour).
  const bool napping = state_ == Activity::Sleep && !sleepKindPending_ && sleepKind_ != SleepKind::Night;
  mood_.update(dt, state_ == Activity::Sleep, energyCap(), napping ? cfg::kNapRestoreMul : 1.0f);
  reactions_.update(now);
  lastNight_ = night(ctx);
  bedtime_ = bedtime(ctx);
  // Peekaboo: the camera stopped telling (it went to sleep, was restarted): stop waiting.
  if (peek_ && (now - peekSince_ > cfg::kPeekGiveUpMs + 2000 ||
                (state_ != Activity::Idle && state_ != Activity::Engaged)))
    peek_ = false;
  updatePetting(ctx, dt);
  updateWake(ctx, dt);

  const bool sleepTime = isSleepTime(ctx);
  switch (state_) {
    case Activity::Engaged:
      if (now - lastStimulus_ >= cfg::kEngagedTimeoutMs) enter(Activity::Idle, now);
      [[fallthrough]];  // an engaged robot can still get sleepy
    case Activity::Idle: {
      // Asking for the clock, the dice or the coin is company too.
      if (ctx.toolInUse) lastInteraction_ = now;
      // The conditions are the ones whyAwake() reports (a nap / the night with the light on
      // also waits until nobody has moved about for a while; it finishes its dinner / bath).
      if (sleepTime && whyAwake(ctx) == 0) {
        enter(Activity::DrowsySleep, now);
        // you switched the light off for the night: a yawn, and asleep soon (update 41)
        if (night(ctx) && lightsOff(ctx)) drowsyDeadline_ = now + cfg::kNightDarkDrowsyMs;
      }
      break;
    }
    case Activity::DrowsySleep:
      // Dozing off at night and the light comes back on before 02:00: awake again (update 41).
      if (night(ctx) && !sleepTime && !voiceSleep_) {
        enter(Activity::Idle, now);
        break;
      }
      // A song keeps it from dozing off — unless you told it to go to sleep (update 34: it then
      // stayed half asleep for as long as the music played).
      if (music_ && !voiceSleep_) {
        const uint32_t hold = now + cfg::kDrowsyBeforeSleepMs;
        if (static_cast<int32_t>(hold - drowsyDeadline_) > 0) drowsyDeadline_ = hold;
      } else if (static_cast<int32_t>(now - drowsyDeadline_) >= 0) {
        enter(Activity::Sleep, now);
      }
      break;
    case Activity::Sleep: {
      // Like a body clock, not a timer (update 16):
      //  night sleep — in the morning: night over, rested (≥ 7 h), and the lights on if there
      //                is a light sensor (in any case after 12 h, once the night is over);
      //  dark nap    — when the light comes on (someone's home);
      //  tired nap   — after 45 min (or on seeing someone, see FaceSeen).
      if (sleepKindPending_) {
        sleepKindPending_ = false;
        sleepAtNight_ = night(ctx);
        sleepKind_ = sleepAtNight_ ? SleepKind::Night
                                   : (ctx.lightAvailable && ctx.darkLong ? SleepKind::DarkNap : SleepKind::TiredNap);
      }
      const uint32_t slept = now - sleepStart_;
      const bool nightNow = night(ctx);
      // A nap still going when the night comes is the night's sleep now: a light switched on
      // at midnight doesn't wake it, nor does the end of a tired nap (update 23). Its 8 hours
      // count from here (update 41: asleep since 19:00, it would be up at 03:00).
      if (sleepKind_ != SleepKind::Night && nightNow) {
        sleepKind_ = SleepKind::Night;
        sleepStart_ = now;
        sleepAfterBoot_ = false;  // its sleep is known from here
      }
      bool wake = false;
      switch (sleepKind_) {
        case SleepKind::Night:
          // Update 41: 8 h and it's up, light or no light (before, it waited for the morning
          // and the lights on — a dark room kept it asleep for 12 h). After a power cut it
          // doesn't know how long it was up: up when the night is over.
          wake = slept >= cfg::kNightSleepMs || (sleepAfterBoot_ && !nightNow);
          break;
        case SleepKind::DarkNap:
          wake = ctx.lightOn && slept >= cfg::kNapMinMs;  // no time limit: it's dark because nobody's home
          break;
        case SleepKind::TiredNap: wake = slept >= cfg::kTiredNapMaxMs; break;
      }
      if (backNap_) wake = false;  // update 46: on its back it sleeps until it's stood up (or touched)
      if (wake) {
        // a whole night's sleep: the first face of the morning gets the greeting
        if (!nightNow && slept >= cfg::kNightTypeSleepMs && !greetedToday_) morningGreetingPending_ = true;
        wakeFromSleep(ctx, false, false);
      }
      break;
    }
  }

  updateRoutine(ctx, dt);
  updateSolo(ctx);
  updateHiccups(ctx);

  // Loneliness: awake, daytime, and nobody has paid attention for hours.
  const bool awakeNow = state_ == Activity::Idle || state_ == Activity::Engaged;
  if (!lonely_ && awakeNow && !personRecentlySeen && !night(ctx) &&
      now - lastPositiveAt_ >= cfg::kLonelyAfterMs) {
    lonely_ = true;
    nextLonelySighAt_ = now + rng_.range(cfg::kLonelySighMinMs, cfg::kLonelySighMaxMs);
  }
  if (lonely_ && awakeNow && static_cast<int32_t>(now - nextLonelySighAt_) >= 0) {
    // Being visible is companionship: don't sigh at someone who is right there.
    if (!personRecentlySeen)
      react(ReactionKind::Lonely, Expression::Sad, 2500, SoundId::Sad, HapticId::None, ctx, 0.5f);
    nextLonelySighAt_ = now + rng_.range(cfg::kLonelySighMinMs, cfg::kLonelySighMaxMs);
  }

  // Remember where the person is and glance back at them now and then.
  if (awakeNow && !busy() && havePerson_ && now - lastPersonAt_ <= cfg::kFaceMemoryMs &&
      static_cast<int32_t>(gazeUntil_ - now) <= 0 && static_cast<int32_t>(now - nextFaceGlanceAt_) >= 0) {
    lookAt(personX_, personY_, now, cfg::kFaceGlanceMs);
    nextFaceGlanceAt_ = now + rng_.range(cfg::kFaceGlanceMinMs, cfg::kFaceGlanceMaxMs);
  } else if (static_cast<int32_t>(gazeUntil_ - now) > 0 && static_cast<int32_t>(now - nextFaceGlanceAt_) >= 0) {
    nextFaceGlanceAt_ = now + rng_.range(cfg::kFaceGlanceMinMs, cfg::kFaceGlanceMaxMs);
  }

  // Still upside down? Keep protesting, getting grumpier.
  if (upsideDown_ && static_cast<int32_t>(now - nextUpsideProtestAt_) >= 0) {
    ++upsideProtests_;
    const bool grumpy = upsideProtests_ >= 2;
    react(ReactionKind::UpsideDown, grumpy ? Expression::Angry : Expression::Confused, 2500,
          grumpy ? SoundId::Angry : SoundId::Confused, HapticId::None, ctx);
    nextUpsideProtestAt_ = now + cfg::kUpsideProtestEveryMs;
  }

  // Occasional yawns when drowsy or tired.
  const bool drowsy = state_ == Activity::DrowsySleep;
  const bool tired = (state_ == Activity::Idle || state_ == Activity::Engaged) &&
                     (mood_.energy < 0.3f || sleepyAfterLunch(now) || bedtime_) && solo_ == Solo::None &&
                     wake_ == WakeMood::None && routine_ == Routine::None;
  if (drowsy || tired) {
    // after midnight the first yawn comes within the bedtime interval
    if (bedtime_ && static_cast<int32_t>(nextYawnAt_ - (now + cfg::kBedtimeYawnMaxMs)) > 0)
      nextYawnAt_ = now + rng_.range(cfg::kBedtimeYawnMinMs / 2, cfg::kBedtimeYawnMaxMs);
    if (static_cast<int32_t>(now - nextYawnAt_) >= 0) {
      react(ReactionKind::Yawn, Expression::Yawn, cfg::kDurYawn, SoundId::Yawn, HapticId::None, ctx, 0.6f);
      nextYawnAt_ = now + (sleepyAfterLunch(now) ? rng_.range(35000, 60000)
                           : (bedtime_ && !drowsy && mood_.energy >= 0.3f)
                               ? rng_.range(cfg::kBedtimeYawnMinMs, cfg::kBedtimeYawnMaxMs)
                               : rng_.range(cfg::kYawnIntervalMinMs, cfg::kYawnIntervalMaxMs));
    }
  } else {
    nextYawnAt_ = now + rng_.range(cfg::kYawnIntervalMinMs, cfg::kYawnIntervalMaxMs);
  }
}

// --------------------------------------------------------------- face ------
FaceDirective BehaviorEngine::face(uint32_t now) const {
  FaceDirective d;
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  Expression base = Expression::Neutral;
  switch (state_) {
    case Activity::Sleep: base = Expression::Sleeping; break;
    case Activity::DrowsySleep: base = Expression::Sleepy; break;
    default: {
      // Resting face = just the eyes. Only bad moods (and exhaustion) show on their own;
      // the smile is a reward (afterglow of a long petting), not a permanent state.
      const Expression m = mood_.expression();
      base = (m == Expression::Angry || m == Expression::Sad || m == Expression::Sleepy) ? m : Expression::Neutral;
      if (base == Expression::Angry) base = Expression::Hurt;  // update 54: hurt, never cross on its own
      if (affection_ >= cfg::kAffectionContentFaceThreshold &&
          (m == Expression::Happy || m == Expression::Excited))
        base = Expression::Content;  // positive mood becomes a subtle smile at high affection
      // Update 54: the strongest feeling shows on the resting face.
      switch (emo_.dominant()) {
        case Emotion::Fear: base = Expression::Scared; break;
        case Emotion::Sadness:
        case Emotion::Loneliness: base = Expression::Sad; break;
        case Emotion::Joy:
          if (base == Expression::Neutral) base = Expression::Content;
          break;
        default: break;
      }
      // After a long petting the happy face just stays a little longer.
      if (static_cast<int32_t>(afterglowUntil_ - now) > 0 && anyAfterglow_) base = Expression::Content;
      // Update 55: held in a hand - curious about it.
      if (lifted_ && liftOn_ && base == Expression::Neutral) base = Expression::Curious;
      // ...but a grudge doesn't go away with a petting: disappointed, or sulking (update 54).
      if (emo_.sulking()) base = Expression::Grumpy;
      else if (emo_.hurtShows()) base = Expression::Hurt;
      // Busy with its own thing: normal eyes, now and then a very short mimic.
      if (solo_ != Solo::None && static_cast<int32_t>(soloMimicUntil_ - now) > 0) base = soloMimic_;
      // Drawing: showing the finished picture proudly.
      if (solo_ == Solo::Drawing &&
          (now - soloStart_) % (drawPictureMs_ + cfg::kDrawProudMs) >= drawPictureMs_)
        base = Expression::Happy;
      // Voice (update 24): all ears after "Hi ESP"; dancing when asked to.
      if (static_cast<int32_t>(listenUntil_ - now) > 0) base = Expression::Curious;
      if (static_cast<int32_t>(danceUntil_ - now) > 0) base = Expression::Happy;
      if (static_cast<int32_t>(songUntil_ - now) > 0) base = Expression::Cool;  // the song: too cool (update 44)
      // Woken badly and still cross: as cross as it gets, then grumpy while it calms down.
      if (wake_ == WakeMood::Upset) {
        if (anger_ > cfg::kAngerShowMax) base = Expression::Angry;
        else if (anger_ > cfg::kAngerShowGrumpy) base = Expression::Grumpy;
      }
      if (routine_ != Routine::None && !aside_) {
        const float p = phaseDur_ ? phaseClock_ / static_cast<float>(phaseDur_) : 0.0f;
        switch (phase_) {
          case RoutinePhase::Eat: base = Expression::Neutral; break;
          case RoutinePhase::Yum: base = Expression::Happy; break;
          case RoutinePhase::Burp: base = p < 0.25f ? Expression::Surprised : Expression::Happy; break;
          case RoutinePhase::Brush:
            base = p >= 1.0f - static_cast<float>(cfg::kSparkleMs) / cfg::kBrushMs ? Expression::Happy : Expression::Neutral;
            break;
          case RoutinePhase::Bath:
          case RoutinePhase::BathShake:
          case RoutinePhase::BathClean: base = Expression::Happy; break;
          default: break;
        }
      }
      break;
    }
  }
  if (reactions_.active()) {
    d.expr = reactions_.current().expr;
    d.stir = reactions_.current().stir;
  } else {
    d.expr = base;
  }

  // A hand resting on it: the happy (laughing) face, the same for head and back; the back
  // adds a small tremble. Only a LONG petting looks different: the head gets squished a
  // little and sways, the back trembles harder (purring).
  const bool bigReaction = reactions_.active() && reactions_.current().priority >= 5;
  const bool tickling = reactions_.active() && reactions_.current().kind == ReactionKind::Tickle;
  const bool upset = awake && wake_ == WakeMood::Upset;
  if (upset && (touchHead_ || touchBack_)) {
    // being soothed: no happy face yet — it softens (the anger goes down), a little tremble
    // once it's only grumpy
    if (touchBack_ && anger_ <= cfg::kAngerShowMax) d.purr = 1;
  } else if (awake && !bigReaction && !tickling && (touchHead_ || touchBack_) && now - touchStart_ >= cfg::kPetShowMs) {
    d.expr = Expression::Happy;
    const bool longPet = petActive_ && awardReached_;
    if (touchHead_) {
      if (longPet) {
        d.sway = cfg::kHeadPatSwayPx;
        d.squish = cfg::kHeadPatSquish;
      }
    } else {
      d.purr = longPet ? 2 : 1;
    }
    d.stir = false;
  }
  if (awake && !upset && petActive_ && awardReached_) d.blush = true;
  if (awake && static_cast<int32_t>(blushUntil_ - now) > 0) d.blush = true;  // "I love you"
  if (awake && alertAt_ != 0 && now - alertAt_ < cfg::kVoiceAlertMs) d.alertAt = alertAt_;  // "Hi ESP" → "!"
  if (awake && questionAt_ != 0 && now - questionAt_ < cfg::kVoiceQuestionMs) d.questionAt = questionAt_;  // "?"
  if (awake && !upset && lastHeartAt_ != 0 && now - lastHeartAt_ < 1600) d.heartAt = lastHeartAt_;
  if (hopAt_ != 0 && now - hopAt_ < 400) d.hopAt = hopAt_;
  if (awake && leanBackAt_ != 0 && now - leanBackAt_ < cfg::kLeanBackMs) d.leanBackAt = leanBackAt_;
  if (awake && songAt_ != 0 && static_cast<int32_t>(songUntil_ - now) > 0) {  // sunglasses (update 44)
    d.shadesAt = songAt_;
    d.shadesUntil = songUntil_;
  }
  if (awake) {
    d.solo = solo_;
    d.soloStart = soloStart_;
    d.soloVariant = soloVariant_;
    d.drawPictureMs = drawPictureMs_;
  }
  if (awake && routine_ != Routine::None && !aside_) {
    d.routine = phase_;
    d.routineStart = phaseStart_;
    d.routineProgress = phaseDur_ ? clampf(phaseClock_ / static_cast<float>(phaseDur_), 0.0f, 1.0f) : 0.0f;
    d.dish = dish_;
    if (phase_ == RoutinePhase::Eat)
      d.foodLeft = bites_ ? 1.0f - static_cast<float>(bitesTaken_) / static_cast<float>(bites_) : 1.0f;
    else
      d.foodLeft = 0.0f;
    if (biteAt_ != 0 && now - biteAt_ < 900) d.biteAt = biteAt_;
    // embarrassed after the burp
    if (phase_ == RoutinePhase::Burp && d.routineProgress >= 0.25f) d.blush = true;
  }

  if (state_ == Activity::DrowsySleep) {
    d.sleepyLids = 0.45f;
  } else if (state_ == Activity::Sleep) {
    d.sleepyLids = 0.3f;  // startled-in-sleep faces look grumpy & sleepy
  } else if (mood_.energy < 0.4f) {
    d.sleepyLids = (0.4f - mood_.energy) * 1.2f;
  }
  if (awake && sleepyAfterLunch(now) && d.sleepyLids < cfg::kPostLunchLids) d.sleepyLids = cfg::kPostLunchLids;
  if (awake && bedtime_ && d.sleepyLids < cfg::kBedtimeLids) d.sleepyLids = cfg::kBedtimeLids;  // after midnight (update 41)
  if (awake) {  // just woken up: half-open eyes, slowly opening
    const float wl = wakeLids(now);
    if (wl > d.sleepyLids) d.sleepyLids = wl;
  }

  if (static_cast<int32_t>(gazeUntil_ - now) > 0) {
    d.gazeOverride = true;
    d.gazeX = gazeX_;
    d.gazeY = gazeY_;
  }
  // Peekaboo: waiting, curious, the eyes searching a little around where you were.
  if (peek_ && awake) {
    if (!reactions_.active()) d.expr = Expression::Curious;
    const float ph = 2.0f * 3.14159265f * static_cast<float>((now - peekSince_) % 1600u) / 1600.0f;
    d.gazeOverride = true;
    d.gazeX = clampf(peekX_ + cfg::kPeekSearchGaze * std::sin(ph), -1.0f, 1.0f);
    d.gazeY = clampf(peekY_ + 0.4f * cfg::kPeekSearchGaze * std::sin(2.0f * ph), -1.0f, 1.0f);
  }
  // Copying the face: while it looks at you and has nothing else going on.
  const bool mimic = awake && !busy() && !peek_ && !reactions_.active() && wake_ == WakeMood::None && !touchHead_ &&
                     !touchBack_ && poseAt_ != 0 && now - poseAt_ < cfg::kMimicFreshMs;
  if (mimic) {
    d.headRoll = poseRoll_;
    d.headYaw = poseYaw_;
    d.headPitch = posePitch_;
    if (smiling_ && (d.expr == Expression::Neutral || d.expr == Expression::Content || d.expr == Expression::Curious))
      d.expr = Expression::Happy;
  }
  // Sulking: as cross as it gets, it looks away from you (down and to the other side).
  if (upset && anger_ > cfg::kAngerShowMax) {
    const bool personKnown = havePerson_ && now - lastPersonAt_ <= cfg::kFaceMemoryMs;
    d.gazeOverride = true;
    d.gazeX = personKnown ? (personX_ >= 0.0f ? -0.8f : 0.8f) : 0.7f;
    d.gazeY = 0.35f;
  }
  if (music_ && state_ != Activity::Sleep && !isSleepingExpression(d.expr)) {
    // The song's high points: a bounce on every beat instead of every other one — or, when that
    // would be too fast to see, a bigger bounce at the same speed.
    const bool drowsy = state_ == Activity::DrowsySleep;
    const bool hype = hype_ && !drowsy;
    const bool faster = hype && hypeFaster_;
    d.bounceBpm = faster ? 2.0f * bpm_ : bpm_;
    // lock onto the beat while it is fresh (the detector sends one every ~0.5 s)
    if (beatAt_ != 0 && static_cast<int32_t>(now - beatAt_) < static_cast<int32_t>(cfg::kBeatFreshMs))
      d.bounceBeatAt = beatAt_;
    d.bounceAmp = drowsy ? 1.0f : (hype && !faster ? cfg::kBounceHypeAmp : cfg::kBounceAmp);
  } else if (awake && static_cast<int32_t>(danceUntil_ - now) > 0) {  // "dance" (update 24): no song needed
    d.bounceBpm = cfg::kVoiceDanceBpm;
    d.bounceAmp = cfg::kBounceHypeAmp;
  } else if (d.routine == RoutinePhase::Bath) {  // singing in the bath: a gentle sway, notes float up
    d.bounceBpm = 84.0f;
    d.bounceAmp = 1.5f;
  }
  d.blinkRequest = blinkReq_;
  return d;
}

bool BehaviorEngine::popSound(SoundRequest& out) {
  if (soundCount_ == 0) return false;
  out = sounds_[0];
  for (int i = 1; i < soundCount_; ++i) sounds_[i - 1] = sounds_[i];
  --soundCount_;
  return true;
}

bool BehaviorEngine::popHaptic(HapticId& out) {
  if (!hapticPending_) return false;
  out = haptic_;
  hapticPending_ = false;
  return true;
}

}  // namespace robot
