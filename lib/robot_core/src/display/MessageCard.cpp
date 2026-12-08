#include "display/MessageCard.h"

#include <cstring>

namespace robot {

namespace {
constexpr int kBigChars = 10;          // 2x: 10 characters fit in a line (6 px each, 128 px)
constexpr int kBigMaxLines = 3;
constexpr int kSmallChars = 21;        // 1x
constexpr uint32_t kBaseMs = 2500;     // reading time: this much + per character
constexpr uint32_t kPerCharMs = 90;
constexpr uint32_t kMinMs = 4000;
constexpr uint32_t kScrollHoldMs = 1500;  // before scrolling starts, and again at the end
constexpr int kScrollPxPerSec = 12;
}  // namespace

int MessageCard::wrap(const char* s, int width) {
  int n = 0;
  int len = 0;
  char cur[22] = {};
  auto flush = [&] {
    if (n < kMaxLines) {
      std::memcpy(text_[n], cur, sizeof(cur));
      ++n;
    }
    std::memset(cur, 0, sizeof(cur));
    len = 0;
  };
  const char* p = s;
  while (*p) {
    while (*p == ' ') ++p;
    if (!*p) break;
    const char* e = p;
    while (*e && *e != ' ') ++e;
    int wl = static_cast<int>(e - p);
    if (len > 0 && len + 1 + wl > width) flush();
    while (wl > width) {  // a word longer than a line: cut it
      if (len > 0) flush();
      std::memcpy(cur, p, width);
      len = width;
      flush();
      p += width;
      wl -= width;
    }
    if (len > 0) cur[len++] = ' ';
    std::memcpy(cur + len, p, wl);
    len += wl;
    p = e;
  }
  if (len > 0) flush();
  return n;
}

void MessageCard::show(const char* text, uint32_t now) {
  char clean[kMaxChars + 1] = {};
  int k = 0;
  for (const char* p = text; p && *p && k < kMaxChars; ++p) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (c == '\t' || c == '\n' || c == '\r') clean[k++] = ' ';
    else if (c >= 0x20 && c < 0x7F) clean[k++] = static_cast<char>(c);
    else if ((c & 0xC0) != 0x80) clean[k++] = '?';  // one '?' per non-ASCII character (UTF-8)
  }
  int printable = 0;
  for (int i = 0; i < k; ++i) printable += clean[i] != ' ';
  if (printable == 0) {
    stop();
    return;
  }
  std::memset(text_, 0, sizeof(text_));
  lines_ = wrap(clean, kBigChars);
  if (lines_ <= kBigMaxLines) {
    scale_ = 2;
    pitch_ = 20;
  } else {
    std::memset(text_, 0, sizeof(text_));
    lines_ = wrap(clean, kSmallChars);
    scale_ = 1;
    pitch_ = 9;
  }
  const int blockH = (lines_ - 1) * pitch_ + 8 * scale_;
  overflowPx_ = blockH > FrameBuffer::H ? blockH - FrameBuffer::H : 0;
  uint32_t ms = kBaseMs + kPerCharMs * static_cast<uint32_t>(printable);
  if (ms < kMinMs) ms = kMinMs;
  if (overflowPx_ > 0) {
    const uint32_t scroll = kScrollHoldMs * 2 + static_cast<uint32_t>(overflowPx_) * 1000u / kScrollPxPerSec;
    if (ms < scroll) ms = scroll;
  }
  durationMs_ = ms;
  start_ = now;
  until_ = (now + ms) | 1u;
}

void MessageCard::render(uint32_t now, FrameBuffer& fb) const {
  fb.clear();
  const int blockH = (lines_ - 1) * pitch_ + 8 * scale_;
  int top = (FrameBuffer::H - blockH) / 2;
  if (overflowPx_ > 0) {
    const uint32_t t = now - start_;
    int shift = 0;
    if (t > kScrollHoldMs) shift = static_cast<int>((t - kScrollHoldMs) * kScrollPxPerSec / 1000u);
    if (shift > overflowPx_) shift = overflowPx_;
    top = -shift;
  }
  for (int i = 0; i < lines_; ++i) {
    const int y = top + i * pitch_;
    if (y + 8 * scale_ < 0 || y >= FrameBuffer::H) continue;
    const int w = FrameBuffer::textWidth(text_[i], scale_);
    fb.drawText((FrameBuffer::W - w) / 2, y, text_[i], scale_);
  }
}

}  // namespace robot
