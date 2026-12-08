#include "app/RtcClock.h"

#include <Arduino.h>
#include <Preferences.h>

#include <ctime>

#include "app/BuildTime.h"  // generated at every build by build_time.py
#include "app/Shared.h"
#include "config/FirmwareConfig.h"
#include "util/Jalali.h"

namespace app {

namespace {
// Days since 2000-01-01 for a date (the proleptic Gregorian calendar).
uint32_t daysSince2000(int y, int m, int d) {
  y -= m <= 2;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int days1970 = era * 146097 + doe - 719468;
  return static_cast<uint32_t>(days1970 - 10957);  // 2000-01-01 is day 10957 after 1970-01-01
}
}  // namespace

void RtcClock::begin(drv::Ds3231& rtc) {
  rtc_ = &rtc;
  resync(millis());
}

void RtcClock::resync(uint32_t nowMs) {
  lastSync_ = nowMs;
  if (!rtc_ || !rtc_->ok()) return;
  drv::DateTime t;
  bool ok;
  {
    I2cLock lock;
    ok = rtc_->read(t);
  }
  if (!ok) return;
  baseSec_ = static_cast<uint32_t>(t.hour * 3600 + t.minute * 60 + t.second);
  baseDay_ = daysSince2000(t.year, t.month, t.day);
  baseMs_ = nowMs;
  valid_ = !rtc_->lostPower();
}

uint16_t RtcClock::calendarDay(uint32_t nowMs) {
  if (!valid_) return 0;
  const uint32_t day = baseDay_ + (baseSec_ + (nowMs - baseMs_) / 1000u) / 86400u;
  return static_cast<uint16_t>(day > 65535u ? 65535u : (day == 0 ? 1 : day));
}

uint32_t RtcClock::secondsOfDay(uint32_t nowMs) {
  if (nowMs - lastSync_ >= fw::kRtcResyncMs) resync(nowMs);
  return (baseSec_ + (nowMs - baseMs_) / 1000u) % 86400u;
}

bool RtcClock::set(const drv::DateTime& t) {
  bool ok = false;
  if (rtc_ && rtc_->ok()) {
    I2cLock lock;
    ok = rtc_->write(t);
  }
  baseSec_ = static_cast<uint32_t>(t.hour * 3600 + t.minute * 60 + t.second);
  baseDay_ = daysSince2000(t.year, t.month, t.day);
  baseMs_ = millis();
  lastSync_ = baseMs_;
  valid_ = true;  // known now (kept in RAM only if there is no RTC)
  return ok;
}

bool RtcClock::setTimeOfDay(int hour, int minute, uint32_t nowMs) {
  drv::DateTime t{FW_BUILD_YEAR, FW_BUILD_MONTH, FW_BUILD_DAY, hour, minute, 0};
  const uint16_t day = calendarDay(nowMs);
  if (day != 0) robot::gregorianFromDays2000(day, t.year, t.month, t.day);
  return set(t);
}

bool RtcClock::setFromBuildTimeOnce() {
  if (!rtc_ || !rtc_->ok() || !rtc_->lostPower()) return false;
  Preferences p;
  if (!p.begin("robot", false)) return false;
  const uint32_t used = p.getUInt("clockbuild", 0);
  bool done = false;
  if (used != FW_BUILD_STAMP) {
    std::tm tm = {};
    tm.tm_year = FW_BUILD_YEAR - 1900;
    tm.tm_mon = FW_BUILD_MONTH - 1;
    tm.tm_mday = FW_BUILD_DAY;
    tm.tm_hour = FW_BUILD_HOUR;
    tm.tm_min = FW_BUILD_MINUTE;
    tm.tm_sec = FW_BUILD_SECOND + static_cast<int>(fw::kBuildToRunSec);  // building + uploading
    tm.tm_isdst = 0;
    std::mktime(&tm);  // (only puts the fields right again: 61 s → +1 min, and so on)
    drv::DateTime t{tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec};
    if (set(t)) {
      p.putUInt("clockbuild", FW_BUILD_STAMP);
      done = true;
    } else {
      valid_ = false;
    }
  }
  p.end();
  return done;
}

}  // namespace app
