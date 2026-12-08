// =============================================================================
// MicConditioner.h — آماده کردن صدای میکروفون پیش از همه‌ی تشخیص‌دهنده‌ها
//
// ۱) فیلتر بالاگذر (Butterworth مرتبه‌ی ۲): غرش زیر ~۱۰۰ هرتز (موتور ماشین، لرزش میز)
//    پیش از بهره و پیش از بریده شدن صدا حذف می‌شود. بالای ۲۰۰ هرتز تقریباً دست‌نخورده است.
// ۲) کنترل خودکار بهره (AGC)، با احتیاط:
//    - هیچ‌وقت از بهره‌ی عادی (MIC=1) حساس‌تر نمی‌شود؛ فقط وقتی صدا مدام نزدیک بریده شدن
//      است کمش می‌کند. پس در اتاق عادی دقیقاً مثل قبل کار می‌کند.
//    - حمله‌ی سریع: صدای پیوسته‌ی نزدیک سقف (~۰٫۲ ثانیه) → بهره یک‌باره پایین می‌آید تا اوج‌ها
//      حدود −۹ dBFS شوند. دست زدن یا ضربه‌ی تک (چند ده میلی‌ثانیه) آن را تکان نمی‌دهد.
//    - رهاسازی آرام: فقط بعد از ۳ ثانیه که همه‌چیز ۱۲ dB زیر سقف بوده، هر ثانیه ۱ dB.
//    - وقتی ربات آهنگ را دنبال می‌کند (یا صدای خودش پخش می‌شود) ثابت می‌ماند؛ فقط اگر صدا
//      واقعاً بریده شود (بیش از ۱۰٪ نمونه‌ها در یک ثانیه) باز هم پایین می‌آید.
//    - در حالت دستی (MIC=عدد) خاموش است و بهره همان عدد است.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

namespace robot {

// 2nd-order Butterworth high-pass (RBJ biquad, transposed direct form II).
class HighPass2 {
 public:
  void setup(float cutoffHz, float sampleRate);
  void reset() { z1_ = z2_ = 0.0f; }
  float step(float x) {
    const float y = b0_ * x + z1_;
    z1_ = b1_ * x - a1_ * y + z2_;
    z2_ = b2_ * x - a2_ * y;
    return y;
  }
  float gainAt(float hz, float sampleRate) const;  // |H(f)| (for tests and the log)

 private:
  float b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

class MicAgc {
 public:
  struct Params {
    float minDb = -24.0f;          // the most it ever takes away
    float hotPeak = 0.89f;         // a block whose peak is above this share of full scale (-1 dBFS) is "hot"
    float hotWindowMs = 400.0f;    // the share of hot blocks is averaged over about this long…
    float hotShare = 0.35f;        // …and above this share it turns down (a single clap: < 0.15)
    float targetPeakDb = -9.0f;    // turned down so the recent peaks land here
    float maxStepDb = 18.0f;
    float minStepDb = 3.0f;
    uint32_t attackGapMs = 300;    // at most one step down this often
    float quietPeakDb = -12.0f;    // turning back up only while every peak stays below this…
    uint32_t quietMs = 3000;       // …for this long,
    float releaseStepDb = 1.0f;    // then this much
    uint32_t releaseEveryMs = 1000;  // every second
    float severeClipShare = 0.10f;   // frozen, but this share of samples clipped (over ~1 s): down anyway
    float logStepDb = 3.0f;        // a change worth a line in the log
    uint32_t logGapMs = 5000;
    float sampleRate = 16000.0f;
  };

  MicAgc() = default;
  explicit MicAgc(const Params& p) : p_(p) {}

  void setAuto(bool on);
  bool isAuto() const { return auto_; }
  // The automatic part only: 0 dB = the normal gain, negative = turned down.
  float gainDb() const { return auto_ ? gainDb_ : 0.0f; }
  float gain() const { return gain_; }  // the same as a factor
  void reset();

  // One block, measured AFTER the gain (before clipping): its peak as a share of full scale
  // (may be > 1), how many samples clipped, how many there were, and how long it lasted.
  // frozen: music is being followed / its own sound plays. Returns true if the gain changed.
  bool block(float peak, size_t clipped, size_t n, uint32_t now, bool frozen);

  // True once for a change worth logging (>= logStepDb since the last logged value, or back to 0).
  bool takeLogNote(uint32_t now);

  const Params& params() const { return p_; }
  float hotShare() const { return hot_; }

 private:
  void set(float db);

  Params p_;
  bool auto_ = true;
  float gainDb_ = 0.0f;
  float gain_ = 1.0f;
  float hot_ = 0.0f;
  float clipShare_ = 0.0f;
  float peakDb_ = -120.0f;       // decaying peak hold (dBFS, after the gain)
  bool haveLast_ = false;
  uint32_t last_ = 0;
  uint32_t lastChangeAt_ = 0;
  bool anyChange_ = false;
  uint32_t loudAt_ = 0;          // last block that was not quiet
  uint32_t lastReleaseAt_ = 0;
  float loggedDb_ = 0.0f;
  uint32_t loggedAt_ = 0;
  bool anyLog_ = false;
};

// High-pass + automatic (or fixed) gain + clipping to int16, for one stream of microphone samples.
class MicConditioner {
 public:
  MicConditioner(float highPassHz, float sampleRate, const MicAgc::Params& p = MicAgc::Params());
  // baseGain: the fixed gain (FirmwareConfig × MIC=…); autoGain: MIC=AUTO.
  void configure(float baseGain, bool autoGain);
  // x: raw samples (any scale where 32767 = full scale after baseGain), out: clipped int16.
  // The gain glides from the last block's to this one's across the block (no step).
  // frozen: music is being followed (the gain stays, unless the sound really clips);
  // ignore: the robot's own sound is playing - these samples teach the gain nothing.
  void process(const float* x, int16_t* out, size_t n, uint32_t now, bool frozen, bool ignore = false);
  void reset();
  MicAgc& agc() { return agc_; }
  const MicAgc& agc() const { return agc_; }
  float gainDb() const { return agc_.gainDb(); }

 private:
  HighPass2 hp_;
  MicAgc agc_;
  float base_ = 1.0f;
  float lastGain_ = 1.0f;
  bool configured_ = false;
};

}  // namespace robot
