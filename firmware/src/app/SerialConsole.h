// =============================================================================
// SerialConsole.h — فرمان‌های سریال (115200):
//   T=2026-10-16 14:05:00   تنظیم ساعت (tools/python/set_rtc.py همین را می‌فرستد)
//   CAL=1 / CAL=0           جریان مقادیر خام سنسورها برای کالیبراسیون
//   NOSLEEP=1 / NOSLEEP=0   خاموش کردن light sleep (برای دیباگ؛ USB قطع نمی‌شود)
//   STATUS                  وضعیت فعلی + لاگ رویدادها + چرا نمی‌خوابد (آپدیت ۲۷)
//   LIGHT=0..1 / LIGHT=AUTO  نور جعلی برای تست (آپدیت ۴۲)
//   SLEPT=8                 «۸ ساعت بیشتر خوابیده» (آپدیت ۴۲)
//   IDLE=10                 «۱۰ دقیقه کسی دستش نزده / تکان نخورده» (آپدیت ۴۲)
//   TESTMODE=1 / 0          حالت تست: بدون غذا و حمام (آپدیت ۴۲)
//   UNHEARD                 انگار فرمان را نفهمید: «?» (آپدیت ۴۲)
//   SLEEPLOG                دفترچه‌ی خواب: هر ۱۰ دقیقه و هر تغییر حالت، از روشن شدن (آپدیت ۲۷)
//   MEMORY                  صمیمیت، روزها، تعامل‌های امروز
//   FORGET                  پاک کردن حافظه‌ی ربات (از اول آشنا شوید)
//   TAP / PET               لمس/ناز مصنوعی (تست چهره، صدا و موتور بدون TTP223)
//   HELLO                   پخش دوباره‌ی انیمیشن تولد (Hello World)
//   CAM                     تصویر دوربین به‌صورت متنی + آمار تشخیص صورت
//   CAMFLIP / CAMMIRROR     وارونه / آینه‌ای کردن تصویر دوربین (تا ریست بعدی)
//   SOUNDS                  همه‌ی صداها یکی‌یکی (با اسم)
//   SOUND=SMOOTH / CLASSIC  صدای نرم جدید / موج مربعی قدیمی (برای مقایسه)
//   I2C                     اسکن سیم‌های SDA/SCL: چه قطعه‌ای روی چه آدرسی جواب می‌دهد
//   BUZZ                    موتور ویبره ۱ ثانیه با تمام قدرت (تست سیم‌کشی موتور)
//   WIFI / WIFI=اسم,رمز      وضعیت Wi-Fi / وصل شدن به Wi-Fi خانه (آپدیت ۴۵؛ بقیه در app/Net.h)
// فرمان‌ها به بزرگی/کوچکی حروف حساس نیستند و هر فرمان با «> ...» تأیید می‌شود.
//   HELP                    راهنما
// =============================================================================
#pragma once
#include <Arduino.h>
#include "Robot.h"
#include "app/Devices.h"
#include "app/Persistence.h"
#include "app/RtcClock.h"
#include "app/SleepDiary.h"
#include "drivers/ToneSpeaker.h"
#include "drivers/TouchPads.h"

namespace app {

class SerialConsole {
 public:
  void poll(robot::Robot& r, RtcClock& clock, const drv::TouchPads& touch, Persistence& store);
  bool noSleep() const {
    return noSleep_ || demoNext_ > 0 || static_cast<int32_t>(awakeUntil_ - millis()) > 0;
  }
  // Update 41: woken by the serial line, or a character arrived: stay out of light sleep a while.
  void stayAwake(uint32_t ms) {  // update 45.1: only ever lengthens (the 10 minutes after starting stay)
    const uint32_t until = millis() + ms;
    if (static_cast<int32_t>(until - awakeUntil_) > 0) awakeUntil_ = until;
  }
  // Update 42: LIGHT=… for tests (< 0 = the real sensor).
  float lightOverride() const { return lightOverride_; }
  void setSpeaker(drv::ToneSpeaker* s) { speaker_ = s; }
  void setHaptics(EspHaptics* h) { haptics_ = h; }
  void setDiary(const SleepDiary* d) { diary_ = d; }
  static void printHelp();

 private:
  void handle(const char* line, robot::Robot& r, RtcClock& clock, Persistence& store);
  static void printSnapshot();
  static void scanI2c();
  char buf_[128] = {};  // update 45: room for WIFI=name,password
  int len_ = 0;
  bool noSleep_ = false;
  uint32_t awakeUntil_ = 0;
  float lightOverride_ = -1.0f;
  const SleepDiary* diary_ = nullptr;
  uint32_t lastCal_ = 0;
  drv::ToneSpeaker* speaker_ = nullptr;
  EspHaptics* haptics_ = nullptr;
  int demoNext_ = 0;          // SOUNDS: next sound to play (0 = not running)
  uint32_t demoAt_ = 0;
  int calStepShown_ = 0;      // update 51: the IMUCAL pose last announced
  uint32_t calShownAt_ = 0;
};

}  // namespace app
