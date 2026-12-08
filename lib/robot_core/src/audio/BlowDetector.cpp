#include "audio/BlowDetector.h"

#include <cmath>

#include "config/Config.h"

namespace robot {

void BlowDetector::reset() {
  fill_ = 0;
  histBlocks_ = 0;
  lastSample_ = 0.0f;
  haveFloor_ = false;
  floor_ = -60.0f;
  runMs_ = 0;
  voicingSum_ = 0.0f;
  voicingN_ = 0;
  fired_ = false;
  dbg_ = BlowDebug();
}

bool BlowDetector::push(const int16_t* pcm, size_t n, uint32_t now, bool armed) {
  bool any = false;
  for (size_t i = 0; i < n; ++i) {
    buf_[fill_++] = pcm[i];
    if (fill_ == kBlock) {
      fill_ = 0;
      if (block(now, armed)) any = true;
    }
  }
  return any;
}

bool BlowDetector::block(uint32_t now, bool armed) {
  double sumSq = 0.0;
  double mean = 0.0;
  for (int i = 0; i < kBlock; ++i) mean += buf_[i];
  mean /= kBlock;
  for (int i = 0; i < kBlock; ++i) {
    const double v = buf_[i] - mean;
    sumSq += v * v;
  }
  const float rms = static_cast<float>(std::sqrt(sumSq / kBlock));
  const float db = rms > 0.5f ? 20.0f * std::log10(rms / 32768.0f) : -99.0f;
  // Pre-emphasis (the highs count more): the rumble of breath on the microphone becomes plain
  // noise, while a voice keeps its pitch. Two blocks (32 ms) are kept for the note test.
  for (int i = 0; i < kBlock; ++i) hist_[i] = hist_[i + kBlock];
  for (int i = 0; i < kBlock; ++i) {
    const float v = static_cast<float>(buf_[i]);
    hist_[kBlock + i] = v - 0.95f * lastSample_;
    lastSample_ = v;
  }
  if (histBlocks_ < 2) ++histBlocks_;

  // The room's usual level: follows a quieter room at once, a louder one only slowly
  // (a blow of a second hardly moves it).
  if (!haveFloor_) {
    floor_ = db;
    haveFloor_ = true;
  } else if (db < floor_) {
    floor_ += (db - floor_) * 0.3f;
  } else {
    floor_ += (db - floor_) * 0.004f;
  }

  if (!armed) {  // only the room's level
    runMs_ = 0;
    voicingSum_ = 0.0f;
    voicingN_ = 0;
    fired_ = false;
    histBlocks_ = 0;
    dbg_.db = db;
    dbg_.floorDb = floor_;
    dbg_.runMs = 0;
    return false;
  }
  const float minDb = cfg::kBlowMinDbfs + gainDb_;
  const float need = floor_ + cfg::kBlowAboveFloorDb > minDb ? floor_ + cfg::kBlowAboveFloorDb : minDb;
  const uint32_t blockMs = kBlock * 1000u / rate_;
  bool fire = false;
  if (db >= need) {
    // Is it a note? Normalised autocorrelation over the pitch of voices (80..400 Hz).
    float best = 0.0f;
    if (histBlocks_ >= 2) {
      // float only (the ESP32-S3 has no hardware double); energies from running sums
      constexpr int n = 2 * kBlock;
      float* cum = cum_;
      cum[0] = 0.0f;
      for (int i = 0; i < n; ++i) cum[i + 1] = cum[i] + hist_[i] * hist_[i];
      const int lo = static_cast<int>(rate_ / 400u), hi = static_cast<int>(rate_ / 80u);
      for (int lag = lo; lag <= hi; lag += 2) {
        float c = 0.0f;
        for (int i = 0; i + lag < n; ++i) c += hist_[i] * hist_[i + lag];
        const float e1 = cum[n - lag], e2 = cum[n] - cum[lag];
        const float den = std::sqrt(e1 * e2);
        const float r = den > 0.0f ? c / den : 0.0f;
        if (r > best) best = r;
      }
    }
    runMs_ += blockMs;
    voicingSum_ += best;
    ++voicingN_;
    dbg_.voicing = best;
    if (!fired_ && runMs_ >= cfg::kBlowMinMs) {
      const float voicing = voicingSum_ / voicingN_;
      const bool rested = !everFired_ || now - lastFireAt_ >= cfg::kBlowRefractoryMs;
      if (voicing <= cfg::kBlowMaxVoicing && rested) {
        fire = true;
        fired_ = true;
        everFired_ = true;
        lastFireAt_ = now;
      }
    }
  } else {
    runMs_ = 0;
    voicingSum_ = 0.0f;
    voicingN_ = 0;
    fired_ = false;
    dbg_.voicing = 0.0f;
  }
  dbg_.db = db;
  dbg_.floorDb = floor_;
  dbg_.runMs = runMs_;
  return fire;
}

}  // namespace robot
