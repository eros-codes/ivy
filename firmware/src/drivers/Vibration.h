// Coin vibration motor through a 2N3904 (1k on the base, 1N4148 across the motor), 20 kHz PWM.
#pragma once
#include <cstdint>

namespace drv {

class Vibration {
 public:
  bool begin(int pin);  // false when pin < 0 or the PWM channel can't be attached
  void setDuty(uint8_t duty);
  uint8_t duty() const { return duty_; }

 private:
  int pin_ = -1;
  uint8_t duty_ = 0;
};

}  // namespace drv
