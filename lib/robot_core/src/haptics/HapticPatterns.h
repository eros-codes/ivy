// =============================================================================
// HapticPatterns.h — الگوهای لرزش موتور سکه‌ای (PWM duty 0..255)
// شامل kick: موتور سکه‌ای با duty کم از سکون راه نمی‌افتد.
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class HapticId : uint8_t { None, Tick, Purr, PurrSoft, DoubleBuzz, Wake, Excite, Count };

struct HapticStep {
  uint8_t duty;
  uint16_t ms;
};

const char* hapticName(HapticId id);

class HapticPlayer {
 public:
  void start(HapticId id, uint32_t now);
  void stop() { active_ = false; duty_ = 0; }
  // Call often (≥ every 10–20 ms). Returns the duty to apply right now.
  uint8_t update(uint32_t now);
  bool active() const { return active_; }
  uint8_t duty() const { return duty_; }
  uint32_t lastActiveAt() const { return lastActiveAt_; }

 private:
  const HapticStep* steps_ = nullptr;
  uint8_t count_ = 0;
  uint8_t index_ = 0;
  uint32_t stepStart_ = 0;
  bool active_ = false;
  uint8_t duty_ = 0;
  uint8_t prevStepDuty_ = 0;
  uint32_t lastActiveAt_ = 0;
};

}  // namespace robot
