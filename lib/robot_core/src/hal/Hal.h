// =============================================================================
// Hal.h — رابط‌های سخت‌افزار. شبیه‌ساز (Qt) و firmware (ESP32) هر کدام
// پیاده‌سازی خودشان را دارند؛ هسته فقط همین رابط‌ها را می‌شناسد.
// =============================================================================
#pragma once
#include <cstdint>

#include "Robot.h"
#include "audio/SoundLibrary.h"

namespace robot {

class IDisplay {
 public:
  virtual ~IDisplay() = default;
  virtual void drawFrame(const uint8_t* buf, int bytes) = 0;  // SSD1306 page layout
  virtual void setContrast(uint8_t contrast) = 0;
};

class IAudioOut {
 public:
  virtual ~IAudioOut() = default;
  virtual void play(const SoundRequest& req) = 0;
};

class IHaptics {
 public:
  virtual ~IHaptics() = default;
  virtual void setDuty(uint8_t duty) = 0;
};

// Wires a Robot to concrete hardware. Call step() every ~10 ms.
class RobotHost {
 public:
  RobotHost(Robot& robot, IDisplay& display, IAudioOut& audio, IHaptics& haptics)
      : robot_(robot), display_(display), audio_(audio), haptics_(haptics) {}

  void step(uint32_t now, uint32_t secondsOfDay);

 private:
  Robot& robot_;
  IDisplay& display_;
  IAudioOut& audio_;
  IHaptics& haptics_;
  uint32_t lastFrame_ = 0;
  bool firstFrame_ = true;
  int lastContrast_ = -1;
  int lastDuty_ = -1;
};

}  // namespace robot
