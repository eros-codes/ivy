// =============================================================================
// FrameBuffer.h — بافر تک‌رنگ 128x64 با چیدمان صفحه‌ای مثل SSD1306
// byte index = (y / 8) * W + x ، bit = y % 8  → مستقیم قابل ارسال به نمایشگر
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

class FrameBuffer {
 public:
  static constexpr int W = 128;
  static constexpr int H = 64;
  static constexpr int kBytes = W * H / 8;

  FrameBuffer() { clear(); }

  void clear(bool on = false);
  void setPixel(int x, int y, bool on = true);
  bool getPixel(int x, int y) const;
  void fillRect(int x, int y, int w, int h, bool on = true);
  void rect(int x, int y, int w, int h, bool on = true);
  void hLine(int x0, int x1, int y, bool on = true);
  void line(int x0, int y0, int x1, int y1, bool on = true);
  void fillCircle(int cx, int cy, int r, bool on = true);
  void circle(int cx, int cy, int r, bool on = true);
  void drawChar(int x, int y, char c, int scale = 1, bool on = true);
  int drawText(int x, int y, const char* s, int scale = 1, bool on = true);
  static int textWidth(const char* s, int scale = 1);

  const uint8_t* data() const { return buf_; }
  uint8_t* data() { return buf_; }

 private:
  uint8_t buf_[kBytes];
};

}  // namespace robot
