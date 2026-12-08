#include "display/IntroAnimation.h"

#include <cmath>
#include <cstring>

#include "display/Expression.h"
#include "display/FaceRenderer.h"
#include "util/MathUtil.h"

namespace robot {

namespace {

constexpr float kLeftX = 40.0f, kRightX = 88.0f, kEyeY = 28.0f, kMouthY = 52.0f;
constexpr float kCx = 64.0f, kCy = 28.0f;
// "hello, world" typed like a terminal, two lines at double size (readable in a phone video).
constexpr const char* kLine1 = "hello,";
constexpr const char* kLine2 = "world";
constexpr int kTextX = 29;   // the longer line (70 px) is centred; both lines start here
constexpr int kLine1Y = 12;  // 14 px tall lines → the block spans y 12..45, centred on the eyes
constexpr int kLine2Y = 32;
constexpr int kScale = 2;
constexpr int kCharW = 6 * kScale;

//                         w     h    r   lidT   slant lidB   dy
constexpr EyeShape kClosed{34, 3, 1, 0.00f, 0.0f, 0.00f, 0};
constexpr EyeShape kSleepy{34, 34, 9, 0.55f, 0.0f, 0.00f, 2};
constexpr EyeShape kWide{30, 42, 15, 0.00f, 0.0f, 0.00f, -2};
constexpr EyeShape kNormal{34, 36, 9, 0.00f, 0.0f, 0.00f, 0};
constexpr EyeShape kHappy{34, 32, 10, 0.00f, 0.0f, 0.45f, 0};

struct CueAt {
  uint32_t t;
  IntroCue cue;
};
constexpr CueAt kCues[] = {
    {2700, IntroCue::Heartbeat},       {2900, IntroCue::Heartbeat}, {3300, IntroCue::HeartbeatStrong},
    {3500, IntroCue::HeartbeatStrong}, {3900, IntroCue::Bang},      {5300, IntroCue::Stretch},
    {6750, IntroCue::Pop},             {8700, IntroCue::Joy},
};

// --- easing -----------------------------------------------------------------
float seg(float t, float a, float b) { return clampf((t - a) / (b - a), 0.0f, 1.0f); }
float easeIn(float u) { return u * u * u; }
float easeOut(float u) { return 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u); }
float easeInOut(float u) { return u < 0.5f ? 4.0f * u * u * u : 1.0f - std::pow(-2.0f * u + 2.0f, 3.0f) * 0.5f; }
float easeOutBack(float u) {  // overshoots a little, then settles: "pop!"
  constexpr float c1 = 1.70158f, c3 = c1 + 1.0f;
  return 1.0f + c3 * std::pow(u - 1.0f, 3.0f) + c1 * std::pow(u - 1.0f, 2.0f);
}
// 0 → 1 → 0 over [a, b] (a quick blink).
float tri(float t, float a, float b) {
  if (t <= a || t >= b) return 0.0f;
  const float m = (a + b) * 0.5f;
  return t < m ? (t - a) / (m - a) : (b - t) / (b - m);
}
// Piecewise eased keyframes.
float keys(float t, const float (*k)[2], int n) {
  if (t <= k[0][0]) return k[0][1];
  for (int i = 1; i < n; ++i)
    if (t <= k[i][0]) return lerpf(k[i - 1][1], k[i][1], easeInOut(seg(t, k[i - 1][0], k[i][0])));
  return k[n - 1][1];
}

EyeShape mix(const EyeShape& a, const EyeShape& b, float u) {
  EyeShape r;
  r.w = lerpf(a.w, b.w, u);
  r.h = lerpf(a.h, b.h, u);
  r.radius = lerpf(a.radius, b.radius, u);
  r.lidTop = clampf(lerpf(a.lidTop, b.lidTop, u), 0.0f, 1.0f);
  r.slant = lerpf(a.slant, b.slant, u);
  r.lidBottom = clampf(lerpf(a.lidBottom, b.lidBottom, u), 0.0f, 1.0f);
  r.dy = lerpf(a.dy, b.dy, u);
  if (r.w < 2.0f) r.w = 2.0f;
  if (r.h < 2.0f) r.h = 2.0f;
  if (r.radius < 0.0f) r.radius = 0.0f;
  return r;
}

void drawEyes(FrameBuffer& fb, EyeShape l, EyeShape r, float gx, float gy, float blink) {
  FaceRenderer::drawEye(fb, kLeftX + gx, kEyeY + gy + l.dy, l, true, blink, 0.0f);
  FaceRenderer::drawEye(fb, kRightX + gx, kEyeY + gy + r.dy, r, false, blink, 0.0f);
}

void drawMouth(FrameBuffer& fb, Mouth m, float gx, float gy) {
  FaceRenderer::drawMouth(fb, m, static_cast<int>(std::lround(64.0f + gx * 0.4f)),
                          static_cast<int>(std::lround(kMouthY + gy * 0.4f)));
}

void drawHeart(FrameBuffer& fb, int x, int y) {
  static const uint8_t kRows[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};  // 7 px wide
  for (int row = 0; row < 6; ++row)
    for (int col = 0; col < 7; ++col)
      if ((kRows[row] >> (6 - col)) & 1u) fb.setPixel(x + col, y + row);
}

void drawSparkle(FrameBuffer& fb, int x, int y, int arm) {
  if (arm <= 0) return;
  fb.setPixel(x, y);
  for (int i = 1; i <= arm; ++i) {
    fb.setPixel(x + i, y);
    fb.setPixel(x - i, y);
    fb.setPixel(x, y + i);
    fb.setPixel(x, y - i);
  }
}

// --- scenes ------------------------------------------------------------------
void drawTyped(FrameBuffer& fb, int n) {  // first n characters of both lines
  const int n1 = static_cast<int>(std::strlen(kLine1));
  char buf[8] = {};
  std::memcpy(buf, kLine1, static_cast<size_t>(n < n1 ? n : n1));
  fb.drawText(kTextX, kLine1Y, buf, kScale);
  if (n > n1) {
    char b2[8] = {};
    std::memcpy(b2, kLine2, static_cast<size_t>(n - n1));
    fb.drawText(kTextX, kLine2Y, b2, kScale);
  }
}

void sceneTyping(FrameBuffer& fb, float t) {
  const int n1 = static_cast<int>(std::strlen(kLine1));
  const int len = n1 + static_cast<int>(std::strlen(kLine2));
  int n = t < 900.0f ? 0 : static_cast<int>((t - 900.0f) / 90.0f) + 1;
  if (n > len) n = len;
  drawTyped(fb, n);
  // Block cursor: solid while typing, blinking while waiting.
  const bool typing = n > 0 && n < len;
  if (typing || (static_cast<uint32_t>(t) / 260u) % 2u == 0u) {
    const bool second = n >= n1;  // line 1 done → the cursor jumps to line 2
    const int col = second ? n - n1 : n;
    fb.fillRect(kTextX + col * kCharW, second ? kLine2Y : kLine1Y, 5 * kScale, 7 * kScale);
  }
}

void sceneCollapse(FrameBuffer& fb, float t) {
  // Like an old CRT switching off: the words fold into one bright dot.
  const float u = seg(t, 2100.0f, 2600.0f);
  drawTyped(fb, 11);
  const float hw = lerpf(44.0f, 1.0f, easeIn(clampf(u / 0.8f, 0.0f, 1.0f)));
  const float hh = lerpf(18.0f, 0.5f, easeIn(seg(u, 0.3f, 1.0f)));
  for (int y = 0; y < FrameBuffer::H; ++y)
    for (int x = 0; x < FrameBuffer::W; ++x)
      if (std::fabs(x + 0.5f - kCx) > hw || std::fabs(y + 0.5f - kCy) > hh) fb.setPixel(x, y, false);
  if (u > 0.75f) fb.fillCircle(static_cast<int>(kCx), static_cast<int>(kCy), 1);
}

void sceneHeartbeat(FrameBuffer& fb, float t) {
  // lub-dub … LUB-DUB: the dot comes alive.
  static const float kBeat[4][2] = {{2700, 2.0f}, {2900, 1.5f}, {3300, 4.0f}, {3500, 5.0f}};
  float r = 1.0f;
  for (const auto& b : kBeat)
    if (t >= b[0]) r += b[1] * std::exp(-(t - b[0]) / 90.0f);
  fb.fillCircle(static_cast<int>(kCx), static_cast<int>(kCy), static_cast<int>(std::lround(r)));
  for (int i = 2; i < 4; ++i) {  // the strong beats send a ripple out
    const float dt = t - kBeat[i][0];
    if (dt >= 0.0f && dt < 260.0f) fb.circle(static_cast<int>(kCx), static_cast<int>(kCy), static_cast<int>(6 + dt / 10.0f));
  }
}

void sceneBang(FrameBuffer& fb, float t) {
  const float tb = t - 3900.0f;
  if (tb < 70.0f) {  // flash!
    fb.clear(true);
    return;
  }
  const int cx = static_cast<int>(kCx), cy = static_cast<int>(kCy);
  const float R = easeOut(seg(t, 3970.0f, 4500.0f)) * 95.0f;
  fb.circle(cx, cy, static_cast<int>(R));
  fb.circle(cx, cy, static_cast<int>(R) - 1);
  if (R * 0.6f > 2.0f) fb.circle(cx, cy, static_cast<int>(R * 0.6f));
  for (int i = 0; i < 18; ++i) {  // sparks
    const float a = i * (2.0f * kPi / 18.0f) + (i % 3) * 0.17f;
    const float speed = 0.06f + static_cast<float>((i * 7) % 5) * 0.025f;  // px per ms
    const float d = 4.0f + speed * (tb - 70.0f);
    const int x = static_cast<int>(kCx + std::cos(a) * d), y = static_cast<int>(kCy + std::sin(a) * d);
    fb.fillRect(x, y, 2, 2);
  }
}

void sceneFace(FrameBuffer& fb, float t) {
  EyeShape eye = kNormal;
  float gx = 0.0f, gy = 0.0f, oy = 0.0f, blink = 0.0f;
  Mouth mouth = Mouth::None;
  float lScale = 1.0f, rScale = 1.0f;

  if (t < 5300.0f) {  // two closed eyes appear, drawn from the middle outwards
    eye = kClosed;
    eye.w = 34.0f * easeOut(seg(t, 4500.0f, 4900.0f));
    if (eye.w < 2.0f) eye.w = 2.0f;
    oy = std::sin((t - 4500.0f) / 400.0f) > 0.6f ? 1.0f : 0.0f;  // asleep, breathing
  } else if (t < 6100.0f) {  // sleepy, the lids lift with a little stretch
    const float u = easeInOut(seg(t, 5300.0f, 6000.0f));
    eye = mix(kClosed, kSleepy, u);
    oy = -2.0f * std::sin(kPi * u);
  } else if (t < 6600.0f) {  // a slow, heavy blink
    eye = kSleepy;
    blink = tri(t, 6150.0f, 6550.0f);
  } else if (t < 6750.0f) {  // squeeze…
    eye = mix(kSleepy, kClosed, easeIn(seg(t, 6600.0f, 6720.0f)));
  } else if (t < 7150.0f) {  // …POP! wide awake
    eye = mix(kClosed, kWide, easeOutBack(seg(t, 6750.0f, 7080.0f)));
    mouth = Mouth::O;
  } else if (t < 8350.0f) {  // what is this world? left… right… back
    eye = mix(kWide, kNormal, easeInOut(seg(t, 7150.0f, 7500.0f)));
    static const float kGx[][2] = {{7150, 0}, {7450, -16}, {7650, -16}, {7950, 16}, {8150, 16}, {8350, 0}};
    gx = keys(t, kGx, 6);
    gy = -2.0f * std::fabs(gx) / 16.0f;  // looking out and slightly up
    lScale = 1.0f + 0.10f * clampf(-gx / 16.0f, 0.0f, 1.0f);  // the eye on that side gets a bit bigger
    rScale = 1.0f + 0.10f * clampf(gx / 16.0f, 0.0f, 1.0f);
    if (t < 7350.0f) mouth = Mouth::O;
  } else if (t < 8700.0f) {  // …and at you: blink blink
    eye = kNormal;
    blink = tri(t, 8380.0f, 8500.0f) + tri(t, 8540.0f, 8660.0f);
  } else if (t < 10300.0f) {  // joy!
    eye = mix(kNormal, kHappy, easeOutBack(seg(t, 8700.0f, 8900.0f)));
    const float fade = 1.0f - seg(t, 9800.0f, 10300.0f);
    oy = -std::fabs(std::sin(2.0f * kPi * 2.2f * (t - 8700.0f) / 1000.0f)) * 5.0f * fade;
    mouth = Mouth::OpenSmile;
  } else {  // settle into the everyday face
    eye = mix(kHappy, kNormal, easeInOut(seg(t, 10300.0f, 10800.0f)));
    mouth = t < 10600.0f ? Mouth::Smile : Mouth::None;
  }

  EyeShape l = eye, r = eye;
  l.w *= lScale;
  l.h *= lScale;
  r.w *= rScale;
  r.h *= rScale;
  drawEyes(fb, l, r, gx, gy + oy, clampf(blink, 0.0f, 1.0f));
  drawMouth(fb, mouth, gx, gy + oy);

  if (t >= 6750.0f && t < 7350.0f) {  // "!"
    const int bounce = static_cast<int>(std::lround(-3.0f * (1.0f - easeOutBack(seg(t, 6750.0f, 6950.0f)))));
    fb.drawText(58, 0 + bounce, "!", 2);
  }
  if (t >= 8700.0f && t < 10500.0f) {
    // Hearts float up from both sides, swaying.
    static const int kHx[6] = {4, 117, 11, 110, 1, 120};
    for (int i = 0; i < 6; ++i) {
      const float h0 = 8750.0f + i * 260.0f;
      const float u = seg(t, h0, h0 + 1300.0f);
      if (u <= 0.0f || u >= 1.0f) continue;
      const int x = kHx[i] + static_cast<int>(std::lround(std::sin(u * 9.0f + i) * 2.0f));
      const int y = static_cast<int>(lerpf(62.0f, -8.0f, u));
      drawHeart(fb, x, y);
    }
    // Twinkling stars.
    static const int kSx[5] = {64, 10, 118, 22, 106};
    static const int kSy[5] = {4, 10, 8, 56, 58};
    for (int i = 0; i < 5; ++i) {
      const float ph = std::sin((t - 8700.0f) / 130.0f + i * 1.7f);
      drawSparkle(fb, kSx[i], kSy[i], ph > 0.2f ? (ph > 0.7f ? 2 : 1) : 0);
    }
  }
}

}  // namespace

void IntroAnimation::start(uint32_t now) {
  start_ = now;
  lastT_ = 0;
  active_ = true;
}

int IntroAnimation::poll(uint32_t now, IntroCue* out, int maxOut) {
  if (!active_) return 0;
  const uint32_t t = now - start_;
  int n = 0;
  for (const CueAt& c : kCues)
    if (c.t > lastT_ && c.t <= t && n < maxOut) out[n++] = c.cue;
  lastT_ = t > lastT_ ? t : lastT_;
  if (t >= kDurationMs) active_ = false;
  return n;
}

void IntroAnimation::render(uint32_t now, FrameBuffer& fb) const {
  const float t = static_cast<float>(now - start_);
  fb.clear();
  if (t < 500.0f) return;
  if (t < 2100.0f) sceneTyping(fb, t);
  else if (t < 2600.0f) sceneCollapse(fb, t);
  else if (t < 3900.0f) sceneHeartbeat(fb, t);
  else if (t < 4500.0f) sceneBang(fb, t);
  else sceneFace(fb, t);
}

}  // namespace robot
