#include "display/FrameBuffer.h"

#include <cstdlib>
#include <cstring>

#include "display/Font5x7.h"

namespace robot {

void FrameBuffer::clear(bool on) { std::memset(buf_, on ? 0xFF : 0x00, sizeof(buf_)); }

void FrameBuffer::setPixel(int x, int y, bool on) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  uint8_t& b = buf_[(y >> 3) * W + x];
  const uint8_t mask = static_cast<uint8_t>(1u << (y & 7));
  if (on) b |= mask; else b &= static_cast<uint8_t>(~mask);
}

bool FrameBuffer::getPixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= W || y >= H) return false;
  return (buf_[(y >> 3) * W + x] >> (y & 7)) & 1u;
}

void FrameBuffer::fillRect(int x, int y, int w, int h, bool on) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx) setPixel(xx, yy, on);
}

void FrameBuffer::rect(int x, int y, int w, int h, bool on) {
  hLine(x, x + w - 1, y, on);
  hLine(x, x + w - 1, y + h - 1, on);
  for (int yy = y; yy < y + h; ++yy) {
    setPixel(x, yy, on);
    setPixel(x + w - 1, yy, on);
  }
}

void FrameBuffer::hLine(int x0, int x1, int y, bool on) {
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  for (int x = x0; x <= x1; ++x) setPixel(x, y, on);
}

void FrameBuffer::line(int x0, int y0, int x1, int y1, bool on) {
  int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    setPixel(x0, y0, on);
    if (x0 == x1 && y0 == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void FrameBuffer::fillCircle(int cx, int cy, int r, bool on) {
  for (int y = -r; y <= r; ++y)
    for (int x = -r; x <= r; ++x)
      if (x * x + y * y <= r * r + r) setPixel(cx + x, cy + y, on);
}

void FrameBuffer::circle(int cx, int cy, int r, bool on) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    setPixel(cx + x, cy + y, on); setPixel(cx + y, cy + x, on);
    setPixel(cx - y, cy + x, on); setPixel(cx - x, cy + y, on);
    setPixel(cx - x, cy - y, on); setPixel(cx - y, cy - x, on);
    setPixel(cx + y, cy - x, on); setPixel(cx + x, cy - y, on);
    ++y;
    if (err < 0) err += 2 * y + 1;
    else { --x; err += 2 * (y - x) + 1; }
  }
}

void FrameBuffer::drawChar(int x, int y, char c, int scale, bool on) {
  const uint8_t* g = font5x7Glyph(c);
  for (int col = 0; col < 5; ++col) {
    const uint8_t bits = g[col];
    for (int row = 0; row < 8; ++row) {  // update 48: row 7 = the descenders of g, j, p, q, y
      if (bits & (1u << row)) fillRect(x + col * scale, y + row * scale, scale, scale, on);
    }
  }
}

int FrameBuffer::drawText(int x, int y, const char* s, int scale, bool on) {
  int cx = x;
  for (; *s; ++s) {
    drawChar(cx, y, *s, scale, on);
    cx += 6 * scale;
  }
  return cx - x;
}

int FrameBuffer::textWidth(const char* s, int scale) {
  int n = 0;
  while (s[n]) ++n;
  return n > 0 ? n * 6 * scale - scale : 0;
}

}  // namespace robot
