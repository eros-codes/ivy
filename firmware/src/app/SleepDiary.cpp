#include "app/SleepDiary.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "app/Console.h"

namespace app {

namespace {
constexpr uint32_t kEveryMs = 10UL * 60UL * 1000UL;
}  // namespace

bool SleepDiary::begin() {
  e_ = static_cast<Entry*>(heap_caps_calloc(kEntries, sizeof(Entry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  return e_ != nullptr;
}

void SleepDiary::sample(uint32_t nowMs, const robot::Robot& r) {
  if (!e_) return;
  const int act = static_cast<int>(r.activity());
  if (act == lastActivity_ && count_ > 0 && nowMs - lastAt_ < kEveryMs) return;
  const robot::RobotStatus s = r.status();
  lastActivity_ = act;
  lastAt_ = nowMs;
  Entry& x = e_[head_];
  x.upSec = nowMs / 1000u;
  x.minuteOfDay = static_cast<uint16_t>(s.hour * 60 + s.minute);
  x.why = s.whyAwake;
  const uint32_t idleMin = s.idleMs / 60000u;
  x.idleMin = static_cast<uint16_t>(idleMin > 65535u ? 65535u : idleMin);
  x.activity = static_cast<uint8_t>(act);
  const float l = s.lightLevel < 0.0f ? 0.0f : (s.lightLevel > 1.0f ? 1.0f : s.lightLevel);
  x.light = static_cast<uint8_t>(l * 255.0f + 0.5f);
  const float en = s.energy < 0.0f ? 0.0f : (s.energy > 1.0f ? 1.0f : s.energy);
  x.energy = static_cast<uint8_t>(en * 100.0f + 0.5f);
  x.flags = static_cast<uint8_t>((s.clockKnown ? 1 : 0) | (s.night ? 2 : 0) | (s.dark ? 4 : 0) |
                                 (s.lightAvailable ? 8 : 0) | (s.musicOn ? 16 : 0) | (s.personPresent ? 32 : 0));
  head_ = (head_ + 1) % kEntries;
  if (count_ < kEntries) ++count_;
}

void SleepDiary::printWhy(uint16_t why) {
  if (why == 0) {
    Console.println("-");
    return;
  }
  static const char* const kNames[] = {"not-sleep-time(light on before 2:00, not tired)", "used-recently", "someone-around",
                                       "timer", "music", "meal/bath", "just-woken"};
  bool first = true;
  for (int i = 0; i < 7; ++i)
    if (why & (1u << i)) {
      Console.printf("%s%s", first ? "" : ", ", kNames[i]);
      first = false;
    }
  Console.println("");
}

void SleepDiary::print() const {
  if (!e_ || count_ == 0) {
    Console.println("sleep log: empty (it starts at power-up)");
    return;
  }
  Console.println("sleep log (oldest first; time = the robot's clock, * = clock NOT set):");
  Console.println(" time   uptime  state        light dark night idle  energy  music person  awake because");
  const int start = (head_ - count_ + kEntries) % kEntries;
  for (int k = 0; k < count_; ++k) {
    const Entry& x = e_[(start + k) % kEntries];
    Console.printf("%02u:%02u%s %3luh%02lum  %-12s %.2f  %d    %d    %3um  %.2f    %d     %d      ",
                   x.minuteOfDay / 60u, x.minuteOfDay % 60u, (x.flags & 1) ? " " : "*",
                   static_cast<unsigned long>(x.upSec / 3600u), static_cast<unsigned long>((x.upSec / 60u) % 60u),
                   robot::activityName(static_cast<robot::Activity>(x.activity)),
                   (x.flags & 8) ? x.light / 255.0f : -1.0f, (x.flags & 4) ? 1 : 0, (x.flags & 2) ? 1 : 0,
                   static_cast<unsigned>(x.idleMin), x.energy / 100.0f, (x.flags & 16) ? 1 : 0, (x.flags & 32) ? 1 : 0);
    printWhy(x.why);
  }
}

}  // namespace app
