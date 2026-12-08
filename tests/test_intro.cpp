// "Hello, world" birth animation.
#include "Robot.h"
#include "TestHarness.h"
#include "display/IntroAnimation.h"

using namespace robot;

namespace {
int lit(const FrameBuffer& fb) {
  int n = 0;
  for (int y = 0; y < FrameBuffer::H; ++y)
    for (int x = 0; x < FrameBuffer::W; ++x) n += fb.getPixel(x, y) ? 1 : 0;
  return n;
}
}  // namespace

TEST(IntroCuesInOrderAndEnds) {
  IntroAnimation a;
  a.start(1000);
  IntroCue all[16];
  int n = 0;
  for (uint32_t t = 1000; t <= 1000 + IntroAnimation::kDurationMs + 50; t += 10) {
    IntroCue c[4];
    const int k = a.poll(t, c, 4);
    for (int i = 0; i < k && n < 16; ++i) all[n++] = c[i];
  }
  CHECK(n == 8);
  CHECK(all[0] == IntroCue::Heartbeat);
  CHECK(all[4] == IntroCue::Bang);
  CHECK(all[7] == IntroCue::Joy);
  CHECK(!a.active());
}

TEST(IntroDrawsEveryScene) {
  IntroAnimation a;
  a.start(0);
  FrameBuffer fb;
  // typing, collapse, heartbeat, bang, closed eyes, sleepy, pop, look, joy, settled
  const uint32_t ts[] = {1500, 2300, 3320, 4100, 4900, 5900, 7000, 7600, 9000, 10850};
  for (uint32_t t : ts) {
    a.render(t, fb);
    CHECK(lit(fb) > 3);
  }
  a.render(100, fb);
  CHECK(lit(fb) == 0);  // starts from a black screen
}

TEST(RobotPlaysIntroThenFace) {
  Robot r;
  r.begin(0, 7);
  r.playIntro(0);
  bool sound = false;
  bool buzz = false;
  uint32_t t = 0;
  for (; t < IntroAnimation::kDurationMs + 500; t += 10) {
    r.tick(t, 12 * 3600);
    SoundRequest s;
    while (r.popSound(s)) sound = true;
    if (r.hapticDuty() > 0) buzz = true;
  }
  CHECK(sound);
  CHECK(buzz);
  CHECK(!r.introActive());
  r.render(t);
  CHECK(lit(r.frame()) > 100);  // the normal face is back
}
