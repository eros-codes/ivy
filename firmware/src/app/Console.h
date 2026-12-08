// =============================================================================
// Console.h — خروجی/ورودی سریال
//
// HW-679: پین‌های TX/RX (UART0) به یک مبدل USB-سریال بیرونی وصل‌اند و پین‌های USB
// خود چیپ (19/20) برای سنسورها استفاده می‌شوند؛ پس platformio.ini مقدار
// ARDUINO_USB_CDC_ON_BOOT=0 دارد و Console فقط UART0 است.
// اگر روی بردی با USB مستقیم آن را 1 کنی، Console روی هر دو مسیر می‌نویسد.
//
// آپدیت ۴۵ (Wi-Fi): هر چیزی که روی Console نوشته می‌شود یک کپی هم در یک حلقه‌ی ۳۲ کیلوبایتی
// (PSRAM) می‌گیرد تا صفحه‌ی وب و telnet همان لاگ را نشان دهند؛ و خط‌هایی که از وب/telnet
// می‌آیند مثل تایپ روی سریال خوانده می‌شوند (SerialConsole تغییری نمی‌خواهد).
// =============================================================================
#pragma once
#include <Arduino.h>

namespace app {

class DualSerial : public Stream {
 public:
  void begin(unsigned long baud);
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t size) override;
  int available() override;
  int read() override;
  int peek() override;
  void flush() override;
};

extern DualSerial Console;

// Update 45: the log copy for the network (web page, telnet) and the network's typed lines.
namespace tap {
bool begin(size_t bytes);                         // the log copy (PSRAM); false = no memory
uint32_t total();                                 // bytes written since boot (a running count)
// Copies the log from position `from` (a total() value) into out, at most cap bytes.
// Returns how many; `from` moves to where the copy started (older text is gone when it lags).
size_t copy(uint32_t& from, char* out, size_t cap);
void inject(const char* text, size_t n);          // as if typed on the serial line
}  // namespace tap

}  // namespace app
