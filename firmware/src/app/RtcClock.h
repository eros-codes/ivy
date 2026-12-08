// Time of day from the DS3231, interpolated with millis() between resyncs.
#pragma once
#include <cstdint>

#include "drivers/Ds3231.h"

namespace app {

class RtcClock {
 public:
  void begin(drv::Ds3231& rtc);
  uint32_t secondsOfDay(uint32_t nowMs);
  // Today as days since 2000-01-01 (update 28); 0 while the clock isn't known.
  uint16_t calendarDay(uint32_t nowMs);
  bool set(const drv::DateTime& t);
  // Update 38: the time was set by touch — same date, this hour and minute (seconds 0). If the
  // date isn't known (the clock lost its power), the date this firmware was built is taken.
  bool setTimeOfDay(int hour, int minute, uint32_t nowMs);
  // The clock can be trusted: the RTC kept its time, or it was set since (T=... or below).
  bool valid() const { return valid_; }
  // Update 27: the RTC lost its power → set it from the time this firmware was built (+ the
  // usual ~2 min of building and uploading), but only once per build: after the next power
  // loss that time would be long past, so then the clock stays "unknown" until T=...
  // Returns true if it set the clock now.
  bool setFromBuildTimeOnce();

 private:
  void resync(uint32_t nowMs);
  drv::Ds3231* rtc_ = nullptr;
  uint32_t baseSec_ = 12 * 3600;
  uint32_t baseDay_ = 0;  // days since 2000-01-01 at baseMs_
  uint32_t baseMs_ = 0;
  uint32_t lastSync_ = 0;
  bool valid_ = false;
};

}  // namespace app
