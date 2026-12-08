// =============================================================================
// SleepDiary.h — دفترچه‌ی خواب (آپدیت ۲۷)
// هر ۱۰ دقیقه و هر بار که حالتش عوض می‌شود (بیدار ← خواب‌آلود ← خواب ← بیدار) یک سطر:
// ساعت، حالت، نور، تاریکی، شب بودن، ساعت تنظیم‌شده یا نه، چند دقیقه بی‌کار، انرژی، و اگر
// بیدار است: چرا نمی‌خوابد. صبح در Monitor بزن SLEEPLOG و کل شب را ببین.
// ~۲۴ ساعت (۳۰۰ سطر × ۱۶ بایت) در PSRAM؛ با ریست پاک می‌شود.
// =============================================================================
#pragma once
#include <cstdint>

#include "Robot.h"

namespace app {

class SleepDiary {
 public:
  bool begin();                                     // false: no memory for it (it just stays off)
  void sample(uint32_t nowMs, const robot::Robot& r);  // every loop; writes when it's time
  void print() const;
  static void printWhy(uint16_t why);               // "nothing" or the reasons, on one line

 private:
  struct Entry {
    uint32_t upSec;
    uint16_t minuteOfDay;
    uint16_t why;
    uint16_t idleMin;
    uint8_t activity;
    uint8_t light;   // ×255
    uint8_t energy;  // ×100
    uint8_t flags;   // bit 0 clock set, 1 night, 2 dark, 3 light sensor, 4 music, 5 person
    uint8_t pad[2];
  };
  static constexpr int kEntries = 300;
  Entry* e_ = nullptr;
  int head_ = 0, count_ = 0;
  uint32_t lastAt_ = 0;
  int lastActivity_ = -1;
};

}  // namespace app
