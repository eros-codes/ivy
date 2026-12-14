#include "sensing/ImuClassifier.h"

#include <cmath>

#include "util/MathUtil.h"

namespace robot {

ImuClassifier::ImuClassifier(float sampleRateHz) : rate_(sampleRateHz) {
  winLen_ = static_cast<int>(rate_);  // 1 s window
  if (winLen_ > kWin) winLen_ = kWin;
  alpha_ = 1.0f - std::exp(-1.0f / (rate_ * cfg::kImuGravityTauS));
  alphaFast_ = 1.0f - std::exp(-1.0f / (rate_ * cfg::kShakeHighPassTauS));
  reset();
}

void ImuClassifier::reset() {
  init_ = false;
  head_ = 0;
  filled_ = 0;
  inPulse_ = pendingHit_ = false;
  anyShake_ = anyHit_ = false;
  motorActive_ = false;
  anyLaunch_ = ffCandidate_ = inFlight_ = anySuppress_ = false;
  landCount_ = 0;
  lift_ = Lift::Unknown;
  still_ = false;
  for (float& v : ring_) v = 0.0f;
  for (auto& a : axis_)
    for (float& v : a) v = 0.0f;
}

void ImuClassifier::setShakeThreshold(float gentleRms) {
  if (gentleRms <= 0.0f) gentleRms = cfg::kShakeGentleRmsMin;
  const float k = gentleRms / cfg::kShakeGentleRmsMin;
  gentleRms_ = gentleRms;
  activeG_ = cfg::kShakeActiveG * k;
  reversalG_ = cfg::kShakeReversalG * k;
}

void ImuClassifier::setMotorActive(bool active, uint32_t now) {
  if (motorActive_ && !active) motorOffAt_ = now;
  motorActive_ = active;
}

bool ImuClassifier::masked(uint32_t now) const {
  return motorActive_ || (now - motorOffAt_ < cfg::kMotorMaskTailMs && motorOffAt_ != 0);
}

void ImuClassifier::gravity(float& x, float& y, float& z) const {
  const float n = std::sqrt(gx_ * gx_ + gy_ * gy_ + gz_ * gz_);
  if (n < 0.2f) {
    x = 0.0f; y = 0.0f; z = 1.0f;
    return;
  }
  x = gx_ / n; y = gy_ / n; z = gz_ / n;
}

bool ImuClassifier::suppressed(uint32_t t) const {
  return inFlight_ || ffCandidate_ || (anySuppress_ && static_cast<int32_t>(suppressUntil_ - t) > 0);
}

// Free fall: |a| ≈ 0 g. A push above kTossLaunchG just before = toss, otherwise drop.
void ImuClassifier::updateFlight(float mag, uint32_t t, Event* out, int maxOut, int& count) {
  if (mag > cfg::kTossLaunchG) {
    lastLaunchAt_ = t;
    anyLaunch_ = true;
  }
  if (!inFlight_) {
    if (mag < cfg::kFreeFallG) {
      if (!ffCandidate_) {
        ffCandidate_ = true;
        ffStart_ = t;
      }
      // Confirm only if we weren't already shaking (vertical shakes dip briefly).
      if (t - ffStart_ >= cfg::kFreeFallMinMs && dbg_.activeFrac < cfg::kShakeActiveFraction) {
        inFlight_ = true;
        flightStart_ = ffStart_;
        landCount_ = 0;
        pendingHit_ = false;
        inPulse_ = false;
        const bool toss = anyLaunch_ && ffStart_ - lastLaunchAt_ <= cfg::kTossLaunchWindowMs;
        if (count < maxOut) out[count++] = makeEvent(toss ? EventType::Tossed : EventType::Dropped, ffStart_);
      }
    } else {
      ffCandidate_ = false;
    }
    return;
  }
  // In flight: wait for the catch / landing.
  if (mag > cfg::kLandG) {
    if (++landCount_ >= 2) {
      const float airtime = static_cast<float>(t - flightStart_) / 1000.0f;
      if (count < maxOut) out[count++] = makeEvent(EventType::Landed, t, airtime);
      inFlight_ = false;
      ffCandidate_ = false;
      landCount_ = 0;
      anySuppress_ = true;
      suppressUntil_ = t + cfg::kLandSuppressMs;
    }
  } else {
    landCount_ = 0;
  }
  if (inFlight_ && t - flightStart_ > cfg::kFlightMaxMs) {  // glitch, not a real flight
    inFlight_ = false;
    ffCandidate_ = false;
  }
}

int ImuClassifier::push(float ax, float ay, float az, uint32_t t, Event* out, int maxOut) {
  int count = 0;
  if (!init_) {
    gx_ = ax; gy_ = ay; gz_ = az;
    fx_ = ax; fy_ = ay; fz_ = az;
    init_ = true;
  }
  const float mag = std::sqrt(ax * ax + ay * ay + az * az);
  updateFlight(mag, t, out, maxOut, count);
  const bool airborne = inFlight_ || ffCandidate_;

  // Gravity estimate (low-pass) → linear acceleration (high-pass).
  // Frozen while airborne: in free fall the sensor reads ~0 g.
  if (!airborne) {
    gx_ += (ax - gx_) * alpha_;
    gy_ += (ay - gy_) * alpha_;
    gz_ += (az - gz_) * alpha_;
    fx_ += (ax - fx_) * alphaFast_;
    fy_ += (ay - fy_) * alphaFast_;
    fz_ += (az - fz_) * alphaFast_;
  }
  // Band-passed (fast high-pass) acceleration for shake detection.
  const float bx = airborne ? 0.0f : ax - fx_;
  const float by = airborne ? 0.0f : ay - fy_;
  const float bz = airborne ? 0.0f : az - fz_;
  const float lx = ax - gx_, ly = ay - gy_, lz = az - gz_;
  const float lin = airborne ? 0.0f : std::sqrt(lx * lx + ly * ly + lz * lz);
  dbg_.lin = lin;

  const bool mask = masked(t);
  // The robot itself is moving (pushed, picked up, tilted, buzzing): the camera moves with it.
  if (airborne || mask || lin > cfg::kSelfMotionLinG) {
    lastMovedAt_ = t;
    anyMoved_ = true;
  }
  // While the motor runs, store attenuated values so the 1 s shake window
  // doesn't "remember" our own vibration after the mask ends.
  const float att = mask ? 1.0f / cfg::kMaskShakeFactor : 1.0f;
  ring_[head_] = std::sqrt(bx * bx + by * by + bz * bz) * att;
  axis_[0][head_] = bx * att;
  axis_[1][head_] = by * att;
  axis_[2][head_] = bz * att;
  head_ = (head_ + 1) % winLen_;
  if (filled_ < winLen_) ++filled_;

  const float hitStart = cfg::kHitStartG * (mask ? cfg::kMaskHitFactor : 1.0f);
  const int maxPulse = static_cast<int>(cfg::kHitMaxDurationMs * rate_ / 1000.0f + 0.5f);
  const int quietNeed = static_cast<int>(cfg::kHitQuietMs * rate_ / 1000.0f + 0.5f);

  // ---------------------------------------------------------------- Hits ---
  if (suppressed(t)) {  // flying, or the catch right after: not a hit
    pendingHit_ = false;
    inPulse_ = false;
  } else if (pendingHit_) {
    if (lin > cfg::kHitQuietMaxG) {
      pendingHit_ = false;  // not followed by quiet → part of shaking, discard
    } else if (++quietCount_ >= quietNeed) {
      pendingHit_ = false;
      const bool shaking = dbg_.activeFrac >= cfg::kShakeActiveFraction;
      if (!shaking && count < maxOut) {
        const EventType type = pendingPeak_ >= cfg::kHitStrongG ? EventType::StrongHit : EventType::LightHit;
        out[count++] = makeEvent(type, pendingT_, pendingPeak_);
        lastHitAt_ = pendingT_;
        anyHit_ = true;
      }
    }
  }
  if (suppressed(t)) {
    // skip pulse tracking
  } else if (!inPulse_) {
    if (lin > hitStart) {
      inPulse_ = true;
      pulseLen_ = 1;
      pulsePeak_ = lin;
    }
  } else {
    if (lin > pulsePeak_) pulsePeak_ = lin;
    if (lin > cfg::kHitEndG) {
      if (++pulseLen_ > maxPulse * 3) inPulse_ = false;  // far too long: not a hit
    } else {
      inPulse_ = false;
      if (pulseLen_ <= maxPulse) {
        pendingHit_ = true;
        quietCount_ = 0;
        pendingPeak_ = pulsePeak_;
        pendingT_ = t;
      }
    }
  }

  updateLift(ax, ay, az, lin, mask, t, out, maxOut, count);

  // ---------------------------------------------------------- Shakes -------
  if (t - lastEvalAt_ >= cfg::kShakeEvalEveryMs) {
    lastEvalAt_ = t;
    evaluateShake(t, out, maxOut, count);
  }
  return count;
}

// Update 55: picked up by hand / set down again.
void ImuClassifier::updateLift(float ax, float ay, float az, float lin, bool mask, uint32_t t, Event* out, int maxOut,
                               int& count) {
  const bool airborne = inFlight_ || ffCandidate_;
  if (airborne) {  // thrown or dropped: that has its own events
    lift_ = Lift::Unknown;
    still_ = false;
    return;
  }
  // Still? (the vibration motor shakes it: never still meanwhile)
  const bool stillNow = !mask && lin < cfg::kLiftStillG;
  if (stillNow && !still_) stillSince_ = t;
  still_ = stillNow;
  const uint32_t stillMs = still_ ? t - stillSince_ : 0;
  const float mag = std::sqrt(ax * ax + ay * ay + az * az);

  switch (lift_) {
    case Lift::Unknown:
    case Lift::Resting:
      if (lift_ == Lift::Unknown && stillMs >= cfg::kLiftRestMs) lift_ = Lift::Resting;
      if (lift_ != Lift::Resting) break;
      if (still_) {  // how it rests: "up" (to tell a lift) and the size of gravity
        const float n = std::sqrt(gx_ * gx_ + gy_ * gy_ + gz_ * gz_);
        if (n > 0.5f) {
          restUx_ = gx_ / n;
          restUy_ = gy_ / n;
          restUz_ = gz_ / n;
          restG_ = n;
        }
      } else if (!mask) {
        const float up = ax * restUx_ + ay * restUy_ + az * restUz_ - restG_;  // > 0: pushed upwards
        if (up > cfg::kLiftUpG && lin < cfg::kLiftMaxG) {
          lift_ = Lift::Rising;
          riseSince_ = t;
        }
      }
      break;
    case Lift::Rising: {
      const float up = ax * restUx_ + ay * restUy_ + az * restUz_ - restG_;
      if (mask || lin >= cfg::kLiftMaxG || up <= cfg::kLiftUpG) {
        lift_ = Lift::Unknown;  // too short (a knock) or a jolt: not a lift - wait for rest again
      } else if (t - riseSince_ >= cfg::kLiftUpMs) {
        lift_ = Lift::Confirming;
        confirmUntil_ = t + cfg::kLiftConfirmMs;
        movedInConfirm_ = false;
      }
      break;
    }
    case Lift::Confirming: {
      if (lin >= cfg::kLiftMaxG || dbg_.activeFrac >= cfg::kShakeActiveFraction) {
        lift_ = Lift::Unknown;  // a knock or a shake after all
        break;
      }
      if (!still_) movedInConfirm_ = true;
      if (static_cast<int32_t>(t - confirmUntil_) < 0) break;
      const float n = mag > 0.3f ? mag : 1.0f;
      const float cosTilt = (ax * restUx_ + ay * restUy_ + az * restUz_) / n;
      const bool tilted = cosTilt < std::cos(cfg::kLiftTiltDeg * 3.14159265f / 180.0f);
      const bool settled = still_ && stillMs >= cfg::kLiftConfirmMs / 2;
      if ((movedInConfirm_ && !settled) || tilted) {
        lift_ = Lift::Lifted;
        if (count < maxOut) out[count++] = makeEvent(EventType::PickedUp, riseSince_);
      } else {
        lift_ = Lift::Unknown;  // it settled back where it was: a nudge
      }
      break;
    }
    case Lift::Lifted: {
      const float n = mag > 0.3f ? mag : 1.0f;
      const float upright = (cfg::kImuUpAxis == 0 ? ax : (cfg::kImuUpAxis == 1 ? ay : az)) * cfg::kImuUpSign / n;
      if (still_ && upright >= 0.9f && stillMs >= cfg::kPutDownStillMs) {
        lift_ = Lift::Unknown;  // a fresh rest before the next lift counts
        if (count < maxOut) out[count++] = makeEvent(EventType::PutDown, t);
      } else if (still_ && stillMs >= cfg::kLiftForgetStillMs) {
        lift_ = Lift::Unknown;  // left lying in some other way: forget it quietly
      }
      break;
    }
  }
}

void ImuClassifier::evaluateShake(uint32_t t, Event* out, int maxOut, int& count) {
  if (filled_ < winLen_ / 2) return;
  const int n = filled_;
  float sumSq = 0.0f;
  int active = 0, bigPeaks = 0, reversals = 0;
  int lastBig = -100;
  const int spacing = static_cast<int>(cfg::kShakePeakSpacingMs * rate_ / 1000.0f);
  int axisState[3] = {0, 0, 0};
  int axisRev[3] = {0, 0, 0};
  for (int i = 0; i < n; ++i) {  // oldest → newest
    const int idx = (head_ - n + i + winLen_ * 2) % winLen_;
    const float v = ring_[idx];
    sumSq += v * v;
    if (v > activeG_) ++active;
    if (v > cfg::kShakeBigPeakG && i - lastBig >= spacing) {
      ++bigPeaks;
      lastBig = i;
    }
    // A shake goes back and forth: count sign reversals (with hysteresis) per axis.
    for (int a = 0; a < 3; ++a) {
      const float x = axis_[a][idx];
      const int st = x > reversalG_ ? 1 : (x < -reversalG_ ? -1 : 0);
      if (st != 0 && st != axisState[a]) {
        if (axisState[a] != 0) ++axisRev[a];
        axisState[a] = st;
      }
    }
  }
  for (int a = 0; a < 3; ++a) reversals = axisRev[a] > reversals ? axisRev[a] : reversals;
  dbg_.rms = std::sqrt(sumSq / n);
  dbg_.activeFrac = static_cast<float>(active) / n;
  dbg_.peaks = reversals;
  dbg_.bigPeaks = bigPeaks;

  if (suppressed(t)) return;
  if (anyShake_ && t - lastShakeAt_ < cfg::kShakeRefractoryMs) return;
  if (anyHit_ && t - lastHitAt_ < cfg::kHitSuppressShakeMs) return;
  if (dbg_.activeFrac < cfg::kShakeActiveFraction) return;
  if (reversals < cfg::kShakeMinPeaks) return;  // a smooth tilt has no reversals

  EventType type = EventType::None;
  if (dbg_.rms > cfg::kShakeStrongRms || bigPeaks >= cfg::kShakeStrongBigPeaks) type = EventType::StrongShake;
  else if (dbg_.rms >= gentleRms_) type = EventType::GentleShake;
  if (type != EventType::None && count < maxOut) {
    out[count++] = makeEvent(type, t, dbg_.rms);
    lastShakeAt_ = t;
    anyShake_ = true;
    pendingHit_ = false;
  }
}

}  // namespace robot
