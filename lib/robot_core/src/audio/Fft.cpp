#include "audio/Fft.h"

#include <cmath>

#include "util/MathUtil.h"

namespace robot {

bool Fft::init(int n) {
  if (n <= 1 || n > kMaxN || (n & (n - 1)) != 0) return false;
  n_ = n;
  bits_ = 0;
  while ((1 << bits_) < n) ++bits_;
  for (int i = 0; i < n / 2; ++i) {
    cos_[i] = std::cos(2.0f * kPi * i / n);
    sin_[i] = -std::sin(2.0f * kPi * i / n);
  }
  return true;
}

void Fft::forward(float* re, float* im) const {
  const int n = n_;
  // Bit-reversal permutation.
  for (int i = 1, j = 0; i < n; ++i) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const int half = len >> 1;
    const int step = n / len;
    for (int i = 0; i < n; i += len) {
      for (int k = 0; k < half; ++k) {
        const float wr = cos_[k * step];
        const float wi = sin_[k * step];
        const int a = i + k, b = i + k + half;
        const float xr = re[b] * wr - im[b] * wi;
        const float xi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - xr;
        im[b] = im[a] - xi;
        re[a] += xr;
        im[a] += xi;
      }
    }
  }
}

}  // namespace robot
