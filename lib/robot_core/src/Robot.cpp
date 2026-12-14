#include "Robot.h"

#include "voice/VoiceCommands.h"

#include <cstdarg>
#include <cstdio>

#include "config/Config.h"
#include "util/Jalali.h"
#include "util/MathUtil.h"

namespace robot {

void Robot::begin(uint32_t now, uint32_t seed) {
  now_ = now;
  begunAt_ = now;
  behavior_.begin(now, seed);
  ui_.begin(now, seed);
  renderer_.begin(seed, now);
  qHead_ = qCount_ = 0;
  soundCount_ = 0;
  party_.skip(now);
  party_.poll(now, nullptr, 0);
  victory_.skip(now);
  victory_.poll(now, nullptr, 0);
  lastNoticedAt_ = 0;
  log("boot");
}

// ------------------------------------------------- update 38: birthday ----
void Robot::restoreState(const PersistentState& s) {
  behavior_.importState(s);
  const bool ok = s.birthdayMonth >= 1 && s.birthdayMonth <= 12 && s.birthdayDay >= 1 &&
                  s.birthdayDay <= jalaliMonthDays(0, s.birthdayMonth);
  bMonth_ = ok ? s.birthdayMonth : 0;
  bDay_ = ok ? s.birthdayDay : 0;
  bFlags_ = s.birthdayFlags;
  partyDay_ = s.partyDay;
  birthdayDirty_ = false;
}

PersistentState Robot::persistentState() const {
  PersistentState s = behavior_.exportState();
  s.birthdayMonth = static_cast<uint8_t>(bMonth_);
  s.birthdayDay = static_cast<uint8_t>(bDay_);
  s.birthdayFlags = bFlags_;
  s.partyDay = partyDay_;
  return s;
}

void Robot::setBirthday(int month, int day) {
  if (month < 1 || month > 12 || day < 1 || day > jalaliMonthDays(0, month)) return;
  if (month != bMonth_ || day != bDay_) partyDay_ = 0;  // a new date: its party is still to come
  bMonth_ = month;
  bDay_ = day;
  bFlags_ |= PersistentState::kBirthdayAsked;
  birthdayDirty_ = true;
  log("birthday %d/%d", month, day);
}

void Robot::clearBirthday() {
  bMonth_ = bDay_ = 0;
  bFlags_ = 0;
  partyDay_ = 0;
  birthdayDirty_ = true;
}

bool Robot::birthdayToday() const {
  if (bMonth_ == 0 || calendarDay_ == 0 || !clockKnown_) return false;
  return jalaliIsBirthday(bMonth_, bDay_, jalaliFromDays2000(calendarDay_));
}

void Robot::startParty(uint32_t now) {
  if (intro_.active()) return;
  party_.start(now, soundDurationMs(SoundId::BirthdaySong));
  if (calendarDay_ != 0) partyDay_ = calendarDay_;
  birthdayDirty_ = true;
  log("birthday party!");
}

// The party: its sounds and buzzes, when it starts, and what ends it early.
void Robot::partyStep(uint32_t now) {
  const Activity a = behavior_.activity();
  const bool awake = a == Activity::Idle || a == Activity::Engaged;
  if (!party_.active()) {
    // Today is the day, it hasn't been celebrated, and somebody is here (seen, or just touched
    // it / spoke to it) while it isn't busy with something of its own.
    const bool someone = present_ || (lastNoticedAt_ != 0 && now - lastNoticedAt_ < cfg::kPartyNoticeMs);
    if (someone && awake && partyDay_ != calendarDay_ && birthdayToday() && !intro_.active() && !victory_.active() &&
        ui_.mode(now) == UiMode::Face &&
        behavior_.activeReaction() == ReactionKind::None && behavior_.routine() == Routine::None &&
        behavior_.solo() == Solo::None && !behavior_.batteryCritical())
      startParty(now);
    if (!party_.active()) return;
  }
  // It falls asleep or the battery is empty: the party ends.
  if (!awake || behavior_.batteryCritical()) party_.skip(now);
  const float vol = BehaviorEngine::night(context()) ? cfg::kVolumeQuiet : cfg::kVolumeDay;
  PartyCue cues[8];
  const int n = party_.poll(now, cues, 8);
  for (int i = 0; i < n; ++i) {
    switch (cues[i]) {
      case PartyCue::Appear:
        queueSound(SoundId::Trill, vol);
        haptic_.start(HapticId::Excite, now);
        break;
      case PartyCue::Song: queueSound(SoundId::BirthdaySong, vol); break;
      case PartyCue::CandleOut: haptic_.start(HapticId::Tick, now); break;
      case PartyCue::Cheer:
        queueSound(SoundId::Giggle, vol);
        haptic_.start(HapticId::Excite, now);
        behavior_.birthdayCheer(context());
        log(party_.blownBySomeone() ? "candles blown out" : "it blew them out itself");
        break;
      case PartyCue::Done: log("party over"); break;
    }
  }
}

// ------------------------------------------------- update 52.3: "we won!" ----
void Robot::startVictory(uint32_t now) {
  if (intro_.active() || party_.active() || victory_.active()) return;
  message_.stop();
  victory_.start(now);
  log("WE WON!");
}

void Robot::victoryStep(uint32_t now) {
  if (!victory_.active()) return;
  const Activity a = behavior_.activity();
  const bool awake = a == Activity::Idle || a == Activity::Engaged;
  if (!awake || behavior_.batteryCritical()) victory_.skip(now);
  VictoryCue cues[8];
  const int n = victory_.poll(now, cues, 8);
  for (int i = 0; i < n; ++i) {
    switch (cues[i]) {
      case VictoryCue::Start:
        queueSound(SoundId::Victory, cfg::kVolumeDay);  // a win is loud, even at night
        haptic_.start(HapticId::Excite, now);
        break;
      case VictoryCue::Burst: haptic_.start(HapticId::Tick, now); break;
      case VictoryCue::Big: haptic_.start(HapticId::Excite, now); break;
      case VictoryCue::Calm: haptic_.start(HapticId::PurrSoft, now); break;
      case VictoryCue::Done:
        if (victory_.completed()) {
          behavior_.victoryCheer(context());
          log("victory show over");
        } else {
          // Cut short: a newer sound stops the long one on the speaker.
          queueSound(SoundId::Happy, cfg::kVolumeDay);
          log("victory show skipped");
        }
        break;
    }
  }
}

void Robot::playIntro(uint32_t now) {
  intro_.start(now);
  log("hello, world!");
}

void Robot::queueSound(SoundId id, float volume, float pitch) {
  SoundRequest s;
  s.id = id;
  s.volume = volume;
  s.pitch = pitch;
  if (soundCount_ < kSoundOut) soundOut_[soundCount_++] = s;
  const uint32_t until = now_ + soundDurationMs(id) + cfg::kMicMuteTailMs;
  if (static_cast<int32_t>(until - micMuteUntil_) > 0) micMuteUntil_ = until;
}

// Update 55.1/55.2: a light hit / loud sound waits (the strongest of a burst is kept).
void Robot::holdEvent(Held& h, const Event& e, uint32_t now) {
  if (!h.on || e.intensity > h.e.intensity) {
    const uint32_t first = h.on ? h.e.t : 0;
    h.e = e;
    if (h.e.t == 0) h.e.t = now;
    if (first != 0) h.e.t = first;  // the window counts from the first one
  }
  h.on = true;
}

// A touch with it (from beforeMs before to afterMs after): the hand - dropped. Otherwise it is
// passed on once afterMs has gone by.
void Robot::releaseHeld(Held& h, bool touchedNow, uint32_t now, uint32_t beforeMs, uint32_t afterMs, const char* what) {
  if (!h.on) return;
  const uint32_t t = h.e.t;
  // how long after "t - beforeMs" the touch last started or ended (unsigned: an older change wraps
  // to a huge number - safe however long the robot has been on)
  const uint32_t sinceWindow = touchChangeAt_ - (t - beforeMs);
  const bool hand = touchedNow || (touchChangeAt_ != 0 && sinceWindow <= beforeMs + afterMs + 500);
  if (hand) {
    h.on = false;
    log("%s with a touch: the hand", what);
  } else if (static_cast<int32_t>(now - (t + afterMs)) >= 0) {
    h.on = false;
    dispatch(h.e);
  }
}

void Robot::postEvent(const Event& e) {
  if (qCount_ >= kQueue) return;  // drop when flooded
  queue_[(qHead_ + qCount_) % kQueue] = e;
  ++qCount_;
}

void Robot::setTouch(bool head, bool back) {
  head_ = head;
  back_ = back;
}

void Robot::setLight(float level01, bool available) {
  lightLevel_ = level01;
  lightAvail_ = available;
}

void Robot::setBatteryVoltage(float volts) { volts_ = volts; }

void Robot::setGravity(float x, float y, float z) {
  gx_ = x;
  gy_ = y;
  gz_ = z;
}

BehaviorContext Robot::context() const {
  BehaviorContext c;
  c.now = now_;
  c.minuteOfDay = static_cast<int>(secOfDay_ / 60u);
  c.lightAvailable = light_.available();
  c.darkLong = light_.darkFor(cfg::kDarkBeforeSleepMs, now_);
  c.darkNight = light_.darkFor(cfg::kNightDarkMs, now_);
  c.brightLong = light_.brightFor(cfg::kBrightBeforeWakeMs, now_);
  c.lightOn = light_.brightFor(cfg::kLightOnMs, now_);
  c.toolActive = ui_.mode(now_) != UiMode::Face;
  c.toolInUse = ui_.toolInUse(now_) || showActive();
  c.clockKnown = clockKnown_;
  c.headDown = gestures_.headDown();
  c.backDown = gestures_.backDown();
  return c;
}

void Robot::dispatch(Event e) {
  if (e.t == 0) e.t = now_;
  if (e.type == EventType::Blow) {  // update 38: only the birthday cake listens to it
    if (party_.waitingForBlow(now_) && static_cast<int32_t>(now_ - micMuteUntil_) >= 0) {
      party_.blow(now_);
      log("blow!");
    }
    return;
  }
  // Update 52.4: "sorry" said here was heard as "i am sad" (both "I'm" + a short word with an s).
  // Hurt or cross, a sorry is what it's waiting for - so "i am sad" then counts as one.
  if (e.type == EventType::VoiceCommand && static_cast<VoiceCommand>(static_cast<int>(e.intensity)) == VoiceCommand::ImSad &&
      behavior_.activity() != Activity::Sleep && behavior_.wantsSorry(now_)) {
    e.intensity = static_cast<float>(static_cast<int>(VoiceCommand::Sorry));
    log("voice: \"i am sad\" taken as a sorry (it is hurt)");
  }
  if (e.type == EventType::VoiceWake || e.type == EventType::VoiceCommand || e.type == EventType::VoiceClaps)
    lastNoticedAt_ = now_ ? now_ : 1;
  switch (e.type) {
    case EventType::PersonAppeared:
    case EventType::PersonMoved:
      present_ = true;
      everPresent_ = true;
      lastPresenceAt_ = now_;
      break;
    case EventType::PersonLeft: present_ = false; break;
    case EventType::FaceSeen:  // someone sitting still is still someone (keeps the camera awake)
      everPresent_ = true;
      lastPresenceAt_ = now_;
      break;
    case EventType::VoiceCommand:  // update 24: the tools a command opens (the face reacts in behavior)
      if (behavior_.activity() != Activity::Sleep) {
        // Still cross from a rude awakening, it only answers "I love you" (a "hmph" to the rest):
        // the clock, the dice and the coin stay shut too (update 35: they opened anyway, over the
        // grumpy face).
        const bool cross = behavior_.wakeMood() == WakeMood::Upset;
        switch (static_cast<VoiceCommand>(static_cast<int>(e.intensity))) {
          case VoiceCommand::Time: if (!cross) ui_.voiceShowClock(now_); break;
          case VoiceCommand::Dice: if (!cross) ui_.voiceRollDice(now_); break;
          case VoiceCommand::Coin: if (!cross) ui_.voiceFlipCoin(now_); break;
          case VoiceCommand::WeWon: startVictory(now_); break;  // update 52.3: even a cross Ivy celebrates
          default: break;
        }
      }
      log("voice: %s", voiceCommandName(static_cast<VoiceCommand>(static_cast<int>(e.intensity))));
      break;
    default: break;
  }
  if (e.type != EventType::PersonMoved && e.type != EventType::FaceSeen && e.type != EventType::MusicTempo &&
      e.type != EventType::FacePose && e.type != EventType::PersonTrack)
    log("%s", eventName(e.type));
  behavior_.handle(e, context());
}

void Robot::tick(uint32_t now, uint32_t secondsOfDay) {
  now_ = now;
  secOfDay_ = secondsOfDay % 86400u;

  // New day? With the date (update 28): the date moved on — also across a night it was switched
  // off (a clock set backwards only moves the date, it's not a new day). Without the date: the
  // time of day wrapped around midnight.
  if (calendarDay_ != 0 && clockKnown_) {
    const uint16_t last = behavior_.calendarDay();
    if (last == 0) {
      behavior_.setCalendarDay(calendarDay_);  // first time it knows the date
    } else if (calendarDay_ != last) {
      const int diff = static_cast<int16_t>(static_cast<uint16_t>(calendarDay_ - last));
      if (diff > 0) {
        behavior_.onNewDay(context(), static_cast<uint32_t>(diff));
        log("new day (+%d)", diff);
      }
      behavior_.setCalendarDay(calendarDay_);
    }
  } else if (haveSec_ && secOfDay_ + 43200u < prevSec_) {
    behavior_.onNewDay(context());
    log("new day");
  }
  haveSec_ = true;
  prevSec_ = secOfDay_;

  // Orientation: upside down / upright with confirmation times.
  const bool wantUpside = upside_ ? !(gz_ > cfg::kUprightZ) : gz_ < cfg::kUpsideDownZ;
  if (wantUpside != upside_) {
    if (!orientCandidate_) {
      orientCandidate_ = true;
      orientSince_ = now;
    }
    const uint32_t need = upside_ ? cfg::kUprightConfirmMs : cfg::kUpsideDownConfirmMs;
    if (now - orientSince_ >= need) {
      upside_ = wantUpside;
      orientCandidate_ = false;
      dispatch(makeEvent(upside_ ? EventType::UpsideDown : EventType::Upright, now));
    }
  } else {
    orientCandidate_ = false;
  }
  // Update 46: on its back (face to the ceiling) for a while → LaidOnBack; standing again → StoodUp.
  {
    const bool backNow = gy_ > cfg::kOnBackY && gx_ < cfg::kOnBackSideMax && gx_ > -cfg::kOnBackSideMax;
    const bool standingNow = gz_ > cfg::kStoodUpZ;
    if (!onBack_) {
      if (!backNow) backSince_ = 0;
      else if (backSince_ == 0) backSince_ = now | 1;
      else if (now - backSince_ >= cfg::kOnBackConfirmMs) {
        onBack_ = true;
        standSince_ = 0;
        dispatch(makeEvent(EventType::LaidOnBack, now));
      }
    } else {
      if (!standingNow) standSince_ = 0;
      else if (standSince_ == 0) standSince_ = now | 1;
      else if (now - standSince_ >= cfg::kStoodUpConfirmMs) {
        onBack_ = false;
        backSince_ = 0;
        dispatch(makeEvent(EventType::StoodUp, now));
      }
    }
  }

  light_.update(lightLevel_, lightAvail_, now);
  Event bev;
  if (battery_.update(volts_, now, bev)) dispatch(bev);

  // Touch → gestures → behavior events.
  GestureEvent g[8];
  // Update 48: a touch ends a SAY: message (and still counts as a touch).
  if (message_.active(now) && (head_ || backPad())) message_.stop();
  const int ng = gestures_.update(now, head_, backPad(), g, 8);
  if (ng > 0) lastNoticedAt_ = now ? now : 1;
  for (int i = 0; i < ng; ++i) {
    if (showActive()) {  // update 38: the party owns the pads — holding the head ends it (and "we won")
      if (g[i].type == GestureType::HeadHold) {
        if (party_.active()) {
          party_.skip(now);
          log("party skipped");
        }
        victory_.skip(now);
      }
      continue;
    }
    if (g[i].type == GestureType::HeadTapSeq || g[i].type == GestureType::BackTapSeq)
      log("gesture %s x%d", gestureName(g[i].type), g[i].count);
    else log("gesture %s", gestureName(g[i].type));
    Event ev[4];
    const int ne = ui_.route(g[i], behavior_.activity(), now, ev, 4);
    for (int k = 0; k < ne; ++k) dispatch(ev[k]);
  }
  ui_.update(now);  // the clock / dice / coin go away by themselves

  // Update 55.1/55.2: when a touch starts or ends (a hand on / off the head or the back).
  const bool touchedNow = head_ || back_;
  if (touchedNow != wasTouched_) touchChangeAt_ = now | 1u;
  wasTouched_ = touchedNow;

  // Events posted by detectors.
  while (qCount_ > 0) {
    const Event e = queue_[qHead_];
    qHead_ = (qHead_ + 1) % kQueue;
    --qCount_;
    // update 55.1/55.2: wait - maybe it's a hand
    if (e.type == EventType::LightHit) {
      holdEvent(held_[0], e, now);
      continue;
    }
    if (e.type == EventType::LoudSound) {
      holdEvent(held_[1], e, now);
      continue;
    }
    dispatch(e);
  }
  releaseHeld(held_[0], touchedNow, now, cfg::kHitTouchBeforeMs, cfg::kHitTouchAfterMs, "a light jolt");
  releaseHeld(held_[1], touchedNow, now, cfg::kSoundTouchBeforeMs, cfg::kSoundTouchAfterMs, "a loud sound");

  const Activity before = behavior_.activity();
  behavior_.update(context());
  if (behavior_.activity() != before) log("-> %s", activityName(behavior_.activity()));

  // Sounds: forward to the audio output and mute the music detector meanwhile.
  SoundRequest s;
  while (behavior_.popSound(s)) {
    if (showActive()) continue;  // update 38: the party (and "we won") owns the speaker (the song must not be cut)
    if (soundCount_ < kSoundOut) soundOut_[soundCount_++] = s;
    const uint32_t until = now + soundDurationMs(s.id) + cfg::kMicMuteTailMs;
    if (static_cast<int32_t>(until - micMuteUntil_) > 0) micMuteUntil_ = until;
    log("sound %s", soundName(s.id));
  }
  HapticId h;
  if (behavior_.popHaptic(h) && !showActive()) haptic_.start(h, now);

  partyStep(now);
  victoryStep(now);

  // Birth animation: its own sounds and vibration, in sync with the picture.
  if (intro_.active()) {
    IntroCue cues[4];
    const int nc = intro_.poll(now, cues, 4);
    for (int i = 0; i < nc; ++i) {
      switch (cues[i]) {
        case IntroCue::Heartbeat: haptic_.start(HapticId::Tick, now); break;
        case IntroCue::HeartbeatStrong: haptic_.start(HapticId::DoubleBuzz, now); break;
        case IntroCue::Bang: queueSound(SoundId::Whee, 1.0f, 1.2f); break;
        case IntroCue::Stretch: queueSound(SoundId::Yawn, 0.5f, 1.3f); break;
        case IntroCue::Pop: queueSound(SoundId::Surprise, 1.0f); haptic_.start(HapticId::Tick, now); break;
        case IntroCue::Joy: queueSound(SoundId::Trill, 1.0f); haptic_.start(HapticId::Excite, now); break;
      }
    }
  }
  hapticDuty_ = haptic_.update(now);
  // Update 54.1: the vibration motor shakes the microphone too - while it runs (and a moment
  // after) the microphone is "its own sound": no claps, no music, and the automatic gain learns nothing.
  if (haptic_.active()) {
    const uint32_t until = now + cfg::kMicMuteTailMs;
    if (static_cast<int32_t>(until - micMuteUntil_) > 0) micMuteUntil_ = until;
  }
}

void Robot::render(uint32_t now) {
  if (intro_.active()) {
    intro_.render(now, fb_);
    return;
  }
  if (party_.active()) {
    party_.render(now, fb_);
    return;
  }
  if (victory_.active()) {  // update 52.3
    victory_.render(now, fb_);
    return;
  }
  if (message_.active(now)) {  // update 48: SAY:
    message_.render(now, fb_);
    return;
  }
  const FaceDirective d = behavior_.face(now);
  FaceInput in;
  in.expr = behavior_.batteryCritical() ? Expression::Sleeping : d.expr;
  in.sleepyLids = d.sleepyLids;
  in.gazeOverride = d.gazeOverride;
  in.gazeX = d.gazeX;
  in.gazeY = d.gazeY;
  in.bounceBpm = d.bounceBpm;
  in.bounceBeatAt = d.bounceBeatAt;
  in.bounceAmp = d.bounceAmp;
  in.stir = d.stir;
  in.blinkRequest = d.blinkRequest;
  in.sway = d.sway;
  in.purr = d.purr;
  in.blush = d.blush;
  in.heartAt = d.heartAt;
  in.hopAt = d.hopAt;
  in.alertAt = d.alertAt;
  in.questionAt = d.questionAt;
  in.leanBackAt = d.leanBackAt;
  in.shadesAt = d.shadesAt;
  in.shadesUntil = d.shadesUntil;
  in.headRoll = d.headRoll;
  in.headYaw = d.headYaw;
  in.headPitch = d.headPitch;
  in.squish = d.squish;
  in.solo = static_cast<uint8_t>(d.solo);
  in.soloStart = d.soloStart;
  in.soloVariant = d.soloVariant;
  in.drawPictureMs = d.drawPictureMs;
  in.routine = static_cast<uint8_t>(d.routine);
  in.routineStart = d.routineStart;
  in.routineProgress = d.routineProgress;
  in.dish = static_cast<uint8_t>(d.dish);
  in.foodLeft = d.foodLeft;
  in.biteAt = d.biteAt;
  in.ui = ui_.view(now, static_cast<int>(secOfDay_ / 3600u), static_cast<int>((secOfDay_ / 60u) % 60u));
  in.ui.batteryLow = behavior_.batteryLow();
  in.ui.batteryBars = battery_.bars();  // update 47
  in.ui.batteryCharging = battery_.charging();
  renderer_.render(now, in, fb_);
}

bool Robot::imuMasked(uint32_t now) const {
  return haptic_.active() || now - haptic_.lastActiveAt() < cfg::kMotorMaskTailMs;
}

bool Robot::popSound(SoundRequest& out) {
  if (soundCount_ == 0) return false;
  out = soundOut_[0];
  for (int i = 1; i < soundCount_; ++i) soundOut_[i - 1] = soundOut_[i];
  --soundCount_;
  return true;
}

PowerHints Robot::powerHints() const {
  PowerHints p;
  const bool night = clockKnown_ && BehaviorEngine::isNight(static_cast<int>(secOfDay_ / 60u));
  if (behavior_.batteryCritical()) {
    p.deepSleep = true;
    p.cameraOn = false;
    p.micOn = false;
    p.contrast = cfg::kContrastSleep;
    return p;
  }
  switch (behavior_.activity()) {
    case Activity::Sleep:
      p.cameraOn = false;
      p.micOn = false;
      p.cpuLow = true;
      p.lightSleep = !haptic_.active() && behavior_.activeReaction() == ReactionKind::None && !gestures_.busy() &&
                     !head_ && !backPad() && !message_.active(now_) &&
                     !held_[0].on && !held_[1].on;  // 55.1/55.2: a hit or a bang waiting
      if (behavior_.napWatching()) {  // a light daytime nap: the camera keeps a slow watch for faces
        p.cameraOn = true;
        p.cameraFps = cfg::kCameraFpsNap;
        p.lightSleep = false;
      }
      p.sleepWakeIntervalMs = cfg::kSleepWakeIntervalMs;
      p.contrast = cfg::kContrastSleep;
      break;
    case Activity::DrowsySleep:
      p.cameraFps = cfg::kCameraFpsDrowsy;
      p.contrast = night ? cfg::kContrastNight : cfg::kContrastLowPower;
      break;
    case Activity::Idle:
    case Activity::Engaged: {
      const uint32_t since = everPresent_ ? lastPresenceAt_ : begunAt_;
      const bool absent = !present_ && now_ - since >= cfg::kLowPowerAfterAbsentMs;
      const bool quiet = now_ - behavior_.lastInteractionAt() >= cfg::kLowPowerAfterAbsentMs;
      if (behavior_.activity() == Activity::Idle && absent && quiet) {
        p.cameraFps = cfg::kCameraFpsLowPower;
        p.cpuLow = true;
        p.contrast = cfg::kContrastLowPower;
      } else {
        p.cameraFps = cfg::kCameraFpsActive;
        p.contrast = night ? cfg::kContrastNight : cfg::kContrastDay;
      }
      break;
    }
  }
  return p;
}

RobotStatus Robot::status() const {
  RobotStatus s;
  s.activity = behavior_.activity();
  s.expression = renderer_.shownExpression();
  s.reaction = behavior_.activeReaction();
  s.valence = behavior_.mood().valence;
  s.arousal = behavior_.mood().arousal;
  s.energy = behavior_.mood().energy;
  s.uiMode = ui_.mode(now_);
  s.musicOn = behavior_.musicOn();
  s.personPresent = present_;
  s.lightAvailable = light_.available();
  s.lightLevel = light_.level();
  s.dark = light_.isDark();
  s.battery = battery_.state();
  s.batteryVolts = battery_.volts();
  s.batteryBars = battery_.bars();
  s.batteryCharging = battery_.charging();
  s.night = clockKnown_ && BehaviorEngine::isNight(static_cast<int>(secOfDay_ / 60u));
  s.clockKnown = clockKnown_;
  s.birthdayMonth = bMonth_;
  s.birthdayDay = bDay_;
  s.birthdayToday = birthdayToday();
  s.partyActive = party_.active();
  s.victoryActive = victory_.active();
  s.sleepTime = behavior_.isSleepTime(context());
  s.whyAwake = behavior_.whyAwake(context());
  s.idleMs = now_ - behavior_.lastInteractionAt();
  s.hour = static_cast<int>(secOfDay_ / 3600u);
  s.minute = static_cast<int>((secOfDay_ / 60u) % 60u);
  s.second = static_cast<int>(secOfDay_ % 60u);
  s.headTouched = gestures_.headDown();
  s.backTouched = gestures_.backDown();
  s.hapticDuty = hapticDuty_;
  s.affection = behavior_.affection();
  s.lonely = behavior_.lonely();
  s.upsideDown = upside_;
  s.tiltX = gx_;
  s.tiltY = gy_;
  s.dayIndex = behavior_.exportState().dayIndex;
  const FaceDirective fd = behavior_.face(now_);
  s.gazing = fd.gazeOverride;
  s.gazeX = fd.gazeX;
  s.gazeY = fd.gazeY;
  return s;
}

void Robot::log(const char* fmt, ...) {
  char msg[kLogLen - 16];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(msg, sizeof(msg), fmt, args);
  va_end(args);
  const unsigned h = static_cast<unsigned>(secOfDay_ / 3600u) % 24u;
  const unsigned m = static_cast<unsigned>((secOfDay_ / 60u) % 60u);
  const unsigned sec = static_cast<unsigned>(secOfDay_ % 60u);
  std::snprintf(log_[logHead_], kLogLen, "%02u:%02u:%02u %s", h, m, sec, msg);
  logHead_ = (logHead_ + 1) % kLogLines;
  if (logCount_ < kLogLines) ++logCount_;
}

const char* Robot::logLine(int i) const {
  if (i < 0 || i >= logCount_) return "";
  return log_[(logHead_ - 1 - i + kLogLines * 2) % kLogLines];
}

}  // namespace robot
