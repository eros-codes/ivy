// =============================================================================
// SignalSynth.h — سیگنال‌های مصنوعی برای تست و شبیه‌ساز
// موسیقی (ضرب + هارمونی)، شبه‌گفتار، نویز، و صحنه‌ی دوربین با یک «آدم»
// =============================================================================
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace synth {

constexpr float kPi = 3.14159265358979f;

class Rng {
 public:
  explicit Rng(uint32_t s = 1) : s_(s ? s : 1) {}
  uint32_t next() { s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5; return s_; }
  float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }
  float sym() { return uni() * 2.0f - 1.0f; }
  float range(float a, float b) { return a + (b - a) * uni(); }
 private:
  uint32_t s_;
};

inline int16_t toPcm(float v) {
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  return static_cast<int16_t>(v * 32767.0f);
}

// Simple 4/4 groove: kick on beats, hi-hat on eighths, sustained chord.
// setKickEvery(2): kick only on every other beat (a calm, half-time part of the same song).
class MusicSynth {
 public:
  explicit MusicSynth(float bpm = 120.0f, float gain = 0.5f, uint32_t seed = 7, float rate = 16000.0f)
      : bpm_(bpm), gain_(gain), rate_(rate), rng_(seed) {}
  void setKickEvery(int k) { kickEvery_ = k > 0 ? k : 1; }
  void render(int16_t* out, size_t n) {
    const float beat = 60.0f / bpm_;
    for (size_t i = 0; i < n; ++i, ++pos_) {
      const float t = pos_ / rate_;
      const float tb = std::fmod(t, beat);
      const float te = std::fmod(t, beat * 0.5f);
      const bool kickBeat = static_cast<int64_t>(t / beat) % kickEvery_ == 0;
      float v = 0.0f;
      // kick
      if (tb < 0.15f && kickBeat) {
        const float f = 60.0f - 20.0f * tb / 0.15f;
        kickPh_ += f / rate_;
        v += 0.9f * std::sin(2.0f * kPi * kickPh_) * std::exp(-tb * 25.0f);
      }
      // hi-hat
      if (te < 0.03f) v += 0.25f * rng_.sym() * std::exp(-te * 120.0f);
      // chord with slow tremolo
      const float trem = 0.8f + 0.2f * std::sin(2.0f * kPi * 0.3f * t);
      v += 0.12f * trem * (std::sin(2.0f * kPi * 220.0f * t) + std::sin(2.0f * kPi * 277.2f * t) +
                           std::sin(2.0f * kPi * 329.6f * t));
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  float bpm_, gain_, rate_;
  Rng rng_;
  uint64_t pos_ = 0;
  float kickPh_ = 0.0f;
  int kickEvery_ = 1;
};

// Speech-like: voiced syllables (3–6 Hz), words, and pauses with random timing.
class SpeechSynth {
 public:
  explicit SpeechSynth(float gain = 0.5f, uint32_t seed = 11, float rate = 16000.0f)
      : gain_(gain), rate_(rate), rng_(seed) { nextSegment(); }
  void render(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
      float v = 0.0f;
      if (voiced_) {
        const float u = static_cast<float>(segPos_) / segLen_;
        const float env = std::sin(kPi * u);
        f0Ph_ += (f0_ * (1.0f + 0.1f * std::sin(2.0f * kPi * u))) / rate_;
        f0Ph_ -= std::floor(f0Ph_);
        for (int h = 1; h <= 12; ++h) v += std::sin(2.0f * kPi * h * f0Ph_) / (h * 1.2f);
        v *= 0.25f * env * amp_;
        v += 0.02f * rng_.sym() * env;
      }
      out[i] = toPcm(v * gain_);
      if (++segPos_ >= segLen_) nextSegment();
    }
  }
 private:
  void nextSegment() {
    segPos_ = 0;
    if (voiced_) {
      voiced_ = false;
      const bool wordEnd = --syllablesLeft_ <= 0;
      segLen_ = static_cast<uint32_t>(rate_ * (wordEnd ? rng_.range(0.25f, 0.7f) : rng_.range(0.03f, 0.1f)));
    } else {
      if (syllablesLeft_ <= 0) syllablesLeft_ = 2 + static_cast<int>(rng_.uni() * 3.0f);
      voiced_ = true;
      segLen_ = static_cast<uint32_t>(rate_ * rng_.range(0.11f, 0.26f));
      f0_ = rng_.range(110.0f, 210.0f);
      amp_ = rng_.range(0.6f, 1.0f);
    }
    if (segLen_ == 0) segLen_ = 1;
  }
  float gain_, rate_;
  Rng rng_;
  bool voiced_ = false;
  int syllablesLeft_ = 0;
  uint32_t segPos_ = 0, segLen_ = 1;
  float f0_ = 150.0f, f0Ph_ = 0.0f, amp_ = 1.0f;
};

class NoiseSynth {
 public:
  explicit NoiseSynth(float gain = 0.1f, uint32_t seed = 5) : gain_(gain), rng_(seed) {}
  void render(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) out[i] = toPcm(rng_.sym() * gain_);
  }
 private:
  float gain_;
  Rng rng_;
};

// Electrical / monitor interference as seen on the real robot: a steady hiss + hum at a
// constant level, with a faint regular "tick" (a refresh-rate artefact). Loud, continuous
// and slightly periodic — but with none of the ups and downs of real music.
class InterferenceSynth {
 public:
  explicit InterferenceSynth(float gain = 0.2f, float tickHz = 2.63f, float tickDepth = 0.25f, uint32_t seed = 9,
                             float rate = 16000.0f)
      : gain_(gain), tickHz_(tickHz), depth_(tickDepth), rate_(rate), rng_(seed) {}
  void render(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i, ++pos_) {
      const float t = pos_ / rate_;
      const float ph = std::fmod(t * tickHz_, 1.0f);
      const float tick = ph < 0.08f ? depth_ : 0.0f;
      float v = (0.8f + tick) * rng_.sym() + 0.3f * std::sin(2.0f * kPi * 100.0f * t);
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  float gain_, tickHz_, depth_, rate_;
  Rng rng_;
  uint64_t pos_ = 0;
};

// Music played from a phone speaker: no bass (the kick is gone), dense and compressed —
// chords and a melody changing every beat, soft hats and snare. Weak rhythm, small level
// swings, but the notes keep changing.
class PhoneMusicSynth {
 public:
  explicit PhoneMusicSynth(float bpm = 98.0f, float gain = 0.3f, uint32_t seed = 21, float rate = 16000.0f)
      : bpm_(bpm), gain_(gain), rate_(rate), rng_(seed) {}
  void setGain(float g) { gain_ = g; }
  void render(int16_t* out, size_t n) {
    static const float kChords[4][3] = {{523.3f, 659.3f, 784.0f},   // C
                                        {440.0f, 523.3f, 659.3f},   // Am
                                        {349.2f, 440.0f, 523.3f},   // F
                                        {392.0f, 493.9f, 587.3f}};  // G
    static const float kMelody[8] = {1046.5f, 987.8f, 880.0f, 784.0f, 880.0f, 1046.5f, 1174.7f, 987.8f};
    const float beat = 60.0f / bpm_;
    for (size_t i = 0; i < n; ++i, ++pos_) {
      const float t = pos_ / rate_;
      const int b = static_cast<int>(t / beat);
      const float tb = t - b * beat;
      const float* ch = kChords[(b / 4) % 4];
      float v = 0.0f;
      for (int k = 0; k < 3; ++k) v += 0.16f * std::sin(2.0f * kPi * ch[k] * t);
      const float mf = kMelody[(b * 3 + (b / 8)) % 8];
      const float menv = 0.3f + 0.7f * std::exp(-tb * 8.0f);
      v += 0.30f * menv * (std::sin(2.0f * kPi * mf * t) + 0.3f * std::sin(4.0f * kPi * mf * t));
      const float te = std::fmod(t, beat * 0.5f);
      if (te < 0.03f) v += 0.25f * rng_.sym() * std::exp(-te * 120.0f);           // hats
      if ((b % 2) == 1 && tb < 0.08f) v += 0.35f * rng_.sym() * std::exp(-tb * 40.0f);  // snare
      v = std::tanh(1.6f * v);  // the phone's loudness compressor
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  float bpm_, gain_, rate_;
  Rng rng_;
  uint64_t pos_ = 0;
};

// A metronome app: a short high click on every beat.
class ClickSynth {
 public:
  explicit ClickSynth(float bpm = 120.0f, float gain = 0.3f, uint32_t seed = 41, float rate = 16000.0f)
      : bpm_(bpm), gain_(gain), rate_(rate), rng_(seed) {}
  void render(int16_t* out, size_t n) {
    const float beat = 60.0f / bpm_;
    for (size_t i = 0; i < n; ++i, ++pos_) {
      const float t = pos_ / rate_;
      const float tb = std::fmod(t, beat);
      float v = 0.0f;
      // a woodblock-like click through a phone speaker: a broadband tick + a short tone
      if (tb < 0.05f) v = (0.6f * rng_.sym() + 0.7f * std::sin(2.0f * kPi * 1500.0f * t)) * std::exp(-tb * 90.0f);
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  float bpm_, gain_, rate_;
  Rng rng_;
  uint64_t pos_ = 0;
};

// A fist on the table: a short broadband thump.
class BangSynth {
 public:
  explicit BangSynth(float gain = 0.9f, uint32_t seed = 33, float rate = 16000.0f) : gain_(gain), rate_(rate), rng_(seed) {}
  void hit() { pos_ = 0; }
  void render(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i, ++pos_) {
      const float t = pos_ / rate_;
      float v = 0.0f;
      // the hit itself, then the table (and the robot standing on it) ringing for a while
      if (t < 0.6f) v = 0.8f * rng_.sym() * std::exp(-t * 40.0f) + 0.9f * std::sin(2.0f * kPi * 180.0f * t) * std::exp(-t * 4.5f);
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  float gain_, rate_;
  Rng rng_;
  uint64_t pos_ = 1u << 30;
};

// A creaking bed / door / chair: bursts of a rough tone whose pitch slides somewhere new every
// time (stick-slip), at random moments. Tonal and loud, but on no musical grid and no beat.
class CreakSynth {
 public:
  explicit CreakSynth(float gain = 0.4f, uint32_t seed = 61, float rate = 16000.0f) : gain_(gain), rate_(rate), rng_(seed) {
    next();
  }
  void render(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i, ++pos_) {
      float v = 0.0f;
      if (pos_ < len_) {
        const float u = static_cast<float>(pos_) / len_;
        const float f = f0_ * std::pow(f1_ / f0_, u);
        ph_ += f / rate_;
        ph_ -= std::floor(ph_);
        const float env = std::sin(kPi * u);
        for (int h = 1; h <= 6; ++h) v += std::sin(2.0f * kPi * h * ph_) / h;
        v = (0.5f * v + 0.3f * rng_.sym()) * env;
      } else if (pos_ >= len_ + gap_) {
        next();
      }
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  void next() {
    pos_ = 0;
    len_ = static_cast<uint32_t>(rate_ * rng_.range(0.15f, 0.9f));
    gap_ = static_cast<uint32_t>(rate_ * rng_.range(0.05f, 1.2f));
    f0_ = rng_.range(180.0f, 900.0f);
    f1_ = f0_ * rng_.range(0.6f, 1.6f);
  }
  float gain_, rate_;
  Rng rng_;
  uint32_t pos_ = 0, len_ = 1, gap_ = 1;
  float f0_ = 300.0f, f1_ = 300.0f, ph_ = 0.0f;
};

// Somebody walking around: a soft thump every ~0.55 s (a little irregular), nothing in between.
class StepsSynth {
 public:
  explicit StepsSynth(float gain = 0.5f, float stepS = 0.55f, uint32_t seed = 71, float rate = 16000.0f)
      : gain_(gain), step_(stepS), rate_(rate), rng_(seed) {}
  void render(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i, ++pos_) {
      if (pos_ >= next_) {
        pos_ = 0;
        next_ = static_cast<uint32_t>(rate_ * step_ * rng_.range(0.9f, 1.1f));
        amp_ = rng_.range(0.6f, 1.0f);
      }
      const float t = pos_ / rate_;
      float v = 0.0f;
      if (t < 0.12f) v = amp_ * (0.7f * std::sin(2.0f * kPi * 70.0f * t) + 0.3f * rng_.sym()) * std::exp(-t * 35.0f);
      out[i] = toPcm(v * gain_);
    }
  }
 private:
  float gain_, step_, rate_;
  Rng rng_;
  uint32_t pos_ = 0, next_ = 0;
  float amp_ = 1.0f;
};

// Music heard through a wall: only the low end, and quiet. (One-pole low-pass, twice.)
template <typename Src>
class ThroughWall {
 public:
  ThroughWall(Src& src, float gain, float cutoffHz = 500.0f, float rate = 16000.0f) : src_(src), gain_(gain) {
    a_ = std::exp(-2.0f * kPi * cutoffHz / rate);
  }
  void render(int16_t* out, size_t n) {
    src_.render(out, n);
    for (size_t i = 0; i < n; ++i) {
      y1_ = (1.0f - a_) * out[i] + a_ * y1_;
      y2_ = (1.0f - a_) * y1_ + a_ * y2_;
      const float v = y2_ * gain_;
      out[i] = static_cast<int16_t>(v > 32767.0f ? 32767.0f : (v < -32768.0f ? -32768.0f : v));
    }
  }
 private:
  Src& src_;
  float gain_, a_ = 0.0f, y1_ = 0.0f, y2_ = 0.0f;
};

// Adds several sources (saturating, like the ADC does).
inline void mixInto(int16_t* acc, const int16_t* add, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    const int v = acc[i] + add[i];
    acc[i] = static_cast<int16_t>(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
  }
}

// 160x120 grayscale desk scene with an optional "person" blob.
class SceneSynth {
 public:
  static constexpr int W = 160, H = 120;
  explicit SceneSynth(uint32_t seed = 3) : rng_(seed) {
    Rng tex(seed * 31 + 1);
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        float v = 90.0f + 50.0f * x / W + 25.0f * std::sin(y * 0.15f) + 20.0f * tex.sym();
        if (y > 85) v = 60.0f + 10.0f * tex.sym();  // desk edge
        base_[y * W + x] = v;
      }
  }
  // personX/personY: centre in pixels; light: 0.2 .. 1.5 multiplier.
  // camX/camY: the camera has moved by this many pixels (the room and the person slide the
  // other way in the picture); halfLight: brightness factor of the right half (a lamp).
  void render(uint8_t* out, bool person, float personX, float personY, float light, float noise = 3.0f,
              float camX = 0.0f, float camY = 0.0f, float halfLight = 1.0f) {
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        float v = (camX == 0.0f && camY == 0.0f) ? base_[y * W + x] : sampleBase(x + camX, y + camY);
        if (person) {
          const float dx = (x + camX - personX) / 11.0f, dy = (y + camY - (personY - 22.0f)) / 13.0f;
          const bool headIn = dx * dx + dy * dy <= 1.0f;
          const bool bodyIn = std::fabs(x + camX - personX) < 22.0f && y + camY > personY - 10.0f && y + camY < personY + 45.0f;
          if (headIn) v = 170.0f;
          else if (bodyIn) v = 35.0f;
        }
        if (halfLight != 1.0f) v *= 1.0f + (halfLight - 1.0f) * std::fmin(1.0f, std::fmax(0.0f, (x - 70.0f) / 20.0f));
        v = v * light + noise * rng_.sym();
        out[y * W + x] = static_cast<uint8_t>(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v));
      }
  }
 private:
  float sampleBase(float x, float y) const {
    x = std::fmin(std::fmax(x, 0.0f), W - 1.001f);
    y = std::fmin(std::fmax(y, 0.0f), H - 1.001f);
    const int ix = static_cast<int>(x), iy = static_cast<int>(y);
    const float fx = x - ix, fy = y - iy;
    const float* p = base_ + iy * W + ix;
    return (p[0] * (1 - fx) + p[1] * fx) * (1 - fy) + (p[W] * (1 - fx) + p[W + 1] * fx) * fy;
  }
  float base_[W * H];
  Rng rng_;
};

}  // namespace synth
