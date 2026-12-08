// =============================================================================
// Devices.h — پیاده‌سازی رابط‌های Hal.h روی ESP32 (همان رابط‌هایی که شبیه‌ساز دارد)
// =============================================================================
#pragma once
#include "app/Shared.h"
#include "drivers/Oled.h"
#include "drivers/Vibration.h"
#include "hal/Hal.h"

namespace app {

class EspDisplay : public robot::IDisplay {
 public:
  explicit EspDisplay(drv::Oled& oled) : oled_(oled) {}
  void drawFrame(const uint8_t* buf, int) override {
    I2cLock lock;
    oled_.flush(buf);
    ++gDisplayFrames;
  }
  void setContrast(uint8_t c) override {
    I2cLock lock;
    oled_.setContrast(c);
  }

 private:
  drv::Oled& oled_;
};

class EspAudioOut : public robot::IAudioOut {
 public:
  void play(const robot::SoundRequest& req) override { xQueueSend(gSoundQueue, &req, 0); }
};

class EspHaptics : public robot::IHaptics {
 public:
  explicit EspHaptics(drv::Vibration& motor) : motor_(motor) {}
  void setDuty(uint8_t d) override {
    wanted_ = d;
    if (!testing_) motor_.setDuty(d);
  }
  // Serial test (BUZZ): full power for a while, whatever the robot wants meanwhile.
  void testFullPower(uint32_t ms) {
    testing_ = true;
    testUntil_ = millis() + ms;
    motor_.setDuty(255);
  }
  void poll() {  // call every main tick
    if (testing_ && static_cast<int32_t>(millis() - testUntil_) >= 0) {
      testing_ = false;
      motor_.setDuty(wanted_);
    }
  }
  bool testing() const { return testing_; }

 private:
  drv::Vibration& motor_;
  uint8_t wanted_ = 0;
  bool testing_ = false;
  uint32_t testUntil_ = 0;
};

}  // namespace app
