// =============================================================================
// PowerManager.h — فرکانس CPU، light sleep شبانه (بیدار شدن با لمس سر)،
// deep sleep در باتری بحرانی
// =============================================================================
#pragma once
#include <cstdint>

#include "drivers/Oled.h"
#include "power/PowerHints.h"

namespace app {

class PowerManager {
 public:
  void begin(int headTouchPin, bool touchActiveHigh);
  void apply(const robot::PowerHints& h);  // CPU frequency
  // Returns after the timer, or a head touch when headWake (pad connected and not stuck).
  // Returns true when something arrived on the serial line (update 41: that wakes it).
  bool lightSleep(uint32_t ms, bool headWake);
  [[noreturn]] void deepSleep(drv::Oled& oled);
  // First thing in setup(): after a deep-sleep timer wake with a still critical
  // battery, go straight back to sleep.
  static void bootCheck(float batteryVolts);
  // Update 36: the pins that drive the vibration motor, the speaker transistor and the
  // amplifier's SHDN (-1 = not wired). Held LOW through deep sleep: an output pin left floating
  // there could half-open a transistor and drain the (already empty) battery. The drivers
  // release the hold again when they start (Vibration / ToneSpeaker begin()).
  static void setQuietPins(int motorPin, int speakerPin, int shdnPin);

 private:
  int headPin_ = -1;
  bool activeHigh_ = true;
  uint32_t mhz_ = 240;
  bool uartWake_ = false;
  bool gpioWake_ = false;
  static void holdQuietPinsLow();
  static int quiet_[3];
};

}  // namespace app
