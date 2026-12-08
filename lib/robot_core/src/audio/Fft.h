// =============================================================================
// Fft.h — FFT ساده‌ی radix-2 (قابل حمل؛ روی ESP32 می‌شود با ESP-DSP عوضش کرد)
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

class Fft {
 public:
  static constexpr int kMaxN = 1024;
  bool init(int n);  // n must be a power of two ≤ kMaxN
  // In-place complex FFT. re/im must have n elements.
  void forward(float* re, float* im) const;
  int size() const { return n_; }

 private:
  int n_ = 0;
  int bits_ = 0;
  float cos_[kMaxN / 2];
  float sin_[kMaxN / 2];
};

}  // namespace robot
