// =============================================================================
// BlowDetector.h — «فوت» روی میکروفون (شمع‌های کیک تولد، آپدیت ۳۸)
//
// فوت = صدای بلند (خیلی بالاتر از صدای همیشگی اتاق) که حداقل ۰٫۳ ثانیه یکسره ادامه دارد
// و «نوت» ندارد (نویز است، نه صدای آدم یا آواز: تکرار شونده نیست). حرف زدن هر هجا قطع
// می‌شود و صدای «آآآ» یا آواز تکرارشونده است، پس هیچ‌کدام فوت حساب نمی‌شوند.
// فقط وقتی کیک منتظر فوت است روشن است (armed)، که بقیه‌ی وقت کاری نکند.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

namespace robot {

struct BlowDebug {
  float db = -99.0f;     // this block (dBFS)
  float floorDb = -99.0f;
  float voicing = 0.0f;  // 0 noise .. 1 a clear note
  uint32_t runMs = 0;    // loud and steady this long so far
};

class BlowDetector {
 public:
  explicit BlowDetector(uint32_t sampleRate = 16000) : rate_(sampleRate) {}
  void reset();
  // 16-bit mono samples, any chunk size. true = a blow just finished counting (once per blow).
  // armed = false: it only keeps learning how loud the room usually is (cheap), so a blow that
  // starts the very moment the candles begin to wait still stands out. Don't feed it the
  // robot's own sounds (the song): skip those samples.
  bool push(const int16_t* pcm, size_t n, uint32_t now, bool armed = true);
  const BlowDebug& debug() const { return dbg_; }
  // Update 51: the automatic microphone gain (dB, <= 0); the absolute minimum follows it.
  void setInputGainDb(float db) { gainDb_ = db > 0.0f ? 0.0f : db; }

 private:
  static constexpr int kBlock = 256;  // 16 ms at 16 kHz
  bool block(uint32_t now, bool armed);

  uint32_t rate_;
  int16_t buf_[kBlock] = {};
  float hist_[2 * kBlock] = {};  // the last two blocks, pre-emphasised (for the note test)
  float cum_[2 * kBlock + 1] = {};  // running energy (a member, not 2 KB on a small task stack)
  int histBlocks_ = 0;
  float lastSample_ = 0.0f;
  int fill_ = 0;
  bool haveFloor_ = false;
  float floor_ = -60.0f;
  uint32_t runMs_ = 0;
  float voicingSum_ = 0.0f;
  int voicingN_ = 0;
  bool fired_ = false;        // this blow already counted
  uint32_t lastFireAt_ = 0;
  bool everFired_ = false;
  BlowDebug dbg_;
  float gainDb_ = 0.0f;
};

}  // namespace robot
