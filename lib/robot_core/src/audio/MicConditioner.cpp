#include "audio/MicConditioner.h"

#include <cmath>

namespace robot {

namespace {
constexpr float kPi = 3.14159265358979f;
inline float toDb(float v) { return 20.0f * std::log10(v > 1e-6f ? v : 1e-6f); }
}  // namespace

// ------------------------------------------------------------- high-pass ---
void HighPass2::setup(float fc, float fs) {
  const float w = 2.0f * kPi * fc / fs, c = std::cos(w), al = std::sin(w) / (2.0f * 0.70710678f);
  const float a0 = 1.0f + al;
  b0_ = (1.0f + c) / 2.0f / a0;
  b1_ = -(1.0f + c) / a0;
  b2_ = b0_;
  a1_ = -2.0f * c / a0;
  a2_ = (1.0f - al) / a0;
  reset();
}

float HighPass2::gainAt(float hz, float fs) const {
  // |H(e^jw)| from the coefficients
  const float w = 2.0f * kPi * hz / fs;
  const float c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
  const float nr = b0_ + b1_ * c1 + b2_ * c2, ni = -(b1_ * s1 + b2_ * s2);
  const float dr = 1.0f + a1_ * c1 + a2_ * c2, di = -(a1_ * s1 + a2_ * s2);
  return std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
}

// ------------------------------------------------------------------- AGC ---
void MicAgc::setAuto(bool on) {
  if (on == auto_) return;
  auto_ = on;
  reset();
}

void MicAgc::reset() {
  set(0.0f);
  hot_ = 0.0f;
  clipShare_ = 0.0f;
  peakDb_ = -120.0f;
  haveLast_ = false;
  anyChange_ = false;
  loudAt_ = 0;
  lastReleaseAt_ = 0;
  loggedDb_ = 0.0f;
  anyLog_ = false;
}

void MicAgc::set(float db) {
  gainDb_ = db;
  gain_ = std::pow(10.0f, db / 20.0f);
}

bool MicAgc::block(float peak, size_t clipped, size_t n, uint32_t now, bool frozen) {
  if (n == 0) return false;
  const float blockMs = static_cast<float>(n) * 1000.0f / p_.sampleRate;
  const float a = blockMs >= p_.hotWindowMs ? 1.0f : blockMs / p_.hotWindowMs;
  hot_ += a * ((peak >= p_.hotPeak ? 1.0f : 0.0f) - hot_);
  const float ac = blockMs >= 1000.0f ? 1.0f : blockMs / 1000.0f;
  clipShare_ += ac * (static_cast<float>(clipped) / static_cast<float>(n) - clipShare_);
  const float pdb = toDb(peak);
  const float decayed = peakDb_ - 6.0f * blockMs / 1000.0f;  // the hold falls 6 dB a second
  peakDb_ = pdb > decayed ? pdb : decayed;
  if (!haveLast_) {
    haveLast_ = true;
    loudAt_ = now;
  }
  if (pdb > p_.quietPeakDb) loudAt_ = now;
  last_ = now;
  if (!auto_) return false;

  const bool overloaded = hot_ >= p_.hotShare;
  const bool severe = clipShare_ >= p_.severeClipShare;
  const bool mayStep = !anyChange_ || now - lastChangeAt_ >= p_.attackGapMs;
  if (((overloaded && !frozen) || (severe && frozen)) && mayStep) {
    float step = peakDb_ - p_.targetPeakDb;
    step = step < p_.minStepDb ? p_.minStepDb : (step > p_.maxStepDb ? p_.maxStepDb : step);
    float db = gainDb_ - step;
    if (db < p_.minDb) db = p_.minDb;
    if (db < gainDb_ - 0.01f) {
      const float took = gainDb_ - db;
      set(db);
      hot_ = 0.0f;
      clipShare_ = 0.0f;
      peakDb_ -= took;
      loudAt_ = now;
      lastChangeAt_ = now;
      lastReleaseAt_ = now;
      anyChange_ = true;
      return true;
    }
    return false;
  }
  if (!frozen && gainDb_ < 0.0f && now - loudAt_ >= p_.quietMs && now - lastReleaseAt_ >= p_.releaseEveryMs) {
    float db = gainDb_ + p_.releaseStepDb;
    if (db > 0.0f) db = 0.0f;
    set(db);
    lastReleaseAt_ = now;
    lastChangeAt_ = now;
    anyChange_ = true;
    return true;
  }
  return false;
}

bool MicAgc::takeLogNote(uint32_t now) {
  if (!auto_) return false;
  const float d = gainDb_ > loggedDb_ ? gainDb_ - loggedDb_ : loggedDb_ - gainDb_;
  const bool back = gainDb_ == 0.0f && loggedDb_ != 0.0f;
  if (back || (d >= p_.logStepDb && (!anyLog_ || now - loggedAt_ >= p_.logGapMs))) {
    loggedDb_ = gainDb_;
    loggedAt_ = now;
    anyLog_ = true;
    return true;
  }
  return false;
}

// ----------------------------------------------------------- conditioner ---
MicConditioner::MicConditioner(float highPassHz, float sampleRate, const MicAgc::Params& p) : agc_(p) {
  hp_.setup(highPassHz, sampleRate);
}

void MicConditioner::configure(float baseGain, bool autoGain) {
  if (!configured_) lastGain_ = baseGain;
  configured_ = true;
  base_ = baseGain;
  agc_.setAuto(autoGain);
}

void MicConditioner::reset() {
  hp_.reset();
  lastGain_ = base_ * agc_.gain();
}

void MicConditioner::process(const float* x, int16_t* out, size_t n, uint32_t now, bool frozen, bool ignore) {
  if (n == 0) return;
  const float g1 = base_ * agc_.gain();
  const float g0 = lastGain_;
  const float dg = (g1 - g0) / static_cast<float>(n);
  float peak = 0.0f;
  size_t clipped = 0;
  for (size_t i = 0; i < n; ++i) {
    const float g = g0 + dg * static_cast<float>(i + 1);
    float s = hp_.step(x[i]) * g;
    const float m = s < 0.0f ? -s : s;
    if (m > peak) peak = m;
    if (s > 32767.0f) {
      s = 32767.0f;
      ++clipped;
    } else if (s < -32768.0f) {
      s = -32768.0f;
      ++clipped;
    }
    out[i] = static_cast<int16_t>(s);
  }
  lastGain_ = g1;
  if (!ignore) agc_.block(peak / 32768.0f, clipped, n, now, frozen);
}

}  // namespace robot
