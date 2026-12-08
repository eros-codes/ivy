// =============================================================================
// Jalali.h — تقویم شمسی (برای تولد، آپدیت ۳۸)
// تبدیل «روز چندم از ۱ ژانویه‌ی ۲۰۰۰» (همان عددی که ساعت ربات می‌دهد) به تاریخ شمسی.
// الگوریتم: همان jalaali-js (Borkowski)، با جدول سال‌های کبیسه‌ی واقعی.
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

struct JalaliDate {
  int year = 0;
  int month = 0;  // 1..12 (1 = فروردین)
  int day = 0;    // 1..31
};

// days = days since 2000-01-01 (Gregorian), as RtcClock::calendarDay / Robot::setCalendarDay.
JalaliDate jalaliFromDays2000(uint32_t days);
bool jalaliLeap(int jy);
// Days in a month; jy == 0 → the most it can have (Esfand: 30).
int jalaliMonthDays(int jy, int jm);
// Is today this birthday? A 30 Esfand birthday is kept on 29 Esfand in the years without a 30th.
bool jalaliIsBirthday(int month, int day, const JalaliDate& today);
// For tests and the serial console: a Gregorian date → days since 2000-01-01.
uint32_t days2000FromGregorian(int gy, int gm, int gd);
void gregorianFromDays2000(uint32_t days, int& gy, int& gm, int& gd);

}  // namespace robot
