#include "util/Jalali.h"

namespace robot {

namespace {
// The years (in the Jalali calendar) where the 33-year leap cycle shifts.
const int kBreaks[] = {-61, 9, 38, 199, 426, 686, 756, 818, 1111, 1181, 1210, 1635, 2060, 2097, 2192, 2262, 2324, 2394, 2456, 3178};
constexpr int kBreakCount = sizeof(kBreaks) / sizeof(kBreaks[0]);

int idiv(int a, int b) { return a / b; }  // truncating, as in jalaali-js (~~(a / b))
int imod(int a, int b) { return a - idiv(a, b) * b; }

struct JalCal {
  int leap;   // 0 = leap year, 1..3 years since the last leap year
  int gy;     // the Gregorian year the Jalali year starts in
  int march;  // the day in March of 1 Farvardin
};

JalCal jalCal(int jy) {
  const int gy = jy + 621;
  int leapJ = -14;
  int jp = kBreaks[0];
  int jump = 0;
  int jm = 0;
  for (int i = 1; i < kBreakCount; ++i) {
    jm = kBreaks[i];
    jump = jm - jp;
    if (jy < jm) break;
    leapJ += idiv(jump, 33) * 8 + idiv(imod(jump, 33), 4);
    jp = jm;
  }
  int n = jy - jp;
  leapJ += idiv(n, 33) * 8 + idiv(imod(n, 33) + 3, 4);
  if (imod(jump, 33) == 4 && jump - n == 4) leapJ += 1;
  const int leapG = idiv(gy, 4) - idiv((idiv(gy, 100) + 1) * 3, 4) - 150;
  const int march = 20 + leapJ - leapG;
  if (jump - n < 6) n = n - jump + idiv(jump + 4, 33) * 33;
  int leap = imod(imod(n + 1, 33) - 1, 4);
  if (leap == -1) leap = 4;
  return JalCal{leap, gy, march};
}

int g2d(int gy, int gm, int gd) {
  int d = idiv((gy + idiv(gm - 8, 6) + 100100) * 1461, 4) + idiv(153 * imod(gm + 9, 12) + 2, 5) + gd - 34840408;
  d = d - idiv(idiv(gy + 100100 + idiv(gm - 8, 6), 100) * 3, 4) + 752;
  return d;
}

void d2g(int jdn, int& gy, int& gm, int& gd) {
  int j = 4 * jdn + 139361631;
  j = j + idiv(idiv(4 * jdn + 183187720, 146097) * 3, 4) * 4 - 3908;
  const int i = idiv(imod(j, 1461), 4) * 5 + 308;
  gd = idiv(imod(i, 153), 5) + 1;
  gm = imod(idiv(i, 153), 12) + 1;
  gy = idiv(j, 1461) - 100100 + idiv(8 - gm, 6);
}

JalaliDate d2j(int jdn) {
  int gy, gm, gd;
  d2g(jdn, gy, gm, gd);
  int jy = gy - 621;
  const JalCal r = jalCal(jy);
  const int jdn1f = g2d(gy, 3, r.march);
  int k = jdn - jdn1f;
  JalaliDate out;
  if (k >= 0) {
    if (k <= 185) {  // the first six months have 31 days
      out.year = jy;
      out.month = 1 + idiv(k, 31);
      out.day = imod(k, 31) + 1;
      return out;
    }
    k -= 186;
  } else {
    jy -= 1;
    k += 179;
    if (r.leap == 1) k += 1;
  }
  out.year = jy;
  out.month = 7 + idiv(k, 30);
  out.day = imod(k, 30) + 1;
  return out;
}

constexpr int kJdn2000 = 2451545;  // 2000-01-01
}  // namespace

JalaliDate jalaliFromDays2000(uint32_t days) { return d2j(kJdn2000 + static_cast<int>(days)); }

bool jalaliLeap(int jy) { return jalCal(jy).leap == 0; }

int jalaliMonthDays(int jy, int jm) {
  if (jm < 1 || jm > 12) return 0;
  if (jm <= 6) return 31;
  if (jm <= 11) return 30;
  if (jy == 0) return 30;
  return jalaliLeap(jy) ? 30 : 29;
}

bool jalaliIsBirthday(int month, int day, const JalaliDate& today) {
  if (month < 1 || month > 12 || day < 1) return false;
  if (today.month == month && today.day == day) return true;
  // born on 30 Esfand: in a year without that day, the 29th
  return month == 12 && day == 30 && today.month == 12 && today.day == 29 && !jalaliLeap(today.year);
}

uint32_t days2000FromGregorian(int gy, int gm, int gd) {
  const int d = g2d(gy, gm, gd) - kJdn2000;
  return d < 0 ? 0u : static_cast<uint32_t>(d);
}

void gregorianFromDays2000(uint32_t days, int& gy, int& gm, int& gd) { d2g(kJdn2000 + static_cast<int>(days), gy, gm, gd); }

}  // namespace robot
