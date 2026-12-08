// =============================================================================
// BatteryMonitor.h — ولتاژ باتری Li-Po و وضعیت عادی / ضعیف / بحرانی
// =============================================================================
#pragma once
#include <cstdint>

#include "events/Event.h"

namespace robot {

enum class BatteryState : uint8_t { Unknown, Ok, Low, Critical };

class BatteryMonitor {
 public:
  // volts <= 0 means "not measured". Returns true and fills ev on a state change.
  bool update(float volts, uint32_t now, Event& ev);
  BatteryState state() const { return state_; }
  float volts() const { return volts_; }
  // Update 47: the battery bar on the screen (0..4, -1 = not measured) and whether it's charging
  // (from the voltage: plugging the charger in lifts it ~0.1 V at once, unplugging drops it).
  int bars() const { return bars_; }
  bool charging() const { return charging_; }

 private:
  bool init_ = false;
  float volts_ = 0.0f;
  uint32_t last_ = 0;
  BatteryState state_ = BatteryState::Unknown;
  int bars_ = -1;
  float fast_ = 0.0f, slow_ = 0.0f;  // seconds / a minute and a half: the jump between them = charger in/out
  bool charging_ = false;
  uint32_t jumpSince_ = 0;
};

const char* batteryStateName(BatteryState s);

}  // namespace robot
