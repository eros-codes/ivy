#include "display/FaceRenderer.h"

#include "display/BirthdayParty.h"

#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <string>

#include "config/Config.h"

#include "util/MathUtil.h"

namespace robot {

namespace {
constexpr float kLeftEyeX = 40.0f;
constexpr float kRightEyeX = 88.0f;
constexpr float kEyeY = 28.0f;
constexpr float kMouthY = 52.0f;
// How far the eyes travel when looking (pixels at gaze = ±1). Large enough that "he is looking
// at me" is obvious on a 128x64 screen; the face still stays fully on screen.
constexpr float kGazeMaxX = 18.0f;
constexpr float kGazeMaxY = 8.0f;
constexpr float kGazeSum = 1.15f;  // gaze + tilt are clamped together
constexpr float kShapeTauMs = 70.0f;
constexpr float kGazeTauMs = 60.0f;

constexpr uint32_t kBlinkCloseMs = 70;
constexpr uint32_t kBlinkHoldMs = 40;
constexpr uint32_t kBlinkOpenMs = 90;

// Tiny bitmaps ('#' = lit).
const char* const kNote1[] = {"..##...", "..###..", "..#.##.", "..#..#.", "..#....", ".##....", "###....", "###....", ".#....."};
const char* const kNote2[] = {"..######", "..######", "..#....#", "..#....#", "..#....#", ".##...##", "###..###", "###..###", ".#....#."};

void drawBitmap(FrameBuffer& fb, int x, int y, const char* const* rows, int n, bool on = true) {
  for (int r = 0; r < n; ++r)
    for (int c = 0; rows[r][c]; ++c)
      if (rows[r][c] == '#') fb.setPixel(x + c, y + r, on);
}

float phase01(uint32_t now, uint32_t start, uint32_t period) { return static_cast<float>((now - start) % period) / period; }

EyeShape approachShape(const EyeShape& a, const EyeShape& b, float dtMs) {
  EyeShape r;
  r.w = approach(a.w, b.w, dtMs, kShapeTauMs);
  r.h = approach(a.h, b.h, dtMs, kShapeTauMs);
  r.radius = approach(a.radius, b.radius, dtMs, kShapeTauMs);
  r.lidTop = approach(a.lidTop, b.lidTop, dtMs, kShapeTauMs);
  r.slant = approach(a.slant, b.slant, dtMs, kShapeTauMs);
  r.lidBottom = approach(a.lidBottom, b.lidBottom, dtMs, kShapeTauMs);
  r.dy = approach(a.dy, b.dy, dtMs, kShapeTauMs);
  return r;
}
}  // namespace

void FaceRenderer::begin(uint32_t seed, uint32_t now) {
  rng_.setSeed(seed ^ 0xFACEu);
  const FacePreset& p = facePreset(Expression::Neutral);
  curL_ = p.left;
  curR_ = p.right;
  mouth_ = p.mouth;
  expr_ = Expression::Neutral;
  lastNow_ = now;
  nextBlinkAt_ = now + rng_.range(2000, 6000);
  nextGlanceAt_ = now + rng_.range(5000, 15000);
  started_ = true;
}

void FaceRenderer::updateBlink(uint32_t now, const FaceInput& in) {
  const bool eyesClosed = isSleepingExpression(in.expr) || in.expr == Expression::Dizzy;
  blinkSlow_ = 1.0f + 0.8f * clampf(in.sleepyLids, 0.0f, 1.0f);

  if (in.blinkRequest != lastBlinkRequest_) {
    lastBlinkRequest_ = in.blinkRequest;
    if (!eyesClosed && !blinking_) {
      blinking_ = true;
      blinkStart_ = now;
      doubleBlinkPending_ = false;
    }
  }

  if (blinking_) {
    const uint32_t total =
        static_cast<uint32_t>((kBlinkCloseMs + kBlinkHoldMs + kBlinkOpenMs) * blinkSlow_);
    if (elapsed(now, blinkStart_) >= total) {
      blinking_ = false;
      if (doubleBlinkPending_) {
        doubleBlinkPending_ = false;
        nextBlinkAt_ = now + 120;
      } else {
        nextBlinkAt_ = now + static_cast<uint32_t>(rng_.range(2000, 6000) * blinkSlow_);
      }
    }
    return;
  }

  if (!eyesClosed && static_cast<int32_t>(now - nextBlinkAt_) >= 0) {
    blinking_ = true;
    blinkStart_ = now;
    doubleBlinkPending_ = rng_.chance(0.12f);
  } else if (eyesClosed) {
    nextBlinkAt_ = now + rng_.range(2000, 6000);
  }
}

float FaceRenderer::blinkAmount(uint32_t now) const {
  if (!blinking_) return 0.0f;
  const float t = static_cast<float>(elapsed(now, blinkStart_)) / blinkSlow_;
  if (t < kBlinkCloseMs) return t / kBlinkCloseMs;
  if (t < kBlinkCloseMs + kBlinkHoldMs) return 1.0f;
  const float o = (t - kBlinkCloseMs - kBlinkHoldMs) / kBlinkOpenMs;
  return clampf(1.0f - o, 0.0f, 1.0f);
}

void FaceRenderer::updateGaze(uint32_t now, float dtMs, const FaceInput& in) {
  float tx = 0.0f, ty = 0.0f;
  if (in.expr == Expression::Dizzy) {
    const float t = now / 1000.0f;
    tx = std::cos(t * 2.0f * kPi * 1.5f) * 0.7f;
    ty = std::sin(t * 2.0f * kPi * 1.5f) * 0.5f;
  } else if (in.gazeOverride) {
    tx = in.gazeX;
    ty = in.gazeY;
    nextGlanceAt_ = now + rng_.range(5000, 15000);
  } else if (in.routine != 0) {  // eyes on the food / the toothbrush; looking up in the shower
    switch (in.routine) {
      case 1: tx = 0.0f; ty = 0.1f; break;
      case 4: tx = 0.15f * std::sin(now / 160.0f); ty = 0.0f; break;
      case 5: tx = 0.3f * std::sin((now - in.routineStart) / 1900.0f); ty = -0.25f; break;
      default: tx = 0.0f; ty = 0.1f; break;
    }
    nextGlanceAt_ = now + rng_.range(5000, 15000);
  } else if (in.solo != 0) {
    soloGaze(now, in, tx, ty);  // eyes on the work
    nextGlanceAt_ = now + rng_.range(5000, 15000);
  } else if (!isSleepingExpression(in.expr)) {
    if (static_cast<int32_t>(now - nextGlanceAt_) >= 0) {
      glanceX_ = rng_.uniform(-1.0f, 1.0f);
      glanceY_ = rng_.uniform(-0.6f, 0.6f);
      glanceUntil_ = now + rng_.range(600, 1500);
      nextGlanceAt_ = glanceUntil_ + rng_.range(5000, 15000);
    }
    if (static_cast<int32_t>(now - glanceUntil_) < 0) {
      tx = glanceX_;
      ty = glanceY_;
    }
  }
  gazeX_ = approach(gazeX_, clampf(tx, -1.0f, 1.0f), dtMs, kGazeTauMs);
  gazeY_ = approach(gazeY_, clampf(ty, -1.0f, 1.0f), dtMs, kGazeTauMs);
  // Gravity eyes: a slower, heavier slide towards the low side.
  const bool tiltOk = !isSleepingExpression(in.expr) && in.expr != Expression::Dizzy;
  tiltX_ = approach(tiltX_, tiltOk ? clampf(in.tiltX, -1.0f, 1.0f) : 0.0f, dtMs, 150.0f);
  tiltY_ = approach(tiltY_, tiltOk ? clampf(in.tiltY, -1.0f, 1.0f) : 0.0f, dtMs, 150.0f);
}

void FaceRenderer::render(uint32_t now, const FaceInput& in, FrameBuffer& fb) {
  if (!started_) begin(1, now);
  float dtMs = static_cast<float>(elapsed(now, lastNow_));
  if (dtMs > 200.0f) dtMs = 200.0f;
  lastNow_ = now;

  // Interpolate eye shapes towards the target expression.
  const FacePreset& target = facePreset(in.expr);
  curL_ = approachShape(curL_, target.left, dtMs);
  curR_ = approachShape(curR_, target.right, dtMs);
  mouth_ = target.mouth;
  expr_ = in.expr;

  updateBlink(now, in);
  updateGaze(now, dtMs, in);
  if (in.bounceBpm > 0.0f) {
    // Twice as fast / half as fast (the song's high points): switch on a beat both speeds share,
    // so the eyes go on smoothly instead of jumping half a bounce. Other changes: at once.
    const float ratio = bounceBpm_ > 0.0f ? in.bounceBpm / bounceBpm_ : 1.0f;
    const bool octave = std::fabs(ratio - 2.0f) < 0.2f || std::fabs(ratio - 0.5f) < 0.05f;
    if (!octave) {
      bounceBpm_ = in.bounceBpm;
      bounceWaitFrom_ = 0;
    } else {
      if (bounceWaitFrom_ == 0) bounceWaitFrom_ = now == 0 ? 1 : now;
      const float before = bouncePhase_;
      const float after = bouncePhase_ + 2.0f * kPi * (bounceBpm_ / 60.0f) * (dtMs / 1000.0f);
      // eyes at their lowest (phase π/2) during this frame?
      const float lowest = 0.5f * kPi + 2.0f * kPi * std::ceil((before - 0.5f * kPi) / (2.0f * kPi));
      bool onBeat = after >= lowest;
      if (onBeat && in.bounceBeatAt != 0) {
        // …and a beat for both speeds (slowing down: only every other fast beat is one)
        const float slow = ratio > 1.0f ? bounceBpm_ : in.bounceBpm;
        const float beats = static_cast<int32_t>(now + cfg::kBounceLeadMs - in.bounceBeatAt) / 1000.0f * slow / 60.0f;
        const float off = beats - std::floor(beats + 0.5f);
        onBeat = std::fabs(off) < 0.2f;
      }
      if (onBeat || static_cast<int32_t>(now - bounceWaitFrom_) >= static_cast<int32_t>(cfg::kBounceSwitchMaxMs)) {
        bounceBpm_ = in.bounceBpm;
        bounceWaitFrom_ = 0;
      }
    }
    bouncePhase_ += 2.0f * kPi * (bounceBpm_ / 60.0f) * (dtMs / 1000.0f);
    if (in.bounceBeatAt != 0) {
      // On the beat: eyes at their lowest (sin = 1) a little before the beat is heard, to make
      // up for the display's own delay. Glide towards it (no jumps when the tempo is updated).
      const float sinceBeatS = static_cast<int32_t>(now + cfg::kBounceLeadMs - in.bounceBeatAt) / 1000.0f;
      const float target = 0.5f * kPi + 2.0f * kPi * (bounceBpm_ / 60.0f) * sinceBeatS;
      float err = std::fmod(target - bouncePhase_, 2.0f * kPi);
      if (err > kPi) err -= 2.0f * kPi;
      if (err < -kPi) err += 2.0f * kPi;
      const float k = dtMs / static_cast<float>(cfg::kBounceLockMs);
      bouncePhase_ += err * (k > 1.0f ? 1.0f : k);
    }
    bouncePhase_ = std::fmod(bouncePhase_, 2.0f * kPi);
    if (bouncePhase_ < 0.0f) bouncePhase_ += 2.0f * kPi;
  } else {
    bounceBpm_ = 0.0f;
    bounceWaitFrom_ = 0;
  }

  fb.clear();
  switch (in.ui.mode) {
    case UiMode::Clock: drawClock(fb, now, in.ui); break;
    case UiMode::Birthday: drawBirthday(fb, now, in.ui); break;
    case UiMode::BirthdayAsk: drawBirthdayAsk(fb, now); break;
    case UiMode::TimerSetup: drawTimerSetup(fb, in.ui); break;
    case UiMode::Stopwatch: drawStopwatch(fb, in.ui); break;
    case UiMode::Dice:
      if (in.ui.toolResultVisible) {
        drawDice(fb, now, in.ui);
      } else {
        // Keep the selected tool visibly distinct from the normal face while idle.
        drawNumericEyes(fb, "?", "?", false, "DICE", 2);
      }
      break;
    case UiMode::CoinFlip:
      if (in.ui.toolResultVisible) {
        drawCoinFlip(fb, now, in.ui);
      } else {
        drawNumericEyes(fb, "?", "?", false, "COIN", 2);
      }
      break;
    case UiMode::Face: default:
      drawFace(fb, now, in);
      drawNotes(fb, now, in);
      break;
  }
  drawOverlays(fb, now, in.ui);
}

void FaceRenderer::drawFace(FrameBuffer& fb, uint32_t now, const FaceInput& in) {
  const bool sleeping = isSleepingExpression(in.expr);
  int ox = 0, oy = 0;

  if (sleeping) {
    // Burn-in protection + "breathing": tiny slow shifts of the whole face.
    ox = static_cast<int>((now / 7000u) % 2u);
    oy = std::sin(2.0f * kPi * (now % 5000u) / 5000.0f) > 0.3f ? 1 : 0;
  }
  if (in.stir) ox += static_cast<int>(std::lround(std::sin(now * 0.02f) * 2.0f));
  if (in.bounceBpm > 0.0f) oy += static_cast<int>(std::lround(std::sin(bouncePhase_) * in.bounceAmp));
  if (in.sway > 0.0f) ox += static_cast<int>(std::lround(std::sin(now * (2.0f * kPi * 0.45f / 1000.0f)) * in.sway));
  if (in.purr == 1) oy += static_cast<int>((now / 45u) % 2u);  // small tremble (back petting)
  if (in.purr >= 2) {                                            // purring: harder, both ways
    oy += static_cast<int>((now / 35u) % 2u);
    ox += static_cast<int>((now / 50u) % 3u) - 1;
  }
  if (in.hopAt != 0 && now - in.hopAt < 300) oy -= static_cast<int>(std::lround(4.0f * std::sin(kPi * (now - in.hopAt) / 300.0f)));
  if (in.biteAt != 0 && now - in.biteAt < 900) {  // a bite: the eyes bob while chewing
    const float u = (now - in.biteAt) / 900.0f;
    oy += static_cast<int>(std::lround(std::fabs(std::sin(u * 3.0f * kPi)) * (u < 0.34f ? 3.0f : 2.0f)));
  }
  if (in.routine == 6) ox += static_cast<int>(std::lround(std::sin(now * 0.07f) * 4.0f));  // shaking dry like a dog

  EyeShape l = curL_, r = curR_;
  if (in.squish > 0.0f) {  // long head pat: pressed a little flatter and wider, sitting lower
    const float k = clampf(in.squish, 0.0f, 1.0f);
    for (EyeShape* e : {&l, &r}) {
      const float dh = e->h * 0.18f * k;
      e->h -= dh;
      e->w += 4.0f * k;
      e->dy += dh * 0.5f;
    }
  }
  if (in.expr == Expression::Dizzy) {
    const float w = std::sin(now * 0.012f) * 3.0f;
    l.h += w;
    r.h -= w;
  }

  // Someone too close: the face leans back — smaller, as if farther away, and a little higher.
  float lean = 0.0f;
  if (in.leanBackAt != 0 && now - in.leanBackAt < cfg::kLeanBackMs) {
    const float t = static_cast<float>(now - in.leanBackAt);
    if (t < 180.0f) {
      const float u = 1.0f - t / 180.0f;
      lean = 1.0f - u * u;  // quick, slowing down
    } else if (t < 800.0f) {
      lean = 1.0f;
    } else {
      const float u = (t - 800.0f) / static_cast<float>(cfg::kLeanBackMs - 800);
      lean = 1.0f - u * u * (3.0f - 2.0f * u);  // eases back
    }
  }
  const float scale = 1.0f - cfg::kLeanBackShrink * lean;
  if (lean > 0.0f) {
    for (EyeShape* e : {&l, &r}) {
      e->w *= scale;
      e->h *= scale;
      e->radius *= scale;
      e->dy *= scale;
    }
    oy -= static_cast<int>(std::lround(2.0f * lean));
  }

  // Copying the person's head (update 19), smoothed so the ~3 updates a second glide.
  {
    const float dt = poseTime_ != 0 ? static_cast<float>(now - poseTime_) : 1e9f;
    poseTime_ = now;
    const float k = 1.0f - std::exp(-dt / cfg::kMimicSmoothMs);
    roll_ += k * (in.headRoll - roll_);
    yaw_ += k * (in.headYaw - yaw_);
    pitch_ += k * (in.headPitch - pitch_);
  }
  float tiltL = 0.0f, tiltR = 0.0f, turnX = 0.0f, nodY = 0.0f;
  if (!sleeping) {
    const float lean = std::sin(roll_ * cfg::kMimicRollMaxDeg * kPi / 180.0f) * cfg::kMimicRollPx;
    tiltL = -lean;  // + roll: the right side (as the user sees it) lower
    tiltR = lean;
    turnX = yaw_ * cfg::kMimicYawPx;
    nodY = pitch_ * cfg::kMimicPitchPx;
    if (yaw_ > 0.0f) r.w *= 1.0f - 0.2f * yaw_;  // the side it turns to looks narrower
    else l.w *= 1.0f + 0.2f * yaw_;
  }

  const float extraLid = sleeping ? 0.0f : clampf(in.sleepyLids, 0.0f, 0.85f);
  float blink = blinkAmount(now);
  // Tea: a happy squint while sipping.
  const bool sipping = in.solo == 3 && phase01(now, in.soloStart, 11000) > 0.85f;
  if (sipping && blink < 0.6f) blink = 0.6f;
  const float gx = clampf(gazeX_ + tiltX_, -kGazeSum, kGazeSum) * kGazeMaxX;
  const float gy = clampf(gazeY_ + tiltY_, -kGazeSum, kGazeSum) * kGazeMaxY;

  const float lx = 64.0f + (kLeftEyeX - 64.0f + gx) * scale + ox + turnX, ly = kEyeY + gy * scale + oy + l.dy + tiltL + nodY;
  const float rx = 64.0f + (kRightEyeX - 64.0f + gx) * scale + ox + turnX, ry = kEyeY + gy * scale + oy + r.dy + tiltR + nodY;
  drawEye(fb, lx, ly, l, true, blink, extraLid);
  drawEye(fb, rx, ry, r, false, blink, extraLid);
  // Busy with a laptop or a book: the mouth would sit behind the prop.
  if (in.solo != 1 && in.solo != 2 && in.solo != 4 && in.routine == 0)
    drawMouth(fb, mouth_, static_cast<int>(std::lround(64 + gx * 0.4f * scale + ox + turnX)),
            static_cast<int>(std::lround(kEyeY + (kMouthY - kEyeY) * scale + gy * 0.4f * scale + oy + nodY)));

  if (in.shadesAt != 0 && static_cast<int32_t>(in.shadesUntil - now) > 0) drawShades(fb, now, in, lx, ly, rx, ry);
  if (in.blush) {
    const float hl = l.h * 0.5f, hr = r.h * 0.5f;
    drawBlush(fb, static_cast<int>(lx) - 15, static_cast<int>(ly + hl) + 2);
    drawBlush(fb, static_cast<int>(rx) + 4, static_cast<int>(ry + hr) + 2);
  }
  if (in.heartAt != 0 && now - in.heartAt < 1600) {  // a heart floats up between the eyes
    const float u = (now - in.heartAt) / 1600.0f;
    const int hx = 61 + ox + static_cast<int>(std::lround(std::sin(u * 9.0f) * 2.0f));
    drawHeart(fb, hx, static_cast<int>(lerpf(34.0f, -7.0f, u)));
  }
  if (in.alertAt != 0 && now - in.alertAt < cfg::kVoiceAlertMs) drawAlert(fb, now, in.alertAt, ox, oy);
  if (in.questionAt != 0 && now - in.questionAt < cfg::kVoiceQuestionMs) drawQuestion(fb, now, in.questionAt, ox, oy);
  if (in.solo != 0) drawSoloProps(fb, now, in, ox, oy);
  if (in.routine != 0) drawRoutineProps(fb, now, in, ox, oy);
  if (sleeping) drawZzz(fb, now, ox, oy);
}

// Sunglasses (update 44, the song): they drop on from above with a little bounce ("deal with
// it"), sit over the eyes while the song plays, and lift off at the end. Lit lenses with two
// dark glints (on the OLED, light is the "dark" glass), a bar across the top and the arms.
void FaceRenderer::drawShades(FrameBuffer& fb, uint32_t now, const FaceInput& in, float lx, float ly, float rx,
                              float ry) {
  const uint32_t t = now - in.shadesAt;
  const int32_t left = static_cast<int32_t>(in.shadesUntil - now);
  float off = 0.0f;
  if (t < cfg::kShadesDropMs) {
    const float u = 1.0f - static_cast<float>(t) / cfg::kShadesDropMs;
    off = -46.0f * u * u;
  } else if (t < cfg::kShadesDropMs + 120) {
    off = 2.0f * std::sin(kPi * (t - cfg::kShadesDropMs) / 120.0f);  // lands with a bounce
  }
  if (left < static_cast<int32_t>(cfg::kShadesLiftMs)) {
    const float u = 1.0f - static_cast<float>(left) / cfg::kShadesLiftMs;
    off = -46.0f * u * u;
  }
  const int cy = static_cast<int>(std::lround((ly + ry) * 0.5f + off)) - 1;  // both lenses level
  const int top = cy - 13, bot = cy + 12;
  for (const float fx : {lx, rx}) {
    const int cx = static_cast<int>(std::lround(fx));
    const int x0 = cx - 21, x1 = cx + 21;
    fb.fillRect(x0 - 1, top - 1, x1 - x0 + 3, bot - top + 3, false);  // the eye under it is hidden
    for (int y = top; y <= bot; ++y) {
      const int d = y - (bot - 9);  // rounded bottom corners
      const int inset = d > 0 ? static_cast<int>(std::lround(9.0f - std::sqrt(81.0f - d * d))) : 0;
      fb.hLine(x0 + inset, x1 - inset, y);
    }
    for (int k = 0; k < 3; ++k) fb.line(cx - 15 + k, cy + 5, cx - 6 + k, cy - 8, false);  // the glints
    fb.line(cx - 7, cy + 6, cx - 1, cy - 3, false);
  }
  const int lxi = static_cast<int>(std::lround(lx)), rxi = static_cast<int>(std::lround(rx));
  fb.fillRect(lxi + 21, top, (rxi - 21) - (lxi + 21), 3);  // the bridge
  fb.fillRect(0, top, lxi - 21, 2);                          // the arms, to the sides of the screen
  fb.fillRect(rxi + 22, top, 127 - (rxi + 21), 2);
}

// "!" between the eyes (update 24: it heard "Hi ESP"): pops up, wiggles once, stays a moment.
void FaceRenderer::drawAlert(FrameBuffer& fb, uint32_t now, uint32_t at, int ox, int oy) {
  const uint32_t t = now - at;
  const float grow = t < 120u ? t / 120.0f : 1.0f;
  const int len = static_cast<int>(std::lround(13.0f * grow));
  const int x = 62 + ox + (t > 120u && t < 320u ? static_cast<int>(std::lround(std::sin(t * 0.06f))) : 0);
  const int top = 30 + oy - len;
  fb.fillRect(x - 1, top - 1, 6, len + 9, false);  // a little dark margin: readable over anything
  fb.fillRect(x, top, 4, len);
  if (grow >= 1.0f) fb.fillRect(x, 33 + oy, 4, 4);
}

// "?" between the eyes (update 42), the twin of the "!": pops in from small, tilts once like a
// puzzled head, then stays still. 5 × 8 dots, each 2 × 2 pixels: 10 × 16, where the "!" stands.
void FaceRenderer::drawQuestion(FrameBuffer& fb, uint32_t now, uint32_t at, int ox, int oy) {
  static const uint8_t kRows[8] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0x04, 0x00, 0x04};
  const uint32_t t = now - at;
  const int dot = t < 90u ? 1 : 2;  // starts small, then full size
  const int w = 5 * dot, hgt = 8 * dot;
  const int sway = (t > 120u && t < 420u) ? static_cast<int>(std::lround(std::sin(t * 0.045f) * 1.5f)) : 0;
  const int x0 = 64 - w / 2 + ox + sway;
  const int y0 = 37 + oy - hgt;
  fb.fillRect(x0 - 1, y0 - 1, w + 2, hgt + 2, false);  // a little dark margin: readable over anything
  for (int row = 0; row < 8; ++row)
    for (int col = 0; col < 5; ++col)
      if ((kRows[row] >> (4 - col)) & 1u) fb.fillRect(x0 + col * dot, y0 + row * dot, dot, dot);
}

void FaceRenderer::drawBlush(FrameBuffer& fb, int x, int y) {
  for (int i = 0; i < 3; ++i) fb.line(x + i * 4, y + 3, x + i * 4 + 2, y);
}

void FaceRenderer::drawHeart(FrameBuffer& fb, int x, int y) {
  static const uint8_t kRows[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};  // 7 px wide
  for (int row = 0; row < 6; ++row)
    for (int col = 0; col < 7; ++col)
      if ((kRows[row] >> (6 - col)) & 1u) fb.setPixel(x + col, y + row);
}

void FaceRenderer::drawStar(FrameBuffer& fb, int x, int y, int arm) {
  if (arm <= 0) return;
  fb.setPixel(x, y);
  for (int i = 1; i <= arm; ++i) {
    fb.setPixel(x + i, y);
    fb.setPixel(x - i, y);
    fb.setPixel(x, y + i);
    fb.setPixel(x, y - i);
  }
}

void FaceRenderer::drawNotes(FrameBuffer& fb, uint32_t now, const FaceInput& in) {
  constexpr uint32_t kLife = 1800;
  const bool bouncing = in.bounceBpm > 0.0f && in.ui.mode == UiMode::Face;
  if (bouncing && !wasBouncing_) nextNoteAt_ = now + 600;
  wasBouncing_ = bouncing;
  if (bouncing && static_cast<int32_t>(now - nextNoteAt_) >= 0) {  // 1–2 notes from the sides
    const int count = rng_.chance(0.4f) ? 2 : 1;
    bool right = rng_.chance(0.5f);
    for (int k = 0; k < count; ++k, right = !right)
      for (Note& n : notes_)
        if (!n.live) {
          n.live = true;
          n.start = now + k * 250;
          n.kind = static_cast<uint8_t>(rng_.range(0, 1));
          n.x = right ? static_cast<int>(rng_.range(110, 118)) : static_cast<int>(rng_.range(2, 9));
          break;
        }
    nextNoteAt_ = now + rng_.range(2000, 4000);
  }
  for (Note& n : notes_) {
    if (!n.live) continue;
    if (static_cast<int32_t>(now - n.start) < 0) continue;
    const uint32_t age = now - n.start;
    if (age >= kLife) {
      n.live = false;
      continue;
    }
    const float u = static_cast<float>(age) / kLife;
    const int x = n.x + static_cast<int>(std::lround(std::sin(u * 7.0f + n.x) * 2.0f));
    const int y = static_cast<int>(lerpf(56.0f, -9.0f, u));
    if (n.kind == 0) drawBitmap(fb, x, y, kNote1, 9);
    else drawBitmap(fb, x, y, kNote2, 9);
  }
}

void FaceRenderer::soloGaze(uint32_t now, const FaceInput& in, float& tx, float& ty) const {
  switch (in.solo) {
    case 1: {  // coding: eyes on the screen, now and then a look up to think
      const float p = phase01(now, in.soloStart, 20000);
      if (p > 0.70f && p < 0.81f) { tx = 0.3f; ty = -0.7f; }
      else { tx = 0.0f; ty = 0.2f; }
      break;
    }
    case 2: {  // reading: left → right along a line, quick return
      const float p = phase01(now, in.soloStart, 3200);  // calm reading pace
      tx = p < 0.85f ? -0.45f + 0.9f * (p / 0.85f) : 0.45f - 0.9f * ((p - 0.85f) / 0.15f);
      ty = 0.45f;
      break;
    }
    case 3: tx = 0.0f; ty = 0.25f; break;  // tea
    case 4: {  // drawing: eyes follow the pencil; showing it off at the end
      int pic = 0, x = 0, y = 0;
      float p = 0.0f;
      bool proud = false;
      drawingState(now, in, pic, p, proud);
      if (proud) {
        tx = 0.0f;
        ty = -0.1f;
      } else {
        pictureTip(pic, p, x, y);
        tx = (kPageX + x - 64) / 45.0f;
        ty = 0.15f;
      }
      break;
    }
    default: break;
  }
}

void FaceRenderer::drawSoloProps(FrameBuffer& fb, uint32_t now, const FaceInput& in, int ox, int oy) const {
  (void)ox;
  (void)oy;
  const uint32_t t = now - in.soloStart;
  switch (in.solo) {
    case 1: {  // coding: we see the back of the laptop lid; the eyes peek over it
      // a small laptop (34 px) between the eyes; its top edge just covers the bottom few pixels of the eyes
      constexpr int kX = 47, kY = 44, kW = 34, kH = 12;
      fb.fillRect(kX - 1, kY - 2, kW + 2, kH + 2, false);  // the lid hides the lower part of the eyes
      fb.rect(kX, kY, kW, kH);
      // a small round logo in the middle of the lid
      const int cx = kX + kW / 2, cy = kY + kH / 2;
      fb.hLine(cx - 1, cx + 1, cy - 2);
      fb.hLine(cx - 1, cx + 1, cy + 2);
      fb.line(cx - 2, cy - 1, cx - 2, cy + 1);
      fb.line(cx + 2, cy - 1, cx + 2, cy + 1);
      // the keyboard deck: a thin base under the lid; it wobbles a pixel while typing
      const int typing = ((t / 160u) % 7u) < 5u ? static_cast<int>((t / 80u) % 2u) : 0;
      fb.fillRect(0, kY + kH, 128, 64 - kY - kH, false);
      fb.hLine(kX - 3, kX + kW + 2, kY + kH + 1 + typing);
      fb.hLine(kX - 2, kX + kW + 1, kY + kH + 2 + typing);
      break;
    }
    case 2: {  // an open book, a page turns now and then
      fb.rect(38, 52, 26, 11);
      fb.rect(65, 52, 26, 11);
      fb.line(64, 51, 64, 63);
      for (int y = 55; y <= 61; y += 3) {
        fb.hLine(41, 60, y);
        fb.hLine(68, 87, y);
      }
      break;
    }
    case 3: {  // a cup of tea between the eyes, steam rising
      const bool sip = phase01(now, in.soloStart, 11000) > 0.85f;
      const int lift = sip ? 4 : 0;
      fb.rect(57, 52 - lift, 11, 12);
      fb.fillRect(58, 57 - lift, 9, 6);
      fb.hLine(68, 70, 54 - lift);
      fb.hLine(68, 70, 59 - lift);
      fb.line(70, 54 - lift, 70, 59 - lift);
      if (!sip) {
        for (int k = 0; k < 2; ++k) {
          const int sx = 60 + k * 4;
          for (int y = 38; y < 50; ++y) {
            const float w = std::sin((y + now / 90.0f + k * 3) * 0.7f);
            fb.setPixel(sx + static_cast<int>(std::lround(w)), y);
          }
        }
      }
      break;
    }
    case 4: drawDrawing(fb, now, in); break;
    default: break;
  }
}

void FaceRenderer::drawEye(FrameBuffer& fb, float cx, float cy, const EyeShape& s, bool isLeft,
                           float blink, float extraLid) {
  const float w = s.w;
  float h = s.h * (1.0f - blink);
  if (h < 2.0f) h = 2.0f;
  const float left = cx - w * 0.5f;
  const float top = cy - h * 0.5f;
  float r = s.radius;
  if (r > h * 0.5f) r = h * 0.5f;
  if (r > w * 0.5f) r = w * 0.5f;

  float lidTop = s.lidTop > extraLid ? s.lidTop : extraLid;
  const float lidCap = 0.8f - s.lidBottom * 0.6f;
  if (lidTop > lidCap) lidTop = lidCap;

  const int x0 = static_cast<int>(std::floor(left));
  const int x1 = static_cast<int>(std::ceil(left + w));
  const int y0 = static_cast<int>(std::floor(top));
  const int y1 = static_cast<int>(std::ceil(top + h));

  for (int y = y0; y < y1; ++y) {
    const float py = y + 0.5f;
    for (int x = x0; x < x1; ++x) {
      const float px = x + 0.5f;
      if (px < left || px > left + w || py < top || py > top + h) continue;
      // Rounded rectangle test.
      if (r >= 0.5f) {
        float dx = 0.0f, dy = 0.0f;
        if (px < left + r) dx = left + r - px;
        else if (px > left + w - r) dx = px - (left + w - r);
        if (py < top + r) dy = top + r - py;
        else if (py > top + h - r) dy = py - (top + h - r);
        if (dx * dx + dy * dy > r * r) continue;
      }
      // Top lid (with slant towards the inner corner).
      const float inner = isLeft ? (px - cx) / (w * 0.5f) : (cx - px) / (w * 0.5f);
      const float lidY = top + h * lidTop + s.slant * h * 0.5f * inner;
      if (py < lidY) continue;
      // Bottom arc cut (happy "∩" eyes).
      if (s.lidBottom > 0.0f) {
        const float u = (px - cx) / (w * 0.5f);
        const float cutY = top + h - h * s.lidBottom * (1.0f - u * u);
        if (py > cutY) continue;
      }
      fb.setPixel(x, y, true);
    }
  }
}

void FaceRenderer::drawMouth(FrameBuffer& fb, Mouth m, int cx, int cy) {
  switch (m) {
    case Mouth::None: break;
    case Mouth::Smile:
      for (int x = -8; x <= 8; ++x) {
        const int y = static_cast<int>(std::lround(3.0f - x * x / 22.0f));
        fb.setPixel(cx + x, cy + y);
        fb.setPixel(cx + x, cy + y + 1);
      }
      break;
    case Mouth::SmallSmile:
      for (int x = -5; x <= 5; ++x) {
        const int y = static_cast<int>(std::lround(2.0f - x * x / 14.0f));
        fb.setPixel(cx + x, cy + y);
        fb.setPixel(cx + x, cy + y + 1);
      }
      break;
    case Mouth::OpenSmile:
      for (int x = -8; x <= 8; ++x) {
        const int depth = static_cast<int>(std::lround(std::sqrt(64.0f - x * x) * 0.7f));
        for (int y = 0; y <= depth; ++y) fb.setPixel(cx + x, cy + y);
      }
      break;
    case Mouth::Frown:
      for (int x = -7; x <= 7; ++x) {
        const int y = static_cast<int>(std::lround(x * x / 20.0f));
        fb.setPixel(cx + x, cy + y);
        fb.setPixel(cx + x, cy + y + 1);
      }
      break;
    case Mouth::Flat:
      fb.hLine(cx - 6, cx + 6, cy + 1);
      fb.hLine(cx - 6, cx + 6, cy + 2);
      break;
    case Mouth::O:
      fb.circle(cx, cy + 3, 4);
      fb.circle(cx, cy + 3, 3);
      break;
    case Mouth::Wavy:
      for (int x = -8; x <= 8; ++x) {
        const int y = static_cast<int>(std::lround(1.5f * std::sin(x * 0.8f))) + 1;
        fb.setPixel(cx + x, cy + y);
        fb.setPixel(cx + x, cy + y + 1);
      }
      break;
    case Mouth::Smirk:  // update 44: flat on the left, the right corner up — "too cool"
      for (int x = -6; x <= 7; ++x) {
        const int y = x <= 0 ? 2 : static_cast<int>(std::lround(2.0f - x * x / 16.0f));
        fb.setPixel(cx + x, cy + y);
        fb.setPixel(cx + x, cy + y + 1);
      }
      break;
  }
}

void FaceRenderer::drawZzz(FrameBuffer& fb, uint32_t now, int ox, int oy) {
  constexpr uint32_t kCycle = 3000;
  for (int i = 0; i < 3; ++i) {
    const float phase = static_cast<float>((now + i * kCycle / 3) % kCycle) / kCycle;
    if (phase > 0.95f) continue;
    // Path stays right of the right eye (which ends at x≈105) so it never overlaps.
    const int x = static_cast<int>(lerpf(107.0f, 116.0f, phase)) + ox;
    const int y = static_cast<int>(lerpf(30.0f, 1.0f, phase)) + oy;
    fb.drawChar(x, y, 'z', phase < 0.5f ? 1 : 2);
  }
}

void FaceRenderer::drawFixedEyes(FrameBuffer& fb) {
  // Use the exact neutral eye preset used by the normal face, but freeze gaze and blinking.
  const FacePreset& neutral = facePreset(Expression::Neutral);
  drawEye(fb, kLeftEyeX, kEyeY, neutral.left, true, 0.0f, 0.0f);
  drawEye(fb, kRightEyeX, kEyeY, neutral.right, false, 0.0f, 0.0f);
}

void FaceRenderer::drawNumericEyes(FrameBuffer& fb, const char* left, const char* right, bool colon,
                                   const char* footer, int textScale, bool rightHasTenths) {
  drawFixedEyes(fb);

  // The eyes are solid just like the normal face. Digits are knocked out in black,
  // so they are literally inside the same eye shapes rather than inside new frames.
  auto drawKnockoutText = [&](float cx, const char* text) {
    const int width = FrameBuffer::textWidth(text, textScale);
    const int x = static_cast<int>(std::lround(cx - width / 2.0f));
    const int y = static_cast<int>(std::lround(kEyeY - (7.0f * textScale) / 2.0f));
    fb.drawText(x, y, text, textScale, false);
  };
  drawKnockoutText(kLeftEyeX, left);
  drawKnockoutText(kRightEyeX, right);

  if (rightHasTenths && textScale == 1) {
    // The right eye contains SSx (seconds + tenths); a small black dot under the gap
    // between the second and third digits makes it read as SS.x on the white eye.
    const int width = FrameBuffer::textWidth(right, textScale);
    const int textX = static_cast<int>(std::lround(kRightEyeX - width / 2.0f));
    fb.fillRect(textX + 11, static_cast<int>(kEyeY) + 6, 2, 2, false);
  }

  if (colon) {
    // The separator lives in the gap between the two original eyes.
    fb.fillRect(63, 25, 2, 2, true);
    fb.fillRect(63, 35, 2, 2, true);
  }
  if (footer && footer[0]) {
    const int footerW = FrameBuffer::textWidth(footer, 1);
    fb.drawText((FrameBuffer::W - footerW) / 2, 53, footer, 1);
  }
}

namespace {
// The number being set blinks (shown 2 parts, hidden 1).
bool editHidden(uint32_t now) { return (now / cfg::kEditBlinkMs) % 3u == 2u; }
}  // namespace

void FaceRenderer::drawClock(FrameBuffer& fb, uint32_t now, const UiView& ui) {
  char left[4], right[4];
  if (ui.editStage != 0) {  // update 38: setting it by touch
    std::snprintf(left, sizeof(left), "%02u", static_cast<unsigned>(ui.editA % 24));
    std::snprintf(right, sizeof(right), "%02u", static_cast<unsigned>(ui.editB % 60));
    const bool hide = editHidden(now);
    drawNumericEyes(fb, ui.editStage == 1 && hide ? "" : left, ui.editStage == 2 && hide ? "" : right, true,
                    ui.editStage == 1 ? "SET HOUR" : "SET MIN", 2);
    return;
  }
  std::snprintf(left, sizeof(left), "%02u", static_cast<unsigned>(ui.clockHour % 24));
  std::snprintf(right, sizeof(right), "%02u", static_cast<unsigned>(ui.clockMinute % 60));
  drawNumericEyes(fb, left, right, true, ui.savedFlash ? "SAVED" : nullptr, 2);
}

// The birthday (Persian calendar): month in the left eye, day in the right, a "/" between.
void FaceRenderer::drawBirthday(FrameBuffer& fb, uint32_t now, const UiView& ui) {
  char left[4] = "--", right[4] = "--";
  const char* footer = "HOLD HEAD: SET";
  if (ui.editStage != 0) {
    std::snprintf(left, sizeof(left), "%d", ui.editA);
    std::snprintf(right, sizeof(right), "%d", ui.editB);
    const bool hide = editHidden(now);
    if (ui.editStage == 1 && hide) left[0] = '\0';
    if (ui.editStage == 2 && hide) right[0] = '\0';
    footer = ui.editStage == 1 ? "MONTH" : "DAY";
  } else if (ui.birthdayMonth >= 1) {
    std::snprintf(left, sizeof(left), "%d", ui.birthdayMonth);
    std::snprintf(right, sizeof(right), "%d", ui.birthdayDay);
    footer = ui.savedFlash ? "SAVED" : "BIRTHDAY";
  }
  drawNumericEyes(fb, left, right, false, footer, 2);
  fb.line(66, 24, 62, 37);  // the "/" of a date, in the gap between the eyes
}

// Asked once after starting up: a small cake, "BIRTHDAY?", and how to answer.
void FaceRenderer::drawBirthdayAsk(FrameBuffer& fb, uint32_t now) {
  BirthdayParty::drawCake(fb, 64, 21, 3, now, true);
  const char* q = "BIRTHDAY?";
  fb.drawText((FrameBuffer::W - FrameBuffer::textWidth(q, 2)) / 2, 27, q, 2);
  const char* hint = "HEAD:YES  BACK:NO";
  fb.drawText((FrameBuffer::W - FrameBuffer::textWidth(hint, 1)) / 2, 54, hint, 1);
}

void FaceRenderer::drawTimerSetup(FrameBuffer& fb, const UiView& ui) {
  char digits[4];
  std::snprintf(digits, sizeof(digits), "%d", ui.setupMinutes);
  const int len = static_cast<int>(std::char_traits<char>::length(digits));
  char left[3] = "0";
  char right[3] = "0";
  if (len == 1) {
    right[0] = digits[0]; right[1] = '\0';
  } else if (len == 2) {
    left[0] = digits[0]; left[1] = '\0';
    right[0] = digits[1]; right[1] = '\0';
  } else {
    left[0] = digits[0]; left[1] = '\0';
    right[0] = digits[1]; right[1] = digits[2]; right[2] = '\0';
  }
  // (update 36: "TIMER" underneath — two numbers alone said nothing; the stopwatch has its line)
  drawNumericEyes(fb, left, right, false, "TIMER", 2);
}

void FaceRenderer::drawStopwatch(FrameBuffer& fb, const UiView& ui) {
  const uint32_t shownMs = ui.stopwatchLapVisible ? ui.stopwatchLapMs : ui.stopwatchElapsedMs;
  const uint32_t totalSeconds = shownMs / 1000u;
  const uint32_t totalMinutes = totalSeconds / 60u;
  const uint32_t seconds = totalSeconds % 60u;
  const uint32_t tenths = (shownMs / 100u) % 10u;
  char left[3], right[4];
  bool showTenths = totalMinutes < 100u;
  if (showTenths) {
    std::snprintf(left, sizeof(left), "%02u", static_cast<unsigned>(totalMinutes));
    std::snprintf(right, sizeof(right), "%02u%u", static_cast<unsigned>(seconds), static_cast<unsigned>(tenths));
  } else {
    const uint32_t hours = totalMinutes / 60u;
    std::snprintf(left, sizeof(left), "%02u", static_cast<unsigned>(hours % 100u));
    std::snprintf(right, sizeof(right), "%02u", static_cast<unsigned>(totalMinutes % 60u));
  }
  const char* footer = ui.stopwatchLapVisible ? "LAP" : (ui.stopwatchRunning ? "RUN" : "STOP");
  drawNumericEyes(fb, left, right, true, footer, 1, showTenths);
}

namespace {
void drawDiePips(FrameBuffer& fb, int cx, int cy, int value) {
  // Black pips are cut out of the solid white eye, preserving the original eye silhouette.
  auto pip = [&](int px, int py) { fb.fillRect(px - 1, py - 1, 3, 3, false); };
  const int lx = cx - 9, rx = cx + 9;
  const int ty = cy - 9, by = cy + 9;
  if (value == 1 || value == 3 || value == 5) pip(cx, cy);
  if (value >= 2) { pip(lx, ty); pip(rx, by); }
  if (value >= 4) { pip(rx, ty); pip(lx, by); }
  if (value == 6) { pip(lx, cy); pip(rx, cy); }
}

void drawCoinMark(FrameBuffer& fb, int cx, int cy, bool heads, bool narrow) {
  // H/T are drawn as black strokes inside the white eye; narrow frames simulate a spinning coin.
  if (narrow) {
    fb.fillRect(cx - 1, cy - 7, 3, 15, false);
    return;
  }
  if (heads) {
    fb.line(cx - 4, cy - 5, cx - 4, cy + 5, false);
    fb.line(cx + 4, cy - 5, cx + 4, cy + 5, false);
    fb.line(cx - 4, cy, cx + 4, cy, false);
  } else {
    fb.hLine(cx - 5, cx + 5, cy - 5, false);
    fb.line(cx, cy - 5, cx, cy + 5, false);
  }
}
}  // namespace

void FaceRenderer::drawDice(FrameBuffer& fb, uint32_t now, const UiView& ui) {
  int leftValue = ui.diceValue;
  int rightValue = ui.diceValue2;
  const uint32_t age = now - ui.toolAnimationStart;
  if (age < cfg::kToolAnimationMs) {
    // two dice tumbling at different speeds
    leftValue = static_cast<int>((age / 75u) % 6u) + 1;
    rightValue = static_cast<int>((age / 95u + 3u) % 6u) + 1;
  }
  drawFixedEyes(fb);
  drawDiePips(fb, static_cast<int>(kLeftEyeX), static_cast<int>(kEyeY), leftValue);
  drawDiePips(fb, static_cast<int>(kRightEyeX), static_cast<int>(kEyeY), rightValue);
}

void FaceRenderer::drawCoinFlip(FrameBuffer& fb, uint32_t now, const UiView& ui) {
  const uint32_t age = now - ui.toolAnimationStart;
  drawFixedEyes(fb);
  if (age < cfg::kToolAnimationMs) {
    const uint32_t frame = age / 70u;
    const bool narrow = (frame % 4u == 0u || frame % 4u == 3u);
    const bool heads = (frame % 2u) == 0u;
    drawCoinMark(fb, static_cast<int>(kLeftEyeX), static_cast<int>(kEyeY), heads, narrow);
    drawCoinMark(fb, static_cast<int>(kRightEyeX), static_cast<int>(kEyeY), heads, narrow);
    return;
  }
  drawCoinMark(fb, static_cast<int>(kLeftEyeX), static_cast<int>(kEyeY), ui.coinHeads, false);
  drawCoinMark(fb, static_cast<int>(kRightEyeX), static_cast<int>(kEyeY), ui.coinHeads, false);
}

void FaceRenderer::drawOverlays(FrameBuffer& fb, uint32_t now, const UiView& ui) {
  if (ui.timerAlert) {
    if ((now / 250u) % 2u == 0u) fb.fillRect(0, 62, FrameBuffer::W, 2);
  } else if (ui.timerProgress >= 0.0f && ui.mode == UiMode::Face) {
    const int w = static_cast<int>(std::lround(clampf(ui.timerProgress, 0.0f, 1.0f) * FrameBuffer::W));
    fb.fillRect(0, 62, w, 2);
  }
  // Update 47: the battery, top left, always (once a battery is measured): 4 bars. Charging: the bars
  // fill up one by one, over and over. Low: it blinks.
  if (ui.batteryBars >= 0 && ui.mode == UiMode::Face) {
    const bool blinkOff = (ui.batteryLow || ui.batteryBars == 0) && !ui.batteryCharging && (now / 500u) % 2u == 1u;
    if (!blinkOff) {
      fb.rect(0, 0, 11, 5);  // small: 12 x 5 pixels with its tip
      fb.fillRect(11, 1, 1, 3);
      int shown = ui.batteryBars;
      if (ui.batteryCharging && shown < 4) shown += static_cast<int>((now / 600u) % static_cast<uint32_t>(5 - shown));
      for (int i = 0; i < shown && i < 4; ++i) fb.fillRect(2 + 2 * i, 1, 1, 3);
    }
  }
}

}  // namespace robot
