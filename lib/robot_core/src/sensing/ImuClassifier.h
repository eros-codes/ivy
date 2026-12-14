// =============================================================================
// ImuClassifier.h — تشخیص تکان آرام/شدید و ضربه‌ی سبک/شدید از شتاب‌سنج
// ورودی: نمونه‌های شتاب بر حسب g با نرخ ثابت (پیش‌فرض 200Hz)
// گرانش با یک فیلتر پایین‌گذر تخمین زده و حذف می‌شود (high-pass).
// =============================================================================
#pragma once
#include <cstdint>

#include "config/Config.h"
#include "events/Event.h"

namespace robot {

struct ImuDebug {
  float lin = 0.0f;       // current |linear acceleration| (g)
  float rms = 0.0f;
  float activeFrac = 0.0f;
  int peaks = 0;        // back-and-forth reversals in the last second
  int bigPeaks = 0;
};

class ImuClassifier {
 public:
  explicit ImuClassifier(float sampleRateHz = cfg::kImuSampleRateHz);
  void reset();

  // One accelerometer sample in g. t = timestamp (ms). Returns number of events written.
  int push(float ax, float ay, float az, uint32_t t, Event* out, int maxOut);

  // While the vibration motor runs (+ a short tail) thresholds are raised.
  void setMotorActive(bool active, uint32_t now);

  // Smoothed gravity direction in the IMU frame (unit vector, frozen while airborne).
  void gravity(float& x, float& y, float& z) const;
  bool airborne() const { return inFlight_ || ffCandidate_; }
  // The robot moved itself in the last moment (any push, tilt, knock, flight, or the motor):
  // the camera moved too — vision must not take it for someone moving.
  bool moving(uint32_t now) const { return anyMoved_ && now - lastMovedAt_ < cfg::kSelfMotionTailMs; }

  const ImuDebug& debug() const { return dbg_; }

  // Update 49: how strong a gentle shake must be (g rms); the other shake thresholds follow it in
  // the same proportion as in Config.h. <= 0 = Config.h's values.
  void setShakeThreshold(float gentleRms);
  float shakeThreshold() const { return gentleRms_; }

 private:
  static constexpr int kWin = 256;  // ≥ 1 s at 200 Hz
  bool masked(uint32_t now) const;
  void evaluateShake(uint32_t t, Event* out, int maxOut, int& count);
  bool suppressed(uint32_t t) const;
  void updateFlight(float mag, uint32_t t, Event* out, int maxOut, int& count);
  void updateLift(float ax, float ay, float az, float lin, bool mask, uint32_t t, Event* out, int maxOut, int& count);

  float rate_;
  int winLen_;
  float gx_ = 0, gy_ = 0, gz_ = 0;
  bool init_ = false;
  float alpha_;

  float ring_[kWin];      // |band-passed acceleration| for rms / activity
  float axis_[3][kWin];   // band-passed per axis, for counting reversals
  int head_ = 0;
  int filled_ = 0;
  float fx_ = 0, fy_ = 0, fz_ = 0;  // fast gravity estimate (shake high-pass)
  float alphaFast_;

  // hit state machine
  bool inPulse_ = false;
  int pulseLen_ = 0;
  float pulsePeak_ = 0.0f;
  bool pendingHit_ = false;
  int quietCount_ = 0;
  float pendingPeak_ = 0.0f;
  uint32_t pendingT_ = 0;

  uint32_t lastMovedAt_ = 0;
  bool anyMoved_ = false;
  uint32_t lastShakeAt_ = 0;
  uint32_t lastHitAt_ = 0;
  bool anyShake_ = false;
  bool anyHit_ = false;
  uint32_t lastEvalAt_ = 0;
  float gentleRms_ = cfg::kShakeGentleRmsMin;
  float activeG_ = cfg::kShakeActiveG;
  float reversalG_ = cfg::kShakeReversalG;

  bool motorActive_ = false;
  uint32_t motorOffAt_ = 0;

  // toss / drop
  bool anyLaunch_ = false;
  uint32_t lastLaunchAt_ = 0;
  bool ffCandidate_ = false;
  uint32_t ffStart_ = 0;
  bool inFlight_ = false;
  uint32_t flightStart_ = 0;
  int landCount_ = 0;
  bool anySuppress_ = false;
  uint32_t suppressUntil_ = 0;

  // update 55: picked up / set down
  enum class Lift : uint8_t { Unknown, Resting, Rising, Confirming, Lifted };
  Lift lift_ = Lift::Unknown;
  uint32_t stillSince_ = 0;
  bool still_ = false;
  float restUx_ = 0, restUy_ = 0, restUz_ = 1, restG_ = 1;  // gravity at rest (direction, size)
  uint32_t riseSince_ = 0;
  uint32_t confirmUntil_ = 0;
  bool movedInConfirm_ = false;

 public:
  bool lifted() const { return lift_ == Lift::Lifted; }

 private:
  ImuDebug dbg_;
};

}  // namespace robot
