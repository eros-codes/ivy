#include "display/VictoryShow.h"

#include <cmath>

#include "display/FaceRenderer.h"

namespace robot {

namespace {

// A firework: a rocket goes up from the bottom (launch → burst), then it bursts.
// launch == burst: it just bursts (no rocket).
struct Firework {
  uint32_t launch, burst;
  int8_t x, y, r;
};
const Firework kFireworks[] = {
    {2600, 3100, 38, 18, 26},   {3350, 3800, 92, 16, 26},                       // the two big ones
    {5300, 5300, 108, 52, 12},  {6100, 6100, 18, 52, 12},                       // during the fanfare,
    {6800, 6800, 20, 12, 14},   {7100, 7100, 108, 12, 14},                      // in the corners
    {8600, 8600, 20, 52, 12},   {9400, 9400, 106, 52, 12},  {10600, 10600, 64, 8, 18},
};
constexpr int kFireworkCount = sizeof(kFireworks) / sizeof(kFireworks[0]);
constexpr uint32_t kBurstMs = 1100;
constexpr int kSparks = 14;

bool after(uint32_t now, uint32_t at) { return static_cast<int32_t>(now - at) >= 0; }
float easeOut(float u) { return 1.0f - (1.0f - u) * (1.0f - u); }

void drawCentered(FrameBuffer& fb, int y, const char* s, int scale, bool clearBehind = false) {
  const int w = FrameBuffer::textWidth(s, scale);
  const int x = (FrameBuffer::W - w) / 2;
  if (clearBehind) fb.fillRect(x - 2, y - 1, w + 4, 8 * scale + 1, false);
  fb.drawText(x, y, s, scale);
}

// A big round eye: white, a dark pupil, a little light in it.
void drawRoundEye(FrameBuffer& fb, int cx, int cy, int r, int px, int py) {
  fb.fillCircle(cx, cy, r);
  const int pr = r * 45 / 100;
  fb.fillCircle(cx + px, cy + py, pr, false);
  fb.fillCircle(cx + px - pr / 3, cy + py - pr / 3, pr > 4 ? 2 : 1);
}

void drawFireworks(FrameBuffer& fb, uint32_t t, uint32_t now) {
  for (int i = 0; i < kFireworkCount; ++i) {
    const Firework& f = kFireworks[i];
    if (t < f.launch) continue;
    if (t < f.burst) {  // the rocket on its way up, with a fizzing tail
      const float u = static_cast<float>(t - f.launch) / static_cast<float>(f.burst - f.launch);
      const int y = 63 - static_cast<int>(std::lround((63 - f.y) * easeOut(u)));
      fb.fillRect(f.x, y, 1, 3);
      for (int j = 0; j < 3; ++j) {
        const int dx = static_cast<int>((now / 50u + static_cast<uint32_t>(j)) % 3u) - 1;
        fb.setPixel(f.x + dx, y + 5 + j * 3);
      }
      continue;
    }
    const uint32_t age = t - f.burst;
    if (age >= kBurstMs) continue;
    const float u = static_cast<float>(age) / kBurstMs;
    if (u < 0.08f) fb.fillCircle(f.x, f.y, 3);  // the flash
    const float r = f.r * easeOut(u);
    const float drop = 8.0f * u * u;  // the sparks fall a little
    for (int k = 0; k < kSparks; ++k) {
      if (u > 0.65f && ((now / 70u) + static_cast<uint32_t>(k)) % 2u) continue;  // fading: twinkles out
      const float a = 6.2831853f * k / kSparks + i;
      const float rk = r * (0.75f + 0.25f * static_cast<float>((k * 7) % 4) / 3.0f);
      const int x = f.x + static_cast<int>(std::lround(rk * std::cos(a)));
      const int y = f.y + static_cast<int>(std::lround(rk * std::sin(a) + drop));
      if (u < 0.4f) fb.fillRect(x, y, 2, 2);
      else fb.setPixel(x, y);
    }
    if (f.r >= 20 && u < 0.8f) {  // the big ones have a second, inner ring
      for (int k = 0; k < 8; ++k) {
        const float a = 6.2831853f * (k + 0.5f) / 8 + i;
        fb.setPixel(f.x + static_cast<int>(std::lround(0.5f * r * std::cos(a))),
                    f.y + static_cast<int>(std::lround(0.5f * r * std::sin(a) + drop)));
      }
    }
  }
}

void drawConfetti(FrameBuffer& fb, uint32_t age) {
  for (int k = 0; k < 22; ++k) {
    const uint32_t speed = 16u + static_cast<uint32_t>((k * 13) % 17);  // px per second
    const int y = static_cast<int>((static_cast<uint32_t>(k) * 11u + age * speed / 1000u) % 74u) - 6;
    const int x = (k * 29 + 7) % 128 + static_cast<int>(std::lround(2.0f * std::sin(age / 300.0f + k)));
    if ((age / 200u + static_cast<uint32_t>(k)) % 2u) fb.fillRect(x, y, 2, 1);
    else fb.fillRect(x, y, 1, 2);
  }
}

// The very happy face: ^ ^ eyes, blush, a big open smile.
void drawHappyFace(FrameBuffer& fb, int ey) {
  for (int side = 0; side < 2; ++side) {
    const int cx = side == 0 ? 40 : 88;
    for (int t = 0; t < 3; ++t) {
      fb.line(cx - 10, ey + 5 + t, cx, ey - 3 + t);
      fb.line(cx, ey - 3 + t, cx + 10, ey + 5 + t);
    }
    const int bx = cx - 7, by = ey + 11;  // blush: three little strokes
    for (int i = 0; i < 3; ++i) fb.line(bx + i * 5, by + 2, bx + i * 5 + 2, by);
  }
  const int my = ey + 14;
  fb.fillCircle(64, my, 11);
  fb.fillRect(52, my - 12, 25, 12, false);  // only the lower half: a big "D" smile
}

}  // namespace

void VictoryShow::start(uint32_t now) {
  active_ = true;
  completed_ = false;
  start_ = now;
  endAt_ = 0;
  lastPoll_ = now;
  polled_ = false;
}

void VictoryShow::skip(uint32_t now) {
  if (active_ && endAt_ == 0) endAt_ = now ? now : 1;
}

int VictoryShow::poll(uint32_t now, VictoryCue* out, int maxOut) {
  if (!active_) return 0;
  int n = 0;
  auto emit = [&](VictoryCue c) {
    if (n < maxOut) out[n++] = c;
  };
  // A moment is due when it falls in (last poll, now] — the very first poll also takes "now".
  auto due = [&](uint32_t offset) {
    const uint32_t at = start_ + offset;
    const bool afterLast = !polled_ ? static_cast<int32_t>(at - lastPoll_) >= 0 : static_cast<int32_t>(at - lastPoll_) > 0;
    return afterLast && static_cast<int32_t>(now - at) >= 0;
  };
  if (endAt_ != 0) {
    active_ = false;
    completed_ = false;
    emit(VictoryCue::Done);
    return n;
  }
  if (due(0)) emit(VictoryCue::Start);
  for (int i = 0; i < kFireworkCount; ++i)
    if (due(kFireworks[i].burst)) emit(VictoryCue::Burst);
  if (due(kVicFanfareMs) || due(kVicIeeeMs) || due(kVicYayMs)) emit(VictoryCue::Big);
  if (due(kVicPurrMs)) emit(VictoryCue::Calm);
  lastPoll_ = now;
  polled_ = true;
  if (after(now, start_ + kVicEndMs)) {
    active_ = false;
    completed_ = true;
    emit(VictoryCue::Done);
  }
  return n;
}

void VictoryShow::render(uint32_t now, FrameBuffer& fb) const {
  fb.clear();
  if (!active_) return;
  const uint32_t t = now - start_;

  if (t < kVicWonAskMs) {  // 1) a gasp: the eyes open wide
    const int r = t < 300 ? 9 + static_cast<int>(t / 60u) : 14;
    drawRoundEye(fb, 40, 26, r, 0, 0);
    drawRoundEye(fb, 88, 26, r, 0, 0);
    fb.circle(64, 52, t < 300 ? 3 : 5);
    fb.circle(64, 52, t < 300 ? 2 : 4);
    return;
  }
  if (t < kVicFireworksMs) {  // 2) "WE WON?!" — it can't believe it
    const int sx = static_cast<int>((now / 40u) % 3u) - 1;
    const int sy = static_cast<int>((now / 60u) % 3u) - 1;
    const int w = FrameBuffer::textWidth("WE WON?!", 2);
    fb.drawText((FrameBuffer::W - w) / 2 + sx, 24 + sy, "WE WON?!", 2);
    return;
  }
  if (t < kVicFanfareMs) {  // 3) the fireworks, and the eyes follow the rockets
    drawFireworks(fb, t, now);
    int rx = 64, ry = 0;
    for (int i = 0; i < kFireworkCount; ++i)
      if (t >= kFireworks[i].launch && t < kFireworks[i].burst + kBurstMs) {
        rx = kFireworks[i].x;
        ry = kFireworks[i].y;
      }
    int px = (rx - 64) / 12;
    if (px > 2) px = 2;
    if (px < -2) px = -2;
    (void)ry;
    drawRoundEye(fb, 54, 55, 7, px, -2);
    drawRoundEye(fb, 74, 55, 7, px, -2);
    return;
  }
  if (t < kVicIeeeMs) {  // 4) "WE WON!" with the fanfare, fireworks in the corners
    const uint32_t a = t - kVicFanfareMs;
    if (a < 120) fb.clear(true);  // a flash
    drawFireworks(fb, t, now);
    const char* s = "WE WON!";
    const int w = FrameBuffer::textWidth(s, 2);
    int x = (FrameBuffer::W - w) / 2;
    fb.fillRect(x - 2, 18, w + 4, 26, a < 120);
    for (int i = 0; s[i]; ++i) {  // the letters hop one after the other
      const float ph = a / 180.0f - i * 0.5f;
      const int dy = static_cast<int>(std::lround(std::fabs(std::sin(ph)) * 6.0f));
      fb.drawChar(x, 26 - dy, s[i], 2, a >= 120);
      x += 12;
    }
    return;
  }
  if (t < kVicHappyMs) {  // 5) IEEE, letter by letter, then CONGRATS!, confetti and stars
    const uint32_t a = t - kVicIeeeMs;
    drawConfetti(fb, a);
    const char* s = "IEEE";
    const int w = FrameBuffer::textWidth(s, 3);
    const int x0 = (FrameBuffer::W - w) / 2;
    fb.fillRect(x0 - 3, 4, w + 6, 28, false);
    for (int i = 0; i < 4; ++i) {
      const uint32_t at = static_cast<uint32_t>(i) * 600u;
      if (a < at) break;
      const uint32_t age = a - at;
      int dy = 0;
      if (age < 200) {  // drops in
        const float u = 1.0f - age / 200.0f;
        dy = -static_cast<int>(std::lround(u * u * 12.0f));
      } else if (t >= kVicYayMs) {  // a little wave through the letters
        dy = -static_cast<int>(std::lround(std::fabs(std::sin((t - kVicYayMs) / 200.0f - i * 0.6f)) * 3.0f));
      }
      fb.drawChar(x0 + i * 18, 7 + dy, s[i], 3);
    }
    if (t >= kVicCongratsMs) drawCentered(fb, 42, "CONGRATS!", 1, true);
    if (t >= kVicYayMs) {
      const bool ph = (now / 250u) % 2u == 0u;
      FaceRenderer::drawStar(fb, ph ? 14 : 20, ph ? 10 : 22, ph ? 3 : 2);
      FaceRenderer::drawStar(fb, ph ? 114 : 108, ph ? 24 : 10, ph ? 2 : 3);
      FaceRenderer::drawStar(fb, ph ? 40 : 88, 56, ph ? 2 : 1);
      FaceRenderer::drawStar(fb, ph ? 88 : 40, 56, ph ? 1 : 2);
    }
    return;
  }
  // 6) the happiest face, hopping; hearts float up; THANK YOU! and I ♥ IEEE
  const uint32_t a = t - kVicHappyMs;
  const bool text = t >= kVicThanksMs;
  const float amp = a < 2600 ? 5.0f : 2.0f;
  const int hop = static_cast<int>(std::lround(amp * std::fabs(std::sin(a / 230.0f))));
  for (int k = 0; k < 4; ++k) {
    const uint32_t c = (a + static_cast<uint32_t>(k) * 600u) % 2400u;
    const int hx = k < 2 ? 4 + k * 9 : 108 + (k - 2) * 9;
    const int hy = 60 - static_cast<int>(c / 40u);
    if (hy > (text ? 9 : -6)) FaceRenderer::drawHeart(fb, hx, hy);  // (below the text line)
  }
  drawHappyFace(fb, 24 + (text ? 6 : 0) - hop);
  if (t >= kVicLoveMs) {  // I ♥ IEEE (the heart beats)
    const int x0 = (FrameBuffer::W - 41) / 2;
    fb.drawText(x0, 0, "I");
    FaceRenderer::drawHeart(fb, x0 + 9, (now / 300u) % 2u == 0u ? 1 : 0);
    fb.drawText(x0 + 19, 0, "IEEE");
  } else if (text) {
    drawCentered(fb, 0, "THANK YOU!", 1);
  }
}

}  // namespace robot
