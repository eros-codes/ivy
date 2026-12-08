// =============================================================================
// SoundPlayer.h — سنتز جریانی (streaming) صداها به PCM 16 بیتی مونو
// روی ESP32 تسک خروجی صدا آن را صدا می‌زند؛ روی کامپیوتر شبیه‌ساز.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

#include "audio/SoundLibrary.h"

namespace robot {

class SoundPlayer {
 public:
  explicit SoundPlayer(uint32_t sampleRate = 16000) : rate_(sampleRate) {}

  void start(SoundId id, float pitch, float volume);
  void stop() { playing_ = false; }
  bool playing() const { return playing_; }

  // Writes n samples (zeros after the sound ends). Returns how many were real sound.
  size_t render(int16_t* out, size_t n);

 private:
  void beginSegment();

  uint32_t rate_;
  // Update 44: the recorded song (SoundId::Song) is played sample by sample, not synthesised.
  bool clip_ = false;
  uint32_t clipPos_ = 0;
  uint32_t clipStep_ = 0;  // 16.16 fixed point: clip samples per output sample
  const SoundSpec* spec_ = nullptr;
  uint8_t seg_ = 0;
  uint32_t segPos_ = 0;
  uint32_t segLen_ = 0;
  float phase_ = 0.0f;
  float vibPhase_ = 0.0f;
  float pitch_ = 1.0f;
  float volume_ = 1.0f;
  bool playing_ = false;
};

}  // namespace robot
