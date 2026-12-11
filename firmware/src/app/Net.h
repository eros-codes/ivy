// =============================================================================
// Net.h — Wi-Fi (آپدیت ۴۵): مانیتور و آپدیت بی‌سیم
//
// ربات به Wi-Fi خانه وصل می‌شود (WIFI=اسم,رمز روی سریال یا از صفحه‌ی وب) و در
// http://ivy.local (یا IP خودش) یک صفحه نشان می‌دهد: لاگ زنده، فرستادن هر فرمان سریال،
// و آپلود firmware.bin. PlatformIO هم از روی Wi-Fi آپلود می‌کند ([env:esp32s3_ota]: اسکریپت
// ota_upload.py فایل را به همین صفحه می‌فرستد). بدون Wi-Fi خانه (یا وقتی پیدا نشود) شبکه‌ی خودش
// «Ivy-setup» روشن می‌شود تا از گوشی تنظیمش کنی.
//
// آپدیت ۵۳: روی خود ESP-IDF (نه کتابخانه‌های Wi-Fi آردوینو): رم داخلی کمتر، بدون telnet.
// firmware تازه «آزمایشی» است تا صفحه‌اش از روی Wi-Fi باز شود؛ نشد (یا قبلش کرش کرد) → نسخه‌ی قبلی.
//
// همه‌ی کارهای Wi-Fi در تسک سرور صفحه (هسته‌ی ۰) انجام می‌شود؛ main فقط درخواست می‌دهد.
// شب (light sleep) Wi-Fi خاموش است: light sleep نمی‌تواند اتصال را نگه دارد.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

namespace app {
namespace net {

// Update 45.4: holds Wi-Fi's share of the internal RAM while the voice recogniser starts (every
// allocation under 4 KB goes to internal RAM first, so the recogniser used up whatever was free);
// begin() gives it back to Wi-Fi. Call before voice::begin().
void reserveMemory();

// Starts Wi-Fi (home network, or Ivy-setup), the web page and updates over Wi-Fi.
// Call once, after the voice recogniser took its memory. false = off or no memory for it.
bool begin();

// Service mode (SERVICE): the next start skips the voice recogniser (its ~100 KB of internal
// RAM) so Wi-Fi surely fits — for updates if the normal start ran out of memory. One start only.
bool takeServiceMode();  // read once at boot: true = this start is the service one (flag cleared)

void suspend();          // before light / deep sleep: Wi-Fi off (waits until it is)
void resume();           // awake again: Wi-Fi back on (if it was on)
bool suspended();

bool updating();                          // an update is being written: camera, mic and sleep off
bool restartRequested();                  // RESTART, or an update finished: main saves, then restarts
bool visitedRecently(uint32_t nowMs);     // the web page in use: stay out of light sleep

// Serial commands about Wi-Fi (the line as typed — names and passwords keep their case).
// true = it was one of them (handled and echoed here).
bool command(const char* line);
void printStatus();
void printHelp();

}  // namespace net
}  // namespace app
