// =============================================================================
// BehaviorRoutine.cpp — برنامه‌ی روزانه: سه وعده غذا (بعدش مسواک) و حمام یک شب درمیان
// زمان وعده‌ها از بیدار شدنِ صبح حساب می‌شود (با کمی نوسان)؛ اگر صبح دیده نشده، ساعت پیش‌فرض.
// =============================================================================
#include "behavior/BehaviorEngine.h"

#include "config/Config.h"
#include "util/MathUtil.h"

namespace robot {

const char* routineName(Routine r) {
  switch (r) {
    case Routine::None: return "none";
    case Routine::Meal: return "meal";
    case Routine::Bath: return "bath";
    default: return "?";
  }
}

const char* routinePhaseName(RoutinePhase p) {
  switch (p) {
    case RoutinePhase::None: return "none";
    case RoutinePhase::Eat: return "eat";
    case RoutinePhase::Yum: return "yum";
    case RoutinePhase::Burp: return "burp";
    case RoutinePhase::Brush: return "brush";
    case RoutinePhase::Bath: return "bath";
    case RoutinePhase::BathShake: return "shake";
    case RoutinePhase::BathClean: return "clean";
    default: return "?";
  }
}

const char* mealName(MealKind m) {
  switch (m) {
    case MealKind::Breakfast: return "breakfast";
    case MealKind::Lunch: return "lunch";
    case MealKind::Dinner: return "dinner";
    default: return "?";
  }
}

const char* dishName(Dish d) {
  switch (d) {
    case Dish::None: return "none";
    case Dish::Toast: return "toast";
    case Dish::Egg: return "fried egg";
    case Dish::Cereal: return "cereal";
    case Dish::Kabab: return "chelow kabab";
    case Dish::Noodles: return "noodles";
    case Dish::Burger: return "burger";
    case Dish::Soup: return "soup";
    case Dish::Pizza: return "pizza";
    case Dish::Salad: return "salad";
    default: return "?";
  }
}

// ------------------------------------------------------------ schedule -----
void BehaviorEngine::rollRoutineDay() {
  mealsDone_ = 0;
  bathTriedToday_ = false;
  wakeMinute_ = -1;
  postLunch_ = false;
  for (int i = 0; i < static_cast<int>(MealKind::Count); ++i) {
    const int jit = i == static_cast<int>(MealKind::Breakfast) ? cfg::kBreakfastJitterMin : cfg::kMealJitterMin;
    mealJitter_[i] = static_cast<int8_t>(static_cast<int>(rng_.range(0, 2 * jit)) - jit);
  }
  bathJitter_ = static_cast<int8_t>(rng_.range(0, cfg::kBathJitterMin));
}

// The meals follow the morning wake-up. Update 28: only a real night's sleep ending in the
// morning counts — a long nap in a dark room (nobody home all day) ending at 17:00 put
// breakfast at 17:30 and lunch at 22:30.
void BehaviorEngine::noteMorningWake(int minute) {
  if (sleepKind_ != SleepKind::Night || minute >= cfg::kMorningWakeLatestMin) return;
  if (wakeMinute_ < 0) wakeMinute_ = minute;  // naps later in the day don't move the meals
}

int BehaviorEngine::mealMinute(MealKind m) const {
  static const int kAfterWake[3] = {cfg::kBreakfastAfterWakeMin, cfg::kLunchAfterWakeMin, cfg::kDinnerAfterWakeMin};
  static const int kDefault[3] = {cfg::kBreakfastDefaultMin, cfg::kLunchDefaultMin, cfg::kDinnerDefaultMin};
  const int i = static_cast<int>(m);
  const int base = wakeMinute_ >= 0 ? wakeMinute_ + kAfterWake[i] : kDefault[i];
  return base + mealJitter_[i];
}

int BehaviorEngine::bathMinute() const {
  return mealMinute(MealKind::Dinner) + cfg::kBathAfterDinnerMin + bathJitter_;
}

bool BehaviorEngine::bathDueToday() const {
  return static_cast<uint8_t>(static_cast<uint8_t>(dayIndex_ & 0xFFu) - bathDay_) >= cfg::kBathEveryDays;
}

// --------------------------------------------------------------- phases ----
void BehaviorEngine::setPhase(RoutinePhase p, uint32_t now, uint32_t durMs) {
  phase_ = p;
  phaseStart_ = now;
  phaseDur_ = durMs;
  phaseClock_ = 0.0f;
}

void BehaviorEngine::startMeal(MealKind m, uint32_t now, Dish dish, bool counts) {
  if (solo_ != Solo::None) endSolo(now);
  routine_ = Routine::Meal;
  meal_ = m;
  snack_ = !counts;
  if (counts) mealsDone_ |= static_cast<uint8_t>(1u << static_cast<int>(m));  // one try a day: missed is missed
  dish_ = dish != Dish::None ? dish : static_cast<Dish>(1 + 3 * static_cast<int>(m) + static_cast<int>(rng_.range(0, 2)));
  bites_ = rng_.range(cfg::kMealBitesMin, cfg::kMealBitesMax);
  bitesTaken_ = 0;
  biteAt_ = 0;
  aside_ = false;
  anyRough_ = false;
  gazeUntil_ = now;  // eyes on the food
  setPhase(RoutinePhase::Eat, now, rng_.range(cfg::kMealEatMinMs, cfg::kMealEatMaxMs));
}

void BehaviorEngine::startBath(uint32_t now) {
  if (solo_ != Solo::None) endSolo(now);
  routine_ = Routine::Bath;
  bathTriedToday_ = true;
  dish_ = Dish::None;
  aside_ = false;
  anyRough_ = false;
  nextSingAt_ = 1500;
  gazeUntil_ = now;
  setPhase(RoutinePhase::Bath, now, rng_.range(cfg::kBathMinMs, cfg::kBathMaxMs));
}

void BehaviorEngine::endRoutine(uint32_t now, bool finished) {
  if (finished) {
    if (routine_ == Routine::Meal && meal_ == MealKind::Lunch && !snack_) {  // (a snack doesn't make it sleepy)
      postLunch_ = true;
      postLunchUntil_ = now + cfg::kPostLunchDrowsyMs;
    }
    if (routine_ == Routine::Bath) {
      bathDay_ = static_cast<uint8_t>(dayIndex_ & 0xFFu);
      dirty_ = true;
    }
  }
  routine_ = Routine::None;
  snack_ = false;
  phase_ = RoutinePhase::None;
  dish_ = Dish::None;
  aside_ = false;
  anyRough_ = false;
  biteAt_ = 0;
  nextSoloAt_ = now + rng_.range(cfg::kSoloIdleMinMs, cfg::kSoloIdleMaxMs);
}

void BehaviorEngine::debugStartMeal(uint32_t now, int meal) {
  if (meal < 0 || meal >= static_cast<int>(MealKind::Count)) meal = (lastDebugMeal_ + 1) % 3;
  lastDebugMeal_ = meal;
  if (state_ != Activity::Idle && state_ != Activity::Engaged) enter(Activity::Idle, now);
  if (routine_ != Routine::None) endRoutine(now, false);
  reactions_.clear();
  startMeal(static_cast<MealKind>(meal), now);
}

void BehaviorEngine::debugStartBath(uint32_t now) {
  if (state_ != Activity::Idle && state_ != Activity::Engaged) enter(Activity::Idle, now);
  if (routine_ != Routine::None) endRoutine(now, false);
  reactions_.clear();
  startBath(now);
}

// --------------------------------------------------------------- update ----
void BehaviorEngine::updateRoutine(const BehaviorContext& ctx, float dtMs) {
  const uint32_t now = ctx.now;
  const bool awake = state_ == Activity::Idle || state_ == Activity::Engaged;
  if (postLunch_ && static_cast<int32_t>(postLunchUntil_ - now) <= 0) postLunch_ = false;
  if (testMode_ && routine_ == Routine::None) return;  // update 42: no meals / bath during a test
  const bool rough = anyRough_ && static_cast<int32_t>(calmUntil_ - now) > 0;

  if (routine_ != Routine::None) {
    if (!awake || batteryCritical_) {
      endRoutine(now, false);
      return;
    }
    // Set aside: a tool is open, it is upside down, or it is still angry about being shaken.
    if (ctx.toolActive || upsideDown_ || rough) {
      if (!aside_) {
        aside_ = true;
        asideSince_ = now;
      }
      if (now - asideSince_ >= cfg::kRoutineAsideMaxMs) endRoutine(now, false);  // too long: skipped
      return;
    }
    if (aside_) {
      aside_ = false;
      if (now - asideSince_ >= cfg::kRoutineAsideMaxMs) {
        endRoutine(now, false);
        return;
      }
      gazeUntil_ = now;  // back to it
    }
    // A pet, a tap's reaction, a glance...: it stops for a moment and then carries on.
    const bool paused = reactions_.active() || ctx.headDown || ctx.backDown;
    if (!paused) phaseClock_ += dtMs > 200.0f ? 200.0f : dtMs;
    const bool done = phaseClock_ >= static_cast<float>(phaseDur_);
    const float vol = volumeFor(ctx);

    switch (phase_) {
      case RoutinePhase::Eat: {
        const float interval = static_cast<float>(phaseDur_) / static_cast<float>(bites_);
        uint32_t should = static_cast<uint32_t>(phaseClock_ / interval);
        if (should > bites_) should = bites_;
        if (should > bitesTaken_) {
          bitesTaken_ = should;
          biteAt_ = now ? now : 1;
          queueSound(SoundId::Chomp, vol * 0.5f);
        }
        if (done) {
          setPhase(RoutinePhase::Yum, now, cfg::kYumMs);
          queueSound(SoundId::Yum, vol * 0.8f);
          mood_.add(0.15f, 0.0f, 0.0f, energyCap());
          hopAt_ = now ? now : 1;
        }
        break;
      }
      case RoutinePhase::Yum:
        if (done) {
          if (rng_.chance(cfg::kBurpChance)) {
            setPhase(RoutinePhase::Burp, now, cfg::kBurpMs);
            queueSound(SoundId::Burp, vol * 0.7f);
            hopAt_ = now ? now : 1;
          } else {
            setPhase(RoutinePhase::Brush, now, cfg::kBrushMs);
            queueSound(SoundId::Scrub, vol * 0.6f);
          }
        }
        break;
      case RoutinePhase::Burp:
        if (done) {
          setPhase(RoutinePhase::Brush, now, cfg::kBrushMs);
          queueSound(SoundId::Scrub, vol * 0.6f);
        }
        break;
      case RoutinePhase::Brush: {
        // scrub sounds now and then, the sparkle at the end
        const float sparkleAt = static_cast<float>(cfg::kBrushMs - cfg::kSparkleMs);
        const float before = phaseClock_ - (paused ? 0.0f : (dtMs > 200.0f ? 200.0f : dtMs));
        if (before < 2000.0f && phaseClock_ >= 2000.0f) queueSound(SoundId::Scrub, vol * 0.6f);
        if (before < sparkleAt && phaseClock_ >= sparkleAt) queueSound(SoundId::Sparkle, vol * 0.7f);
        if (done) endRoutine(now, true);
        break;
      }
      case RoutinePhase::Bath:
        if (phaseClock_ >= static_cast<float>(nextSingAt_)) {
          if (!music_) queueSound(SoundId::Sing, vol * 0.6f);
          nextSingAt_ += cfg::kBathSingEveryMs;
        }
        if (done) {
          setPhase(RoutinePhase::BathShake, now, cfg::kBathShakeMs);
          haptic_ = HapticId::DoubleBuzz;  // shakes itself dry
          hapticPending_ = true;
        }
        break;
      case RoutinePhase::BathShake:
        if (done) {
          setPhase(RoutinePhase::BathClean, now, cfg::kBathCleanMs);
          queueSound(SoundId::Sparkle, vol * 0.7f);
          mood_.add(0.1f, 0.0f, 0.0f, energyCap());
        }
        break;
      case RoutinePhase::BathClean:
        if (done) endRoutine(now, true);
        break;
      default:
        endRoutine(now, false);
        break;
    }
    return;
  }

  // ---- time for something? (only while awake; asleep = it waits, very late = skipped today)
  if (!awake) return;
  // Update 28: meals and the bath go by the clock — a clock that lost its power would serve
  // them at any hour, so then there are none (asked for by voice they still are). And nothing
  // starts in the night (23:00–06:00): a late morning made the dinner and the bath slip there,
  // and they kept it up.
  if (!ctx.clockKnown) return;
  const int minute = ctx.minuteOfDay;
  const bool nightNow = night(ctx);
  // It also waits while it does what you asked (a hobby, a dance) or listens for a command.
  const bool busyForYou = soloAsked_ || static_cast<int32_t>(danceUntil_ - now) > 0 ||
                          static_cast<int32_t>(listenUntil_ - now) > 0;
  const bool canStart = wake_ == WakeMood::None && !ctx.toolActive && !upsideDown_ && !music_ && !petActive_ &&
                        !ctx.headDown && !ctx.backDown && !busyForYou &&
                        !reactions_.active() && hiccupsLeft_ == 0 && !batteryCritical_ && !rough;
  for (int i = 0; i < static_cast<int>(MealKind::Count); ++i) {
    const MealKind m = static_cast<MealKind>(i);
    if (mealDoneToday(m)) continue;
    const int late = minute - mealMinute(m);
    if (late < 0) continue;
    if (late > cfg::kMealLateMaxMin || nightNow) {
      mealsDone_ |= static_cast<uint8_t>(1u << i);  // too late now; no hunger, no sadness
      continue;
    }
    if (canStart) startMeal(m, now);
    return;  // due: wait for a good moment
  }
  if (!bathTriedToday_ && bathDueToday()) {
    const int late = minute - bathMinute();
    if (late < 0) return;
    if (late > cfg::kBathLateMaxMin || nightNow) {
      bathTriedToday_ = true;  // tomorrow evening then
      return;
    }
    if (canStart) startBath(now);
  }
}

}  // namespace robot
