#include "drivers/Vibration.h"

#include <Arduino.h>
#include <driver/gpio.h>

#include "config/FirmwareConfig.h"

namespace drv {

bool Vibration::begin(int pin) {
  pin_ = pin;
  if (pin_ < 0) return false;
  // Channel 0 → LEDC timer 0. Speaker: channel 2 (timer 1). Camera: timer 3 / channel 7.
  if (!ledcAttachChannel(static_cast<uint8_t>(pin_), fw::kMotorPwmHz, fw::kMotorPwmBits, 0)) {
    pin_ = -1;
    return false;
  }
  ledcWrite(static_cast<uint8_t>(pin_), 0);
  gpio_hold_dis(static_cast<gpio_num_t>(pin_));  // held LOW through a battery deep sleep (update 36)
  return true;
}

void Vibration::setDuty(uint8_t d) {
  duty_ = d;
  if (pin_ >= 0) ledcWrite(static_cast<uint8_t>(pin_), d);
}

}  // namespace drv
