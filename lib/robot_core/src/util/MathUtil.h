#pragma once
#include <cmath>
#include <cstdint>

namespace robot {

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Exponential smoothing towards target with time constant tau.
inline float approach(float current, float target, float dtMs, float tauMs) {
  if (tauMs <= 0.0f) return target;
  const float k = 1.0f - std::exp(-dtMs / tauMs);
  return current + (target - current) * k;
}

// Multiplier after dt for a given half-life (seconds).
inline float halfLifeFactor(float dtMs, float halfLifeS) {
  return std::pow(0.5f, (dtMs / 1000.0f) / halfLifeS);
}

// Unsigned elapsed time that survives uint32 wrap-around.
inline uint32_t elapsed(uint32_t now, uint32_t since) { return now - since; }

constexpr float kPi = 3.14159265358979f;

}  // namespace robot
