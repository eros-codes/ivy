#include "app/Console.h"

#include <esp_heap_caps.h>
#include <cstring>
#include <freertos/FreeRTOS.h>

namespace app {

DualSerial Console;

// ------------------------------------------------------------ update 45 ----
// The log copy: a ring in PSRAM. The input: a small ring of typed characters from the network.
namespace {
portMUX_TYPE tapMux = portMUX_INITIALIZER_UNLOCKED;
char* ring = nullptr;
size_t ringSize = 0;
uint32_t written = 0;  // total bytes ever written (the ring holds the last ringSize of them)
constexpr size_t kInSize = 512;
char inBuf[kInSize];
size_t inHead = 0, inTail = 0;

void tapWrite(const uint8_t* buf, size_t n) {
  if (!ring) return;
  const size_t skip = n > ringSize ? n - ringSize : 0;  // only the end fits
  buf += skip;
  n -= skip;
  portENTER_CRITICAL(&tapMux);
  written += static_cast<uint32_t>(skip);
  const size_t at = written % ringSize;
  const size_t first = n < ringSize - at ? n : ringSize - at;  // two pieces when it wraps
  memcpy(ring + at, buf, first);
  if (n > first) memcpy(ring, buf + first, n - first);
  written += static_cast<uint32_t>(n);
  portEXIT_CRITICAL(&tapMux);
}

int inAvailable() {
  portENTER_CRITICAL(&tapMux);
  const size_t n = (inHead + kInSize - inTail) % kInSize;
  portEXIT_CRITICAL(&tapMux);
  return static_cast<int>(n);
}

int inRead(bool take) {
  int c = -1;
  portENTER_CRITICAL(&tapMux);
  if (inHead != inTail) {
    c = static_cast<uint8_t>(inBuf[inTail]);
    if (take) inTail = (inTail + 1) % kInSize;
  }
  portEXIT_CRITICAL(&tapMux);
  return c;
}
}  // namespace

namespace tap {
bool begin(size_t bytes) {
  if (ring) return true;
  char* r = static_cast<char*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!r) return false;
  portENTER_CRITICAL(&tapMux);
  ring = r;
  ringSize = bytes;
  portEXIT_CRITICAL(&tapMux);
  return true;
}

uint32_t total() {
  portENTER_CRITICAL(&tapMux);
  const uint32_t t = written;
  portEXIT_CRITICAL(&tapMux);
  return t;
}

size_t copy(uint32_t& from, char* out, size_t cap) {
  if (!ring || cap == 0) return 0;
  portENTER_CRITICAL(&tapMux);
  if (written - from > ringSize) from = written - static_cast<uint32_t>(ringSize);  // it lagged: oldest kept
  if (static_cast<int32_t>(written - from) < 0) from = written;                      // from the future: nothing
  size_t n = written - from;
  if (n > cap) n = cap;
  const size_t at = from % ringSize;
  const size_t first = n < ringSize - at ? n : ringSize - at;
  memcpy(out, ring + at, first);
  if (n > first) memcpy(out + first, ring, n - first);
  portEXIT_CRITICAL(&tapMux);
  return n;
}

void inject(const char* text, size_t n) {
  portENTER_CRITICAL(&tapMux);
  for (size_t i = 0; i < n; ++i) {
    const size_t next = (inHead + 1) % kInSize;
    if (next == inTail) break;  // full: the rest is dropped
    inBuf[inHead] = text[i];
    inHead = next;
  }
  portEXIT_CRITICAL(&tapMux);
}
}  // namespace tap

// ARDUINO_USB_CDC_ON_BOOT=1: Serial = the chip's own USB, Serial0 = UART0 → write to both.
// ARDUINO_USB_CDC_ON_BOOT=0 (HW-679 default here): Serial IS UART0 → write once.
#if ARDUINO_USB_CDC_ON_BOOT

void DualSerial::begin(unsigned long baud) {
  Serial.begin(baud);   // native USB (USB-CDC)
  Serial0.begin(baud);  // UART0 (GPIO43/44) → the USB-to-TTL adapter
}

size_t DualSerial::write(uint8_t c) {
  tapWrite(&c, 1);
  Serial.write(c);
  return Serial0.write(c);
}

size_t DualSerial::write(const uint8_t* buf, size_t size) {
  tapWrite(buf, size);
  Serial.write(buf, size);
  return Serial0.write(buf, size);
}

int DualSerial::available() { return Serial.available() + Serial0.available() + inAvailable(); }

int DualSerial::read() {
  if (Serial.available() > 0) return Serial.read();
  if (Serial0.available() > 0) return Serial0.read();
  return inRead(true);
}

int DualSerial::peek() {
  if (Serial.available() > 0) return Serial.peek();
  if (Serial0.available() > 0) return Serial0.peek();
  return inRead(false);
}

void DualSerial::flush() {
  Serial.flush();
  Serial0.flush();
}

#else

void DualSerial::begin(unsigned long baud) { Serial.begin(baud); }
size_t DualSerial::write(uint8_t c) {
  tapWrite(&c, 1);
  return Serial.write(c);
}
size_t DualSerial::write(const uint8_t* buf, size_t size) {
  tapWrite(buf, size);
  return Serial.write(buf, size);
}
int DualSerial::available() { return Serial.available() + inAvailable(); }
int DualSerial::read() { return Serial.available() > 0 ? Serial.read() : inRead(true); }
int DualSerial::peek() { return Serial.available() > 0 ? Serial.peek() : inRead(false); }
void DualSerial::flush() { Serial.flush(); }

#endif

}  // namespace app
