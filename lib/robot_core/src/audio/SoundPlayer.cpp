#include "audio/SoundPlayer.h"

#include <cmath>

#include "audio/SongClip.h"
#include "util/MathUtil.h"

namespace robot {

namespace {
// Smooths a jump of a naive wave at phase 0 (t = phase, dt = phase step per sample).
float polyBlep(float t, float dt) {
  if (dt <= 0.0f) return 0.0f;
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1.0f;
  }
  if (t > 1.0f - dt) {
    t = (t - 1.0f) / dt;
    return t * t + t + t + 1.0f;
  }
  return 0.0f;
}
}  // namespace

void SoundPlayer::start(SoundId id, float pitch, float volume) {
  clip_ = false;
  if (id == SoundId::Song) {  // a recording: always at its own speed (no random pitch)
    if (kSongClipSamples == 0 || rate_ == 0) {
      playing_ = false;
      return;
    }
    clip_ = true;
    clipPos_ = 0;
    clipStep_ = static_cast<uint32_t>((static_cast<uint64_t>(kSongClipRate) << 16) / rate_);
    volume_ = clampf(volume, 0.0f, 1.0f);
    playing_ = true;
    return;
  }
  const SoundSpec& s = soundSpec(id);
  if (s.count == 0) {
    playing_ = false;
    return;
  }
  spec_ = &s;
  pitch_ = pitch;
  volume_ = clampf(volume, 0.0f, 1.0f);
  seg_ = 0;
  phase_ = 0.0f;
  vibPhase_ = 0.0f;
  playing_ = true;
  beginSegment();
}

void SoundPlayer::beginSegment() {
  segPos_ = 0;
  segLen_ = static_cast<uint32_t>(spec_->segs[seg_].ms) * rate_ / 1000u;
  if (segLen_ == 0) segLen_ = 1;
}

size_t SoundPlayer::render(int16_t* out, size_t n) {
  size_t real = 0;
  if (clip_) {
    // Same loudness rule as the synth: peaks at 0.6 of full scale × volume.
    const float g = volume_ * 0.6f;
    for (size_t i = 0; i < n; ++i) {
      const uint32_t k = clipPos_ >> 16;
      if (!playing_ || k >= kSongClipSamples) {
        playing_ = false;
        out[i] = 0;
        continue;
      }
      out[i] = static_cast<int16_t>(clampf(kSongClip[k] * g, -32767.0f, 32767.0f));
      clipPos_ += clipStep_;
      ++real;
    }
    return real;
  }
  const float attack = 0.005f * rate_;   // 5 ms
  const float release = 0.010f * rate_;  // 10 ms
  for (size_t i = 0; i < n; ++i) {
    if (!playing_) {
      out[i] = 0;
      continue;
    }
    const ToneSeg& t = spec_->segs[seg_];
    float sample = 0.0f;
    if (t.wave != Wave::Silence) {
      const float u = static_cast<float>(segPos_) / segLen_;
      float f = lerpf(t.f0, t.f1, u) * pitch_;
      if (t.vibDepth > 0.0f) {
        vibPhase_ += 2.0f * kPi * t.vibHz / rate_;
        if (vibPhase_ > 2.0f * kPi) vibPhase_ -= 2.0f * kPi;
        f += std::sin(vibPhase_) * t.vibDepth * pitch_;
      }
      phase_ += f / rate_;
      phase_ -= std::floor(phase_);
      switch (t.wave) {
        case Wave::Sine: sample = std::sin(2.0f * kPi * phase_); break;
        case Wave::Triangle: sample = 4.0f * std::fabs(phase_ - 0.5f) - 1.0f; break;
        case Wave::Square: {
          // band-limited (polyBLEP) square: the same tone without the hiss of aliasing
          const float dt = f / rate_;
          sample = phase_ < 0.5f ? 1.0f : -1.0f;
          sample += polyBlep(phase_, dt);
          float p2 = phase_ + 0.5f;
          if (p2 >= 1.0f) p2 -= 1.0f;
          sample -= polyBlep(p2, dt);
          break;
        }
        default: break;
      }
      float env = 1.0f;
      if (segPos_ < attack) env = segPos_ / attack;
      const float remain = static_cast<float>(segLen_ - segPos_);
      if (remain < release) env = env < remain / release ? env : remain / release;
      sample *= env * t.amp;
    }
    out[i] = static_cast<int16_t>(clampf(sample * volume_ * 0.6f, -1.0f, 1.0f) * 32767.0f);
    ++real;
    if (++segPos_ >= segLen_) {
      if (++seg_ >= spec_->count) playing_ = false;
      else beginSegment();
    }
  }
  return real;
}

}  // namespace robot
