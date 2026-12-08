// Face renderer smoke tests (spec §1).
#include "TestHarness.h"
#include <cmath>

#include "config/Config.h"
#include "display/FaceRenderer.h"

using namespace robot;

namespace {
int litPixels(const FrameBuffer& fb) {
  int n = 0;
  for (int y = 0; y < FrameBuffer::H; ++y)
    for (int x = 0; x < FrameBuffer::W; ++x) n += fb.getPixel(x, y) ? 1 : 0;
  return n;
}
int settle(FaceRenderer& r, FaceInput in, FrameBuffer& fb, uint32_t& t) {
  for (int i = 0; i < 30; ++i) r.render(t += 33, in, fb);
  return litPixels(fb);
}
}  // namespace

TEST(EveryExpressionDraws) {
  for (int e = 0; e < static_cast<int>(Expression::Count); ++e) {
    FaceRenderer r;
    FrameBuffer fb;
    uint32_t t = 1;
    r.begin(5, t);
    FaceInput in;
    in.expr = static_cast<Expression>(e);
    CHECK(settle(r, in, fb, t) > 30);
  }
}

TEST(SleepingFaceIsSmall) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  const int awake = settle(r, in, fb, t);
  in.expr = Expression::Sleeping;
  const int asleep = settle(r, in, fb, t);
  CHECK(asleep < awake / 4);
}

TEST(ClockAndTimerScreens) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  in.ui.mode = UiMode::Clock;
  in.ui.clockHour = 8;
  in.ui.clockMinute = 45;
  CHECK(settle(r, in, fb, t) > 100);
  in.ui.mode = UiMode::TimerSetup;
  in.ui.setupMinutes = 25;
  CHECK(settle(r, in, fb, t) > 100);
}


TEST(TimeAndChanceToolsUseTheOriginalFixedEyeSilhouette) {
  auto renderMode = [](UiMode mode, UiView ui, FrameBuffer& fb) {
    FaceRenderer r;
    uint32_t t = 1;
    r.begin(5, t);
    FaceInput in;
    in.ui = ui;
    in.ui.mode = mode;
    in.ui.toolAnimationStart = 1;
    in.ui.toolResultVisible = true;
    for (int i = 0; i < 30; ++i) r.render(t += 33, in, fb);
  };

  UiView ui;
  ui.clockHour = 8;
  ui.clockMinute = 45;
  FrameBuffer clock;
  renderMode(UiMode::Clock, ui, clock);
  CHECK(clock.getPixel(23, 28));
  CHECK(clock.getPixel(56, 28));
  CHECK(clock.getPixel(71, 28));
  CHECK(clock.getPixel(104, 28));
  CHECK(!clock.getPixel(29, 23));  // the '0' is knocked out inside the left eye

  ui.setupMinutes = 25;
  FrameBuffer timer;
  renderMode(UiMode::TimerSetup, ui, timer);
  CHECK(timer.getPixel(23, 28));
  CHECK(timer.getPixel(71, 28));
  CHECK(!timer.getPixel(35, 23));  // the '2' is knocked out inside the left eye
  {  // update 36: "TIMER" written underneath, like the stopwatch's line
    int footer = 0;
    for (int y = 53; y < 61; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x) footer += timer.getPixel(x, y) ? 1 : 0;
    CHECK(footer > 20);
  }

  ui.stopwatchElapsedMs = 12340;
  ui.stopwatchRunning = true;
  FrameBuffer stopwatch;
  renderMode(UiMode::Stopwatch, ui, stopwatch);
  CHECK(stopwatch.getPixel(23, 28));
  CHECK(stopwatch.getPixel(71, 28));

  ui.diceValue = 5;
  FrameBuffer dice;
  renderMode(UiMode::Dice, ui, dice);
  CHECK(dice.getPixel(23, 28));
  CHECK(!dice.getPixel(40, 28));  // center pip is black inside the white eye
  CHECK(dice.getPixel(71, 28));

  ui.coinHeads = true;
  FrameBuffer coin;
  renderMode(UiMode::CoinFlip, ui, coin);
  CHECK(coin.getPixel(23, 28));
  CHECK(!coin.getPixel(40, 28));  // H crossbar is cut into the same eye
  CHECK(coin.getPixel(71, 28));
}

TEST(ChanceToolIdleScreensAreVisible) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;

  auto countFooterPixels = [&]() {
    int count = 0;
    for (int y = 53; y < 61; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x)
        count += fb.getPixel(x, y) ? 1 : 0;
    return count;
  };

  in.ui.mode = UiMode::Face;
  settle(r, in, fb, t);
  const int faceFooterPixels = countFooterPixels();

  in.ui.mode = UiMode::Dice;
  in.ui.toolResultVisible = false;
  settle(r, in, fb, t);
  const int diceFooterPixels = countFooterPixels();
  CHECK(diceFooterPixels > faceFooterPixels);

  in.ui.mode = UiMode::CoinFlip;
  settle(r, in, fb, t);
  const int coinFooterPixels = countFooterPixels();
  CHECK(coinFooterPixels > faceFooterPixels);
}

TEST(StopwatchDiceAndCoinScreensRender) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;

  in.ui.mode = UiMode::Stopwatch;
  in.ui.stopwatchElapsedMs = 12340;
  in.ui.stopwatchRunning = true;
  CHECK(settle(r, in, fb, t) > 100);

  in.ui.mode = UiMode::Dice;
  in.ui.toolResultVisible = true;
  in.ui.toolAnimationStart = t;
  in.ui.diceValue = 5;
  CHECK(settle(r, in, fb, t) > 100);

  in.ui.mode = UiMode::CoinFlip;
  in.ui.toolAnimationStart = t;
  in.ui.coinHeads = false;
  CHECK(settle(r, in, fb, t) > 50);
}

TEST(TimerBarShrinks) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  in.ui.timerProgress = 1.0f;
  settle(r, in, fb, t);
  CHECK(fb.getPixel(127, 63));
  in.ui.timerProgress = 0.25f;
  settle(r, in, fb, t);
  CHECK(fb.getPixel(10, 63));
  CHECK(!fb.getPixel(100, 63));
}

TEST(BounceLandsOnTheBeat) {
  // A real beat every 500 ms (120 BPM) from t = 1000: after a moment the eyes are at their
  // lowest (sin = 1) on every beat (shown kBounceLeadMs early for the display's own delay).
  FaceRenderer r;
  FrameBuffer fb;
  FaceInput in;
  in.expr = Expression::Excited;
  in.bounceBpm = 120.0f;
  in.bounceBeatAt = 1000;
  in.bounceAmp = 3.0f;
  uint32_t t = 0;
  float worst = 1.0f;
  for (int i = 0; i < 300; ++i) {
    t += 10;
    r.render(t, in, fb);
    const uint32_t shown = t + cfg::kBounceLeadMs;
    if (t > 2000 && shown >= 1000 && (shown - 1000) % 500 == 0) {
      const float v = std::sin(r.bouncePhase());
      worst = v < worst ? v : worst;
    }
  }
  CHECK(worst > 0.95f);
}

TEST(BounceDoublesOnASharedBeat) {
  // 60 → 120 → 60 BPM with real beats every second from t = 1000: the speed changes only on a
  // beat both speeds share, so the eyes never jump, and they keep landing on the beats.
  FaceRenderer r;
  FrameBuffer fb;
  FaceInput in;
  in.expr = Expression::Excited;
  in.bounceBeatAt = 1000;
  in.bounceAmp = 3.0f;
  uint32_t t = 0;
  float worst = 1.0f, biggestStep = 0.0f, prev = 0.0f;
  for (int i = 0; i < 1500; ++i) {
    t += 10;
    in.bounceBpm = (t >= 5230 && t < 10370) ? 120.0f : 60.0f;  // changes asked for mid-bounce
    r.render(t, in, fb);
    const float ph = r.bouncePhase();
    if (t > 2000) {
      float step = ph - prev;
      if (step < 0.0f) step += 2.0f * 3.14159265f;
      biggestStep = step > biggestStep ? step : biggestStep;
    }
    prev = ph;
    const uint32_t shown = t + cfg::kBounceLeadMs;
    const uint32_t every = in.bounceBpm > 100.0f ? 500 : 1000;
    if (t > 2000 && (t < 5230 || t > 6300) && (t < 10370 || t > 11500) && (shown - 1000) % every == 0) {
      const float v = std::sin(ph);
      worst = v < worst ? v : worst;
    }
  }
  CHECK(worst > 0.95f);          // on the beat at both speeds, right after each change too
  CHECK(biggestStep < 0.2f);     // 120 BPM moves 0.126 per 10 ms: no jumps
}


TEST(LeansBackWhenSomeoneIsTooClose) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  const int normal = settle(r, in, fb, t);
  in.leanBackAt = t;
  for (int i = 0; i < 12; ++i) r.render(t += 33, in, fb);  // 0.4 s in: leaned back
  const int leaned = litPixels(fb);
  CHECK(leaned < normal * 0.75f);
  for (int i = 0; i < 40; ++i) r.render(t += 33, in, fb);  // 1.7 s: back to normal
  CHECK(std::abs(litPixels(fb) - normal) < normal / 20);
}
