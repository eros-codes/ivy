// =============================================================================
// PowerHints.h — هسته می‌گوید «چه چیزی لازم است»؛ پلتفرم (ESP32) اجرا می‌کند
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

struct PowerHints {
  bool cameraOn = true;
  uint8_t cameraFps = 8;
  bool micOn = true;
  bool cpuLow = false;            // lower CPU frequency is fine
  bool lightSleep = false;        // platform may enter light sleep between frames
  uint32_t sleepWakeIntervalMs = 0;
  bool deepSleep = false;         // critical battery: save & deep sleep
  uint8_t contrast = 0xCF;
};

}  // namespace robot
