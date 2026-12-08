#include "audio/MusicDetector.h"

#include <cmath>
#include <cstring>
#include <initializer_list>

#include "util/MathUtil.h"

namespace robot {

namespace {
constexpr float kFps = static_cast<float>(cfg::kMicSampleRate) / cfg::kMusicHop;  // 31.25
constexpr int kSub = 64;  // 4 ms sub-blocks for sudden sounds
constexpr int kBandLo[3] = {2, 13, 128};    // onset bands: ~30..200 Hz, 200 Hz..2 kHz, 2..8 kHz
constexpr int kBandHi[3] = {13, 128, 512};  // (exclusive)

float toDb(float power) { return 10.0f * std::log10(power + 1e-12f); }

// p-th quantile (0..1) of n values; sorts v in place (insertion sort, n ≤ a few hundred).
float quantile(float* v, int n, float p) {
  for (int i = 1; i < n; ++i)
    for (int j = i; j > 0 && v[j] < v[j - 1]; --j) {
      const float t = v[j];
      v[j] = v[j - 1];
      v[j - 1] = t;
    }
  int k = static_cast<int>(p * (n - 1) + 0.5f);
  return v[k < 0 ? 0 : (k >= n ? n - 1 : k)];
}
}  // namespace

MusicDetector::MusicDetector() {
  fft_.init(kN);
  for (int i = 0; i < kN; ++i) {
    window_[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * i / (kN - 1));
    cosTab_[i] = std::cos(2.0f * kPi * i / kN);
  }
  reset();
}

void MusicDetector::reset() {
  fill_ = 0;
  havePrev_ = false;
  count_ = 0;
  framesSinceEval_ = 0;
  floorInit_ = false;
  floorDb_ = cfg::kMusicFloorInitDb;
  lastEvalAt_ = 0;
  on_ = false;
  evidence_ = 0.0f;
  lastGoodAt_ = 0;
  songBpm_ = 0.0f;
  pendingBpm_ = 0.0f;
  pendingCount_ = 0;
  songRefDb_ = -120.0f;
  onsetRef_ = -1.0f;
  drive_ = 0.0f;
  hype_ = false;
  hypeAcc_ = 0.0f;
  muted_ = false;
  anyLoud_ = false;
  std::memset(peakAge_, 0, sizeof(peakAge_));
  std::memset(peakOrigin_, 0, sizeof(peakOrigin_));
  level_ = Ring<kFloorN>();
  tonal_ = Ring<kWinN>();
  f0_ = Ring<kWinN>();
  clarity_ = Ring<kWinN>();
  for (auto& o : onset_) o = Ring<kBeatN>();
  hf_ = Ring<kWinN>();
  age_ = Ring<kWinN>();
  tuneC_ = Ring<kBeatN>();
  tuneS_ = Ring<kBeatN>();
  tuneE_ = Ring<kBeatN>();
  tuneC2_ = Ring<kBeatN>();
  tuneS2_ = Ring<kBeatN>();
  births_ = Ring<kWinN>();
  all_ = Ring<kWinN>();
  std::memset(chroma_, 0, sizeof(chroma_));
  chromaHead_ = 0;
  changeAcc_ = 0.0f;
  changeN_ = 0;
  std::memset(changeRing_, 0, sizeof(changeRing_));
  changeHead_ = 0;
  peak_ = Ring<cfg::kLoudRecentFrames>();
  for (float& v : level_.v) v = -120.0f;
  bgLevel_ = Ring<kFloorN>();
  bgCount_ = 0;
  offAt_ = 0;
  lastMusicAt_ = 0;
  for (float& v : peak_.v) v = -120.0f;
  feat_ = MusicFeatures();
}

int MusicDetector::push(const int16_t* pcm, size_t n, uint32_t nowMs, Event* out, int maxOut) {
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    buf_[fill_++] = pcm[i] * (1.0f / 32768.0f);
    if (fill_ == kN) {
      processFrame(nowMs, out, maxOut, count);
      std::memmove(buf_, buf_ + kHop, sizeof(float) * (kN - kHop));
      fill_ = kN - kHop;
    }
  }
  return count;
}

// ------------------------------------------------------------------ frames --
void MusicDetector::processFrame(uint32_t now, Event* out, int maxOut, int& count) {
  if (muted_) {
    if (static_cast<int32_t>(now - muteUntil_) < 0) {
      havePrev_ = false;  // no fake onset right after our own sound
      std::memset(peakAge_, 0, sizeof(peakAge_));
      return;
    }
    muted_ = false;
    if (on_) lastGoodAt_ = lastMusicAt_ = now;  // the pause was ours, not the song's
    lastEvalAt_ = 0;
  }

  float sumSq = 0.0f;
  for (int i = 0; i < kN; ++i) {
    sumSq += buf_[i] * buf_[i];
    re_[i] = buf_[i] * window_[i];
    im_[i] = 0.0f;
  }
  const float db = toDb(sumSq / kN);
  feat_.levelDb = db;

  // Loudest 4 ms of the newest hop: a fist on the table is short and sharp.
  float peakPow = 0.0f;
  for (int s = kN - kHop; s + kSub <= kN; s += kSub) {
    float p = 0.0f;
    for (int i = s; i < s + kSub; ++i) p += buf_[i] * buf_[i];
    peakPow = p > peakPow ? p : peakPow;
  }
  const float peakDb = toDb(peakPow / kSub);

  fft_.forward(re_, im_);
  float flux[kBands] = {0.0f, 0.0f, 0.0f};
  float hfPow = 0.0f, allPow = 0.0f;
  for (int k = 0; k <= kHalf; ++k) {
    const float pw = re_[k] * re_[k] + im_[k] * im_[k];
    pow_[k] = pw;
    logPow_[k] = toDb(pw);
    const float lm = std::log(std::sqrt(pw) + 1e-3f);
    if (havePrev_) {
      const float d = lm - prevLogMag_[k];
      if (d > 0.0f)
        for (int b = 0; b < kBands; ++b)
          if (k >= kBandLo[b] && k < kBandHi[b]) flux[b] += d;
    }
    prevLogMag_[k] = lm;
    if (k >= 7) allPow += pw;
    if (k >= 128) hfPow += pw;
  }
  hf_.push(hfPow);
  all_.push(allPow);
  for (int b = 0; b < kBands; ++b) onset_[b].push(havePrev_ ? flux[b] / (kBandHi[b] - kBandLo[b]) : 0.0f);
  havePrev_ = true;

  float f0 = 0.0f, clarity = 0.0f;
  pitch(f0, clarity);
  float* chroma = chroma_[chromaHead_];
  float age = 0.0f, births = 0.0f, tune[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  tonal_.push(tonalFraction(chroma, age, births, tune));
  tuneC_.push(tune[0]);
  tuneS_.push(tune[1]);
  tuneE_.push(tune[2]);
  tuneC2_.push(tune[3]);
  tuneS2_.push(tune[4]);
  age_.push(age);
  births_.push(births);
  {  // note change vs 0.5 s ago (cosine distance of the steady notes' pitch classes)
    const float* old = chroma_[(chromaHead_ + 1) % (kChromaLag + 1)];
    float ab = 0.0f, aa = 0.0f, bb = 0.0f;
    for (int c = 0; c < 12; ++c) {
      ab += chroma[c] * old[c];
      aa += chroma[c] * chroma[c];
      bb += old[c] * old[c];
    }
    if (aa > 1e-20f && bb > 1e-20f) {
      changeAcc_ += 1.0f - ab / std::sqrt(aa * bb);
      ++changeN_;
    }
    chromaHead_ = (chromaHead_ + 1) % (kChromaLag + 1);
  }
  f0_.push(f0);
  clarity_.push(clarity);

  detectLoud(now, db, peakDb, out, maxOut, count);
  level_.push(db);
  if (!on_) {  // the song itself never becomes "the room" (it would hide the song when it comes back)
    bgLevel_.push(db);
    if (bgCount_ < kFloorN) ++bgCount_;
  }
  peak_.push(peakDb);
  if (count_ < 1000000) ++count_;

  if (++framesSinceEval_ >= cfg::kMusicEvalEvery) {
    framesSinceEval_ = 0;
    evaluate(now, out, maxOut, count);
  }
}

// Steady notes: spectral peaks (≥ 8 dB above their 17-bin neighbourhood) that stay on the
// same frequency (±1 bin from where they started) for ≥ 4 frames. Returns the share of the
// 94 Hz..4 kHz energy in them. Instruments and singing are full of them; creaks, steps,
// typing, wind and fans have almost none, and talking keeps sliding off them.
float MusicDetector::tonalFraction(float* chroma, float& ageOut, float& birthsOut, float* tune) {
  float ageSum = 0.0f;
  int born = 0;
  for (int c = 0; c < 12; ++c) chroma[c] = 0.0f;
  // 17-bin moving average of the dB spectrum (running sum)
  constexpr int kHalfW = 8;
  float run = 0.0f;
  for (int k = kTonLo - 2 - kHalfW; k <= kTonLo - 2 + kHalfW; ++k) run += logPow_[k < 0 ? 0 : k];
  float bandPow = 0.0f, tonalPow = 0.0f;
  for (int k = 0; k < kTonHi + 2; ++k) {
    newAge_[k] = 0;
    newOrigin_[k] = 0;
  }
  for (int k = kTonLo - 2; k < kTonHi; ++k) {
    if (k > kTonLo - 2) {  // slide the window to centre k
      const int add = k + kHalfW, drop = k - kHalfW - 1;
      run += logPow_[add] - logPow_[drop < 0 ? 0 : drop];
    }
    if (k < kTonLo) continue;
    bandPow += pow_[k];
    const float v = logPow_[k];
    if (v < logPow_[k - 1] || v < logPow_[k + 1] || v < logPow_[k - 2] || v < logPow_[k + 2]) continue;
    if (v - run / (2 * kHalfW + 1) < cfg::kMusicPeakProminenceDb) continue;
    // continue a track from the previous frame (same bin or a neighbour, not drifted)
    int best = -1;
    for (int d : {0, -1, 1}) {
      const int j = k + d;
      if (peakAge_[j] > 0 && std::abs(k - peakOrigin_[j]) <= 1 && (best < 0 || peakAge_[j] > peakAge_[best])) best = j;
    }
    if (best >= 0) {
      newAge_[k] = static_cast<int16_t>(peakAge_[best] < 1000 ? peakAge_[best] + 1 : 1000);
      newOrigin_[k] = peakOrigin_[best];
    } else {
      newAge_[k] = 1;
      newOrigin_[k] = static_cast<int16_t>(k);
    }
    if (newAge_[k] >= cfg::kMusicStablePeakFrames) {
      const float e = pow_[k - 1] + pow_[k] + pow_[k + 1];
      tonalPow += e;
      ageSum += e * (newAge_[k] < 200 ? newAge_[k] : 200);
      if (newAge_[k] == cfg::kMusicStablePeakFrames) ++born;
      // pitch class of the peak (bin centre refined from its neighbours)
      const float den = logPow_[k - 1] - 2.0f * v + logPow_[k + 1];
      const float d = den != 0.0f ? 0.5f * (logPow_[k - 1] - logPow_[k + 1]) / den : 0.0f;
      const float hz = (k + d) * static_cast<float>(cfg::kMicSampleRate) / kN;
      float pc = std::fmod(12.0f * std::log2(hz / 440.0f) + 1200.0f, 12.0f);
      int c = static_cast<int>(pc + 0.5f) % 12;
      chroma[c] += e;
      if (k >= 20) {  // above ~300 Hz the bin is fine enough to tell a tuning (~0.05 semitone)
        const float frac = pc - std::floor(pc);
        const float w = 1.0f;  // every steady note votes the same (not just the loudest one)
        tune[0] += w * cosTab_[static_cast<int>(frac * kN) & (kN - 1)];
        tune[1] += w * cosTab_[(static_cast<int>(frac * kN) + 3 * kN / 4) & (kN - 1)];
        tune[2] += w;
        const int q = static_cast<int>(2.0f * frac * kN);  // quarter-tone grid: twice the angle
        tune[3] += w * cosTab_[q & (kN - 1)];
        tune[4] += w * cosTab_[(q + 3 * kN / 4) & (kN - 1)];
      }
    }
  }
  std::memcpy(peakAge_, newAge_, sizeof(peakAge_));
  std::memcpy(peakOrigin_, newOrigin_, sizeof(peakOrigin_));
  ageOut = tonalPow > 1e-20f ? ageSum / tonalPow : 0.0f;
  birthsOut = static_cast<float>(born);
  if (bandPow <= 1e-12f) return 0.0f;
  const float t = tonalPow / bandPow;
  return t > 1.0f ? 1.0f : t;
}

// Pitch (80..400 Hz) from the autocorrelation = cosine transform of the power spectrum
// below 2 kHz. clarity = normalised autocorrelation at the best lag (> 0.5 = voiced).
void MusicDetector::pitch(float& f0, float& clarity) {
  f0 = 0.0f;
  clarity = 0.0f;
  float r0 = pow_[0];
  for (int k = 1; k < kPitchBins; ++k) r0 += 2.0f * pow_[k];
  if (r0 <= 1e-12f) return;
  float r[kLagMax + 2];
  int bestLag = -1;
  float best = -2.0f;
  for (int lag = kLagMin - 1; lag <= kLagMax + 1; ++lag) {
    float s = pow_[0];
    int idx = 0;
    for (int k = 1; k < kPitchBins; ++k) {
      idx += lag;
      idx &= (kN - 1);
      s += 2.0f * pow_[k] * cosTab_[idx];
    }
    r[lag] = s / r0;
    if (lag >= kLagMin && lag <= kLagMax && r[lag] > best) {
      best = r[lag];
      bestLag = lag;
    }
  }
  if (bestLag < 0) return;
  const float y0 = r[bestLag - 1], y1 = r[bestLag], y2 = r[bestLag + 1];
  const float den = y0 - 2.0f * y1 + y2;
  float d = (den != 0.0f) ? 0.5f * (y0 - y2) / den : 0.0f;
  if (d < -0.5f) d = -0.5f;
  if (d > 0.5f) d = 0.5f;
  clarity = y1;
  f0 = static_cast<float>(cfg::kMicSampleRate) / (bestLag + d);
}

// ------------------------------------------------------------- sudden sounds --
// A sudden loud sound (fist on the table, clap, door): its loudest 4 ms AND the 64 ms
// around it are far above the room's usual level, and far above anything heard in the last
// 1.5 s (so the beat of a song or the syllables of someone talking don't count again and again).
void MusicDetector::detectLoud(uint32_t now, float db, float peakDb, Event* out, int maxOut, int& count) {
  if (on_ || count_ < cfg::kLoudRecentFrames) return;
  if (anyLoud_ && elapsed(now, lastLoudAt_) < cfg::kLoudRefractoryMs) return;
  if (peakDb < cfg::kLoudMinDb + gainDb_) return;
  float lv[cfg::kMusicGateFrames];
  for (int i = 0; i < cfg::kMusicGateFrames; ++i) lv[i] = level_.back(i);
  const float usual = quantile(lv, cfg::kMusicGateFrames, 0.5f);
  float recentPeak = -200.0f;
  for (int i = 0; i < cfg::kLoudRecentFrames; ++i) recentPeak = peak_.back(i) > recentPeak ? peak_.back(i) : recentPeak;
  if (peakDb - usual < cfg::kLoudJumpDb) return;
  if (db - usual < cfg::kLoudFrameJumpDb) return;
  if (peakDb - recentPeak < cfg::kLoudNoveltyDb) return;
  anyLoud_ = true;
  lastLoudAt_ = now;
  if (count < maxOut) out[count++] = makeEvent(EventType::LoudSound, now, peakDb - usual);
}

// ---------------------------------------------------------------- room floor --
void MusicDetector::updateFloor(float dtS) {
  const int n = bgCount_;
  if (n < cfg::kMusicGateFrames) return;
  for (int i = 0; i < n; ++i) work_[i] = bgLevel_.back(i);
  const float cand = quantile(work_, n, cfg::kMusicFloorPercentile);
  // The first second of listening sets it (the robot is switched on in a quiet room, a busy
  // booth, next to the neighbour's music — all of that is "the room"). Music that was already
  // playing right next to it when the microphone started counts once there has been a pause.
  if (!floorInit_ || cand < floorDb_) {
    floorDb_ = cand;
    floorInit_ = true;
    return;
  }
  const bool songNear = on_ || evidence_ > 0.0f || (offAt_ != 0 && elapsed(lastEvalAt_, offAt_) < cfg::kMusicFloorHoldMs);
  const float rate = songNear ? cfg::kMusicFloorRiseOnDbPerS : cfg::kMusicFloorRiseDbPerS;
  const float up = floorDb_ + rate * dtS;
  floorDb_ = cand < up ? cand : up;
}

// ---------------------------------------------------------------------- beat --
// Autocorrelation of the onset envelope (all bands) over the last frames, 60..200 BPM.
// regularity = min(r(lag), r(2·lag)): the beat after next is on time too (steps and knocks
// drift). bands = in how many bands the same period repeats.
void MusicDetector::beat(int L, float& strength, float& regularity, int& bands, float& bpm) {
  strength = regularity = 0.0f;
  feat_.subdivision = 0.0f;
  bands = 0;
  feat_.beatBandMask = 0;
  bpm = 0.0f;
  float* x = work_;
  float* sm = work_ + kBeatN;
  float mean = 0.0f;
  for (int i = 0; i < L; ++i) {
    const int back = L - 1 - i;  // oldest → newest
    x[i] = onset_[0].back(back) + onset_[1].back(back) + onset_[2].back(back);
    mean += x[i];
  }
  mean /= L;
  // For the tempo only: a lightly smoothed copy ([1 2 1]/4), so beats that fall between frames
  // (150 BPM = 12.5 frames) still correlate at the neighbouring whole lags.
  float smR0 = 0.0f;
  for (int i = 0; i < L; ++i) {
    const float p = x[i > 0 ? i - 1 : i], q = x[i < L - 1 ? i + 1 : i];
    sm[i] = 0.25f * p + 0.5f * x[i] + 0.25f * q - mean;
    smR0 += sm[i] * sm[i];
  }
  float r0 = 0.0f;
  for (int i = 0; i < L; ++i) {
    x[i] -= mean;
    r0 += x[i] * x[i];
  }
  if (r0 <= 1e-12f) return;
  const int lagMin = static_cast<int>(60.0f * kFps / cfg::kMusicSearchMaxBpm);
  int lagMax = static_cast<int>(60.0f * kFps / cfg::kMusicMinBpm + 0.5f);
  if (lagMax > L / 2) lagMax = L / 2;
  const int lagTop = 2 * lagMax + 1 < L - 1 ? 2 * lagMax + 1 : L - 1;
  for (int lag = 1; lag <= lagTop; ++lag) {
    float s = 0.0f;
    for (int i = 0; i + lag < L; ++i) s += x[i] * x[i + lag];
    acf_[lag] = (s / r0) * (static_cast<float>(L) / (L - lag));
  }
  int bestLag = 0;
  for (int lag = lagMin; lag <= lagMax; ++lag)
    if (acf_[lag] > strength) {
      strength = acf_[lag];
      bestLag = lag;
    }
  // how alike the bands' onsets are (zero lag): one broadband click → ~1, a band → less
  {
    float m[kBands] = {0, 0, 0}, e[kBands] = {0, 0, 0}, c[kBands] = {0, 0, 0};
    for (int b = 0; b < kBands; ++b) {
      for (int i = 0; i < L; ++i) m[b] += onset_[b].back(i);
      m[b] /= L;
    }
    for (int i = 0; i < L; ++i) {
      const float a0 = onset_[0].back(i) - m[0], a1 = onset_[1].back(i) - m[1], a2 = onset_[2].back(i) - m[2];
      e[0] += a0 * a0;
      e[1] += a1 * a1;
      e[2] += a2 * a2;
      c[0] += a0 * a1;
      c[1] += a1 * a2;
      c[2] += a0 * a2;
    }
    const float r01 = (e[0] > 0 && e[1] > 0) ? c[0] / std::sqrt(e[0] * e[1]) : 0.0f;
    const float r12 = (e[1] > 0 && e[2] > 0) ? c[1] / std::sqrt(e[1] * e[2]) : 0.0f;
    const float r02 = (e[0] > 0 && e[2] > 0) ? c[2] / std::sqrt(e[0] * e[2]) : 0.0f;
    feat_.bandCorr = (r01 + r12 + r02) / 3.0f;
  }
  if (bestLag == 0) return;
  // The beat period itself, not a multiple of it: the shortest lag that is nearly as strong and
  // fits a whole number of times into the best one (a tick every 12 frames also correlates at 24).
  for (int l = lagMin; l < bestLag; ++l) {
    if (acf_[l] < cfg::kMusicTempoOctaveRatio * strength) continue;
    const float k = static_cast<float>(bestLag) / l;
    if (std::fabs(k - std::floor(k + 0.5f)) * l <= 1.0f) {
      bestLag = l;
      break;
    }
  }
  auto near = [&](int lag) {
    float m = 0.0f;
    for (int l = lag - 1; l <= lag + 1; ++l)
      if (l > 0 && l <= lagTop && acf_[l] > m) m = acf_[l];
    return m;
  };
  const float r1 = near(bestLag), r2 = near(2 * bestLag);
  regularity = r1 < r2 ? r1 : r2;
  feat_.subdivision = bestLag >= 6 ? near((bestLag + 1) / 2) : 0.0f;
  // per band, at the same period
  for (int b = 0; b < kBands; ++b) {
    float m = 0.0f, e = 0.0f;
    for (int i = 0; i < L; ++i) m += onset_[b].back(i);
    m /= L;
    for (int i = 0; i < L; ++i) {
      const float v = onset_[b].back(i) - m;
      e += v * v;
    }
    if (e <= 1e-12f) continue;
    float best = 0.0f;
    for (int lag = bestLag - 1; lag <= bestLag + 1; ++lag) {
      if (lag <= 0) continue;
      float s = 0.0f;
      for (int i = 0; i + lag < L; ++i) s += (onset_[b].back(i) - m) * (onset_[b].back(i + lag) - m);
      const float r = (s / e) * (static_cast<float>(L) / (L - lag));
      best = r > best ? r : best;
    }
    if (best > cfg::kMusicBandBeatMin) {
      ++bands;
      feat_.beatBandMask |= static_cast<uint8_t>(1u << b);
    }
  }
  // Tempo (eye bounce) from the smoothed copy, with a mild preference for ~120 BPM so a dotted
  // rhythm (3 eighths) doesn't win, refined between frames (a beat is rarely a whole number of
  // 32 ms frames: 128 BPM = 14.65). Hi-hats on the eighths make "every other beat" look as good
  // as every beat: prefer the faster tempo when it is nearly as strong.
  float tempoAcf[kBeatN + 2] = {};
  int tLag = 0;
  float tScore = -1e9f;
  if (smR0 > 1e-12f) {
    for (int lag = lagMin - 1; lag <= lagMax + 1 && lag < L - 1; ++lag) {
      float acc = 0.0f;
      for (int i = 0; i + lag < L; ++i) acc += sm[i] * sm[i + lag];
      tempoAcf[lag] = (acc / smR0) * (static_cast<float>(L) / (L - lag));
    }
    for (int lag = lagMin; lag <= lagMax && lag < L - 1; ++lag) {
      if (tempoAcf[lag] < tempoAcf[lag - 1] || tempoAcf[lag] < tempoAcf[lag + 1]) continue;  // peaks only
      const float lb = std::log2((60.0f * kFps / lag) / 120.0f);
      const float score = tempoAcf[lag] * std::exp(-0.5f * lb * lb);
      if (score > tScore) {
        tScore = score;
        tLag = lag;
      }
    }
  }
  if (tLag == 0) tLag = bestLag;
  // Update 40: tempos 3/2 or 4/3 apart (a beat of three eighths, a dotted rhythm) can look as
  // strong as the real one when hi-hats tick on every eighth. The kick drum decides: of the
  // nearly-as-strong candidates, the one the bass repeats at clearly best.
  if (tLag > 0 && smR0 > 1e-12f) {
    // The kick alone: bass onsets minus what a broadband hit (hi-hat noise, a snare) also puts
    // into the bass — the part of the bass that follows the treble, fitted over the window.
    float* kick = work_;  // (free again: x / sm are no longer needed)
    float hh = 0.0f, bh = 0.0f;
    for (int i = 0; i < L; ++i) {
      const float hi = onset_[2].back(i);
      hh += hi * hi;
      bh += onset_[0].back(i) * hi;
    }
    const float slope = hh > 1e-12f ? bh / hh : 0.0f;
    float m = 0.0f, e = 0.0f;
    for (int i = 0; i < L; ++i) {
      const float k = onset_[0].back(i) - slope * onset_[2].back(i);
      kick[i] = k > 0.0f ? k : 0.0f;
      m += kick[i];
    }
    m /= L;
    for (int i = 0; i < L; ++i) {
      kick[i] -= m;
      e += kick[i] * kick[i];
    }
    if (e > 1e-12f) {
      const int top = lagMax + 1 < L - 1 ? lagMax + 1 : L - 2;
      for (int lag = 1; lag <= top; ++lag) {
        float acc = 0.0f;
        for (int i = 0; i + lag < L; ++i) acc += kick[i] * kick[i + lag];
        bassAcf_[lag] = (acc / e) * (static_cast<float>(L) / (L - lag));
      }
      auto bassAt = [&](int lag) {
        float b = 0.0f;
        for (int l = lag - 1; l <= lag + 1; ++l)
          if (l >= 1 && l <= top && bassAcf_[l] > b) b = bassAcf_[l];
        return b;
      };
      const float here = bassAt(tLag);
      int alt = tLag;
      float altBass = here;
      for (float r : {1.5f, 2.0f / 3.0f, 4.0f / 3.0f, 0.75f}) {
        const int lag = static_cast<int>(tLag * r + 0.5f);
        if (lag < lagMin || lag > lagMax || lag >= L - 1) continue;
        float peak = tempoAcf[lag];  // (a beat between two frames: its peak is split over both)
        if (lag + 1 <= lagMax + 1 && tempoAcf[lag + 1] > peak) peak = tempoAcf[lag + 1];
        if (tempoAcf[lag - 1] > peak) peak = tempoAcf[lag - 1];
        if (peak < cfg::kTempoBassAltMinRatio * tempoAcf[tLag]) continue;  // must be a real candidate
        const float b = bassAt(lag);
        if (b > altBass) {
          altBass = b;
          alt = lag;
        }
      }
      if (alt != tLag && altBass >= cfg::kTempoBassMin && altBass >= here + cfg::kTempoBassMargin) {
        // (re-centre on its own peak)
        int best = alt;
        for (int l = alt - 1; l <= alt + 1; ++l)
          if (l >= lagMin && l <= lagMax && tempoAcf[l] > tempoAcf[best]) best = l;
        tLag = best;
      }
    }
  }
  {
    const int half = tLag / 2;
    int hl = half;
    if (half >= lagMin) {
      if (half + 1 <= lagMax && tempoAcf[half + 1] > tempoAcf[hl]) hl = half + 1;
      if (tempoAcf[hl] >= cfg::kMusicTempoOctaveRatio * tempoAcf[tLag]) tLag = hl;
    }
  }
  float d = 0.0f;
  if (tLag > 0 && tLag + 1 < kBeatN + 2) {
    const float y0 = tempoAcf[tLag - 1], y1 = tempoAcf[tLag], y2 = tempoAcf[tLag + 1];
    const float den = y0 - 2.0f * y1 + y2;
    d = (den != 0.0f) ? 0.5f * (y0 - y2) / den : 0.0f;
    if (d < -0.5f) d = -0.5f;
    if (d > 0.5f) d = 0.5f;
  }
  bpm = 60.0f * kFps / (tLag + d);
  while (bpm > cfg::kMusicMaxBpm) bpm *= 0.5f;
  while (bpm < cfg::kMusicMinBpm) bpm *= 2.0f;
}

// ------------------------------------------------------------- tempo & beat --
// Into the octave the eyes bounce in ([kBounceMinBpm, 2·kBounceMinBpm)): 140 and 70 bounce alike.
float MusicDetector::foldBpm(float bpm) {
  if (bpm <= 0.0f) return bpm;
  while (bpm >= 2.0f * cfg::kBounceMinBpm) bpm *= 0.5f;
  while (bpm < cfg::kBounceMinBpm) bpm *= 2.0f;
  return bpm;
}

// Follows the song's tempo (small drifts at once, a real change after ~1.5 s of agreement) and
// finds when the latest beat was: the comb of beats one period apart that collects the most
// onset energy over the last ~4 s. Sends MusicTempo (BPM + beat time) when there is a beat.
void MusicDetector::followTempo(uint32_t now, Event* out, int maxOut, int& count) {
  if (feat_.periodicity < cfg::kMusicKeepBeat || feat_.bpm <= 0.0f) return;  // no clear beat right now
  // The same beat counted twice as fast or half as fast is the same song: take the octave of
  // this measurement that is closest to the tempo followed so far (no flips 70 ↔ 140).
  float b = feat_.bpm;
  while (b > songBpm_ * 1.41421356f) b *= 0.5f;
  while (b < songBpm_ * 0.70710678f) b *= 2.0f;
  const float ratio = std::fabs(b - songBpm_) / songBpm_;
  if (ratio <= cfg::kTempoSameRatio) {
    songBpm_ += cfg::kTempoFollow * (b - songBpm_);
    pendingCount_ = 0;
  } else if (pendingCount_ > 0 && std::fabs(b - pendingBpm_) / pendingBpm_ <= cfg::kTempoSameRatio) {
    pendingBpm_ = 0.5f * (pendingBpm_ + b);
    // ×3/2, ×2/3, ×4/3, ×3/4 are the same song counted differently (dotted rhythms, triplets):
    // switch to those only if they last much longer; a real new tempo is accepted quickly.
    bool related = false;
    for (float r : {1.5f, 2.0f / 3.0f, 0.75f, 4.0f / 3.0f})
      if (std::fabs(pendingBpm_ / songBpm_ - r) / r <= cfg::kTempoSameRatio) related = true;
    if (++pendingCount_ >= (related ? cfg::kTempoMeterChangeEvals : cfg::kTempoChangeEvals)) {
      songBpm_ = foldBpm(pendingBpm_);
      pendingCount_ = 0;
    }
  } else {
    pendingBpm_ = b;
    pendingCount_ = 1;
  }
  const float period = 60.0f * kFps / songBpm_;
  // where the beat should be if the song kept going as before (keeps it from jumping to the off-beat)
  float expect = -1.0f;
  if (feat_.beatAtMs != 0) {
    const float sinceFrames = static_cast<int32_t>(now - latencyMs_ - cfg::kMusicBeatOffsetMs - feat_.beatAtMs) * kFps / 1000.0f;
    if (sinceFrames >= 0.0f) expect = std::fmod(sinceFrames, period);
  }
  const float ago = beatAgoFrames(period, expect);
  if (ago < 0.0f) return;
  const uint32_t back = latencyMs_ + cfg::kMusicBeatOffsetMs + static_cast<uint32_t>(ago * 1000.0f / kFps + 0.5f);
  feat_.beatAtMs = now - back;
  feat_.drive = driveAt(period, ago);
  drive_ += 0.5f * (feat_.drive - drive_);
  tempoSent_ = true;
  if (count < maxOut) out[count++] = makeEvent(EventType::MusicTempo, feat_.beatAtMs, songBpm_, hype_ ? 1.0f : 0.0f);
}

// How hard the song pounds: the bass (kick drum, bass notes) halfway between the beats, compared
// with on the beats, over the last ~4 s. A song felt at 140 but counted at 70 has its kick on
// both (≈1); a ballad or a half-time part only on the beats (hi-hats and guitars between the
// beats don't count: they are everywhere).
float MusicDetector::driveAt(float period, float ago) {
  const int n = count_ < cfg::kBeatPhaseFrames ? count_ : cfg::kBeatPhaseFrames;
  if (n < 2 * period + 2) return 0.0f;
  float* e = work_;  // bass onsets, newest first — the kick alone (update 40: minus what a
                     // broadband hit, a hi-hat or a snare, also puts into the bass; see beat())
  float hh = 0.0f, bh = 0.0f;
  for (int i = 0; i < n; ++i) {
    const float hi = onset_[2].back(i);
    hh += hi * hi;
    bh += onset_[0].back(i) * hi;
  }
  const float slope = hh > 1e-12f ? bh / hh : 0.0f;
  float mean = 0.0f;
  for (int i = 0; i < n; ++i) {
    const float k = onset_[0].back(i) - slope * onset_[2].back(i);
    e[i] = k > 0.0f ? k : 0.0f;
    mean += e[i];
  }
  mean /= n;
  if (mean <= 1e-9f) return 0.0f;
  float* s = work_ + kBeatN;  // lightly smoothed, above the mean only
  for (int i = 0; i < n; ++i) {
    const float v = 0.25f * e[i > 0 ? i - 1 : i] + 0.5f * e[i] + 0.25f * e[i < n - 1 ? i + 1 : i] - mean;
    s[i] = v > 0.0f ? v : 0.0f;
  }
  auto at = [&](float p) {  // strongest onset within ±1 frame of an expected position
    const int c = static_cast<int>(p + 0.5f);
    float m = 0.0f;
    for (int i = c - 1; i <= c + 1; ++i)
      if (i >= 0 && i < n && s[i] > m) m = s[i];
    return m;
  };
  float on = 0.0f, mid = 0.0f;
  for (float p = ago; p < n - 1; p += period) {
    on += at(p);
    if (p + 0.5f * period < n - 1) mid += at(p + 0.5f * period);
  }
  // Both ways round (update 40): if the beat was found on the off-beat, the kicks sit at "mid";
  // a half-time groove must still read as calm — it's about kicks on BOTH, not which is which.
  const float hi = on > mid ? on : mid, lo = on > mid ? mid : on;
  if (hi <= 1e-9f) return 0.0f;
  return lo / hi;
}

// The song's high points: drums pounding between the beats too, and not a quiet part of the
// song. Changes only between sections: the other state must win for several seconds (leaky,
// so one odd half second doesn't reset it). A break with no beat (only the singer) calms down.
void MusicDetector::updateHype(float dtS, bool musicLike, Event* out, int maxOut, int& count) {
  float p = 0.0f;  // the last 2 s, as power
  for (int i = 0; i < cfg::kMusicSustainFrames; ++i) p += std::pow(10.0f, level_.back(i) * 0.1f);
  const float secDb = toDb(p / cfg::kMusicSustainFrames);
  if (songRefDb_ <= -119.0f) songRefDb_ = secDb;
  else if (musicLike) songRefDb_ += (secDb - songRefDb_) * (dtS / cfg::kHypeRefS);
  feat_.sectionDb = secDb - songRefDb_;
  // Update 40: how busy the drums are (all hits of the last 2 s) against the song's own average
  float hits = 0.0f;
  for (int i = 0; i < cfg::kMusicSustainFrames; ++i) hits += onset_[0].back(i) + onset_[1].back(i) + onset_[2].back(i);
  hits /= cfg::kMusicSustainFrames;
  if (onsetRef_ < 0.0f) onsetRef_ = hits;
  else if (musicLike) onsetRef_ += (hits - onsetRef_) * (dtS / cfg::kHypeRefS);
  feat_.busy = onsetRef_ > 1e-9f ? hits / onsetRef_ : 1.0f;
  const bool beatNow = feat_.periodicity >= cfg::kMusicKeepBeat && tempoSent_;
  if (!beatNow) drive_ *= 0.7f;  // no beat (only the singer): fades
  const float need = hype_ ? cfg::kHypeDriveOff : cfg::kHypeDriveMin;
  // a clear, steady beat in at least two bands, the bass among them (drums, not a piano's
  // running notes or a music box)
  const bool drums = feat_.regularity >= cfg::kMusicBeatRegMin && feat_.beatBands >= cfg::kMusicBeatBandsMin &&
                     (feat_.beatBandMask & 1);
  // The high point of ANY song (update 40): louder than the song's own average and busier
  // drums. (Before, only "bass hits between the counted beats" — which a song counted at its
  // own tempo, 60–120 BPM, never has: its chorus never showed.)
  const bool louder = hype_ ? feat_.sectionDb >= cfg::kHypeLoudOffDb && feat_.busy >= cfg::kHypeBusyOff
                            : feat_.sectionDb >= cfg::kHypeLoudDb && feat_.busy >= cfg::kHypeBusyMin;
  const bool want = beatNow && drums && (drive_ >= need || louder) && feat_.sectionDb >= -cfg::kHypeQuietDb;
  if (want == hype_) {
    hypeAcc_ = hypeAcc_ > dtS ? hypeAcc_ - dtS : 0.0f;
  } else if ((hypeAcc_ += dtS) >= (want ? cfg::kHypeOnS : cfg::kHypeOffS)) {
    hype_ = want;
    hypeAcc_ = 0.0f;
    // tell the face now, even in a break with no new beat
    if (!tempoSent_ && count < maxOut)
      out[count++] = makeEvent(EventType::MusicTempo, feat_.beatAtMs, songBpm_, hype_ ? 1.0f : 0.0f);
  }
  feat_.hype = hype_;
}

// Frames since the latest beat (0 = the newest frame), or -1 without enough history. expect ≥ 0:
// where the beat would be if the song kept its phase; candidates near it get a small bonus.
float MusicDetector::beatAgoFrames(float period, float expect) {
  const int n = count_ < cfg::kBeatPhaseFrames ? count_ : cfg::kBeatPhaseFrames;
  if (n < 2 * period + 2) return -1.0f;
  float* e = work_;  // onset envelope, newest first, lightly smoothed, above its mean only
  float mean = 0.0f;
  for (int i = 0; i < n; ++i) {
    e[i] = onset_[0].back(i) + onset_[1].back(i) + onset_[2].back(i);
    mean += e[i];
  }
  mean /= n;
  float* s = work_ + kBeatN;
  for (int i = 0; i < n; ++i) {
    const float v = 0.25f * e[i > 0 ? i - 1 : i] + 0.5f * e[i] + 0.25f * e[i < n - 1 ? i + 1 : i] - mean;
    s[i] = v > 0.0f ? v : 0.0f;
  }
  float best = -1.0f, bestO = 0.0f;
  for (float o = 0.0f; o < period; o += 0.25f) {
    float sum = 0.0f;
    for (float p = o; p < n - 1; p += period) {
      const int i = static_cast<int>(p);
      const float f = p - i;
      sum += s[i] * (1.0f - f) + s[i + 1] * f;
    }
    if (expect >= 0.0f) {
      float dist = std::fabs(o - expect);
      if (dist > 0.5f * period) dist = period - dist;
      if (dist <= cfg::kBeatKeepFrames) sum *= cfg::kBeatKeepBonus;
    }
    if (sum > best) {
      best = sum;
      bestO = o;
    }
  }
  return best > 0.0f ? bestO : -1.0f;
}

// Talking: among clearly pitched frames, how often the pitch slides (0.15..1.5 semitones
// per 32 ms), and how long the pitched stretches last. Singing holds its notes.
void MusicDetector::speechStats(int L) {
  const float activeDb = floorDb_ + cfg::kMusicActiveAboveDb;
  int voicedN = 0, pairs = 0, glides = 0, runs = 0, runFrames = 0, cur = 0;
  bool prev = false;
  float prevF0 = 0.0f;
  for (int i = L - 1; i >= 0; --i) {  // oldest → newest
    const bool v = clarity_.back(i) > cfg::kMusicVoicedAcf && level_.back(i) > activeDb;
    const float f = f0_.back(i);
    if (v) {
      ++voicedN;
      ++cur;
      if (prev && prevF0 > 0.0f && f > 0.0f) {
        ++pairs;
        const float st = std::fabs(std::log2(f / prevF0)) * 12.0f;
        if (st > cfg::kMusicGlideMin && st < cfg::kMusicGlideMax) ++glides;
      }
    } else if (cur > 0) {
      ++runs;
      runFrames += cur;
      cur = 0;
    }
    prev = v;
    prevF0 = f;
  }
  if (cur > 0) {
    ++runs;
    runFrames += cur;
  }
  feat_.voiced = static_cast<float>(voicedN) / L;
  feat_.glide = pairs >= 5 ? static_cast<float>(glides) / pairs : 0.0f;
  feat_.voicedRun = runs > 0 ? static_cast<float>(runFrames) / runs : 0.0f;
  feat_.speech = feat_.glide >= cfg::kMusicSpeechGlide && feat_.voicedRun <= cfg::kMusicSpeechMaxRun &&
                 feat_.voiced >= cfg::kMusicSpeechMinVoiced;
}

// ---------------------------------------------------------------- evaluation --
void MusicDetector::evaluate(uint32_t now, Event* out, int maxOut, int& count) {
  float dtS = lastEvalAt_ != 0 ? elapsed(now, lastEvalAt_) / 1000.0f : 0.5f;
  if (dtS > cfg::kMusicMaxEvalStepS) dtS = cfg::kMusicMaxEvalStepS;
  lastEvalAt_ = now;

  updateFloor(dtS);
  feat_.floorDb = floorDb_;
  if (count_ < kWinN) return;  // ~3 s of listening before any decision

  // --- loudness: now, relative to the room, and the sound's own floor
  float lv[cfg::kMusicGateFrames];
  for (int i = 0; i < cfg::kMusicGateFrames; ++i) lv[i] = level_.back(i);
  feat_.gateDb = quantile(lv, cfg::kMusicGateFrames, 0.5f);
  feat_.excessDb = feat_.gateDb - floorDb_;
  const float activeDb = floorDb_ + cfg::kMusicActiveAboveDb;
  int active = 0, activeRecent = 0;
  float tonalSum = 0.0f;
  for (int i = 0; i < kWinN; ++i)
    if (level_.back(i) > activeDb) {
      ++active;
      if (i < cfg::kMusicSustainFrames) ++activeRecent;
      tonalSum += tonal_.back(i);
    }
  feat_.sustain = static_cast<float>(activeRecent) / cfg::kMusicSustainFrames;
  feat_.tonal = active > 0 ? tonalSum / active : 0.0f;
  // ~220 ms smoothed level (7 frames): pauses in talking stay, gaps between drum hits don't
  float* sm = work_;
  constexpr int kDipN = cfg::kMusicSustainFrames;  // 2 s: quick to start, still sees talking pauses
  for (int i = 0; i < kDipN; ++i) {
    float p = 0.0f;
    for (int j = 0; j < 7; ++j) p += std::pow(10.0f, level_.back(i + j) * 0.1f);
    sm[i] = toDb(p / 7.0f);
  }
  const float p10 = quantile(sm, kDipN, 0.10f);  // (sorted now)
  feat_.bedDb = sm[static_cast<int>(0.20f * (kDipN - 1) + 0.5f)];
  feat_.dipDb = sm[static_cast<int>(0.50f * (kDipN - 1) + 0.5f)] - p10;

  // --- treble share (dB) over the active frames, note changes, band likeness
  {
    float h = 0.0f, a = 0.0f;
    for (int i = 0; i < kWinN; ++i)
      if (level_.back(i) > activeDb) {
        h += hf_.back(i);
        a += all_.back(i);
      }
    feat_.hfDb = a > 1e-12f ? toDb(h / a) : -60.0f;
    float ag = 0.0f, bi = 0.0f;
    int an = 0;
    for (int i = 0; i < kWinN; ++i)
      if (level_.back(i) > activeDb) {
        if (tonal_.back(i) > 0.05f) {
          ag += age_.back(i);
          ++an;
        }
        bi += births_.back(i);
      }
    feat_.noteAge = an > 0 ? ag / an : 0.0f;
    float tc = 0.0f, ts = 0.0f, te = 0.0f, qc = 0.0f, qs = 0.0f;
    const int tn = count_ < kBeatN ? count_ : kBeatN;  // 6 s: a key stays, a siren sweeps through
    for (int i = 0; i < tn; ++i) {
      tc += tuneC_.back(i);
      ts += tuneS_.back(i);
      te += tuneE_.back(i);
      qc += tuneC2_.back(i);
      qs += tuneS2_.back(i);
    }
    const float r12 = te > 1e-20f ? std::sqrt(tc * tc + ts * ts) / te : 0.0f;
    const float r24 = te > 1e-20f ? std::sqrt(qc * qc + qs * qs) / te : 0.0f;
    feat_.inTune = r12 > r24 ? r12 : r24;
    feat_.noteBirths = bi / (kWinN / kFps);
    changeRing_[changeHead_] = changeN_ > 0 ? changeAcc_ / changeN_ : -1.0f;
    changeHead_ = (changeHead_ + 1) % 6;
    changeAcc_ = 0.0f;
    changeN_ = 0;
    float cs = 0.0f;
    int cn = 0;
    for (float c : changeRing_)
      if (c >= 0.0f) {
        cs += c;
        ++cn;
      }
    feat_.noteChange = cn > 0 ? cs / cn : 0.0f;
  }

  // --- beat and talking
  const int L = count_ < kBeatN ? count_ : kBeatN;
  beat(L, feat_.periodicity, feat_.regularity, feat_.beatBands, feat_.bpm);
  speechStats(kWinN);

  // --- the two questions
  feat_.salient = feat_.excessDb >= cfg::kMusicExcessDb && feat_.gateDb >= cfg::kMusicGateMinDb + gainDb_ &&
                  feat_.bedDb >= cfg::kMusicBedMinDb + gainDb_;
  const bool byNotes = feat_.tonal >= cfg::kMusicTonalMin && feat_.dipDb <= cfg::kMusicMaxDipDb &&
                       feat_.sustain >= cfg::kMusicMinSustain && feat_.noteBirths >= cfg::kMusicMinNoteBirths &&
                       feat_.inTune >= cfg::kMusicInTuneMin && feat_.noteChange >= cfg::kMusicMinNoteChange &&
                       !feat_.speech;
  const bool drumsOnly = feat_.tonal < cfg::kMusicBeatTonalMin || feat_.noteBirths < cfg::kMusicBeatNoteBirthsMin;
  const bool byBeat = L >= cfg::kMusicBeatMinFrames && feat_.periodicity >= cfg::kMusicBeatMin &&
                      feat_.regularity >= cfg::kMusicBeatRegMin &&
                      (!drumsOnly || feat_.subdivision >= cfg::kMusicSubdivisionMin ||
                       (feat_.regularity >= cfg::kMusicDrumMachineReg && (feat_.beatBandMask & 1))) &&
                      feat_.beatBands >= cfg::kMusicBeatBandsMin &&
                      ((feat_.beatBandMask & 1) ||
                       (feat_.tonal >= cfg::kMusicBeatTonalMin && feat_.noteBirths >= cfg::kMusicBeatNoteBirthsMin)) &&
                      feat_.sustain >= cfg::kMusicBeatSustain &&
                      feat_.dipDb <= cfg::kMusicBeatMaxDipDb &&
                      (!feat_.speech || feat_.regularity >= cfg::kMusicBeatRegStrong);
  feat_.mode = byNotes ? 1 : (byBeat ? 2 : 0);
  const bool music = feat_.salient && (byNotes || byBeat);
  const bool strong = music && feat_.excessDb >= cfg::kMusicClearExcessDb &&
                      (feat_.tonal >= cfg::kMusicTonalStrong || feat_.regularity >= cfg::kMusicBeatRegStrong);

  if (!on_) {
    if (music) evidence_ += dtS * (strong ? cfg::kMusicStrongRate : 1.0f);
    else evidence_ = evidence_ > dtS ? evidence_ - dtS : 0.0f;
    if (evidence_ >= cfg::kMusicStartEvidenceS) {
      on_ = true;
      lastGoodAt_ = now;
      lastMusicAt_ = now;
      songBpm_ = foldBpm(feat_.bpm > 0.0f ? feat_.bpm : 110.0f);
      pendingCount_ = 0;
      songRefDb_ = -120.0f;
  onsetRef_ = -1.0f;
      drive_ = 0.0f;
      hype_ = false;
      hypeAcc_ = 0.0f;
      if (count < maxOut) out[count++] = makeEvent(EventType::MusicStarted, now, songBpm_);
      followTempo(now, out, maxOut, count);
    }
  } else {
    // A song has breaks: a few seconds of only the singer, a quiet bridge. Keep dancing through
    // them; stop when it is really over: quiet for 2 s, or for longer something that isn't
    // music at all (5 s of talking, 10 s of anything else).
    const bool sound = feat_.excessDb >= cfg::kMusicKeepExcessDb;
    const bool musicLike = sound && ((byNotes || byBeat) ||
                                     (!feat_.speech && (feat_.tonal >= cfg::kMusicKeepTonal ||
                                                        feat_.regularity >= cfg::kMusicKeepBeat)));
    if (musicLike) lastMusicAt_ = now;
    if (sound) lastGoodAt_ = now;  // (lastGoodAt_ = last moment anything was heard)
    const uint32_t breakLimit = feat_.speech ? cfg::kMusicTalkBreakMs : cfg::kMusicBreakMs;
    if (elapsed(now, lastGoodAt_) >= cfg::kMusicOffMs || elapsed(now, lastMusicAt_) >= breakLimit) {
      on_ = false;
      evidence_ = 0.0f;
      offAt_ = now;
      feat_.beatAtMs = 0;
      if (count < maxOut) out[count++] = makeEvent(EventType::MusicStopped, now);
    }
    if (on_) {
      tempoSent_ = false;
      followTempo(now, out, maxOut, count);
      updateHype(dtS, musicLike, out, maxOut, count);
    }
  }
  if (!on_) {
    feat_.hype = false;
    feat_.drive = 0.0f;
    feat_.sectionDb = 0.0f;
    feat_.busy = 1.0f;
  }
  feat_.songBpm = on_ ? songBpm_ : 0.0f;
  feat_.evidence = evidence_;
  feat_.score = on_ ? 1.0f : evidence_ / cfg::kMusicStartEvidenceS;
}

}  // namespace robot
