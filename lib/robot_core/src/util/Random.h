#pragma once
#include <cstdint>

namespace robot {

// Small, deterministic xorshift32 PRNG (same sequence on PC and ESP32).
class Random {
 public:
  explicit Random(uint32_t seed = 0x1234567u) { setSeed(seed); }
  void setSeed(uint32_t seed) { state_ = seed ? seed : 0x1234567u; }

  uint32_t next() {
    uint32_t x = state_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state_ = x;
    return x;
  }
  float uniform01() { return (next() >> 8) * (1.0f / 16777216.0f); }
  float uniform(float lo, float hi) { return lo + (hi - lo) * uniform01(); }
  uint32_t range(uint32_t lo, uint32_t hiInclusive) {
    return lo + next() % (hiInclusive - lo + 1);
  }
  bool chance(float p) { return uniform01() < p; }

 private:
  uint32_t state_;
};

}  // namespace robot
