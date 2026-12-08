// Peekaboo (update 19): hide behind the hands (or put a hand on the camera), show up again.
#include "TestHarness.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "behavior/BehaviorEngine.h"
#include "config/Config.h"
#include "vision/VisionPipeline.h"
#include "../support/SignalSynth.h"

using namespace robot;

namespace {
enum Cover { kNone, kHands, kDark, kGone };

// A person close to this robot's narrow camera: the head fills a good part of the picture.
struct Room {
  static constexpr int W = 160, H = 120;
  float base[W * H];
  synth::Rng rng{11};
  Room() {
    synth::Rng tex(7);
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) base[y * W + x] = 90.0f + 40.0f * x / W + 20.0f * std::sin(y * 0.2f) + 15.0f * tex.sym();
  }
  void render(uint8_t* out, float hx, Cover cover, float light = 1.0f) {
    const float hy = 55.0f, hr = 30.0f;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        float v = base[y * W + x];
        if (cover != kGone) {
          const float dx = (x - hx) / hr, dy = (y - hy) / (1.2f * hr);
          if (dx * dx + dy * dy <= 1.0f) {
            v = 170.0f;
            if (dy < -0.6f) v = 50.0f;  // hair
            for (int s = -1; s <= 1; s += 2) {
              const float ex = x - (hx + 12.0f * s), ey = y - (hy - 6.0f);
              if (ex * ex + ey * ey <= 16.0f) v = 60.0f;  // eyes
            }
            if (std::fabs(y - (hy + 16.0f)) < 2.0f && std::fabs(x - hx) < 10.0f) v = 90.0f;  // mouth
          } else if (y > hy + 30.0f && std::fabs(x - hx) < 38.0f) {
            v = 40.0f;  // shoulders
          }
          if (cover == kHands && std::fabs(x - hx) < 34.0f && std::fabs(y - hy) < 30.0f)
            v = (static_cast<int>(x - hx + 40.0f) % 8 < 2) ? 150.0f : 205.0f;  // fingers
        }
        if (cover == kDark) v *= 0.12f;
        v = v * light + 3.0f * rng.sym();
        out[y * W + x] = static_cast<uint8_t>(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v));
      }
  }
};

struct Run {
  VisionPipeline vp;
  Room room;
  std::vector<Event> ev;
  uint32_t t = 1000;
  uint8_t img[160 * 120];
  int frameNo = 0;
  bool faces = false;  // the face detector works (sees the face when it isn't covered)

  void frame(float hx, Cover c, bool selfMoving = false, float light = 1.0f) {
    room.render(img, hx, c, light);
    Event out[8];
    int k = vp.processFrame(img, t, selfMoving, out, 8);
    for (int i = 0; i < k; ++i) ev.push_back(out[i]);
    if (std::getenv("PEEKDBG"))
      std::printf("t=%u cov=%d st=%d ref=%d diff=%.2f chg=%.3f pres=%d tx=%.2f ty=%.2f ev=%d\n", t, (int)c,
                  (int)vp.peekaboo().state(), vp.peekaboo().haveRef(), vp.peekaboo().changedShare(),
                  vp.debug().changedRatio, vp.present(), vp.target().x, vp.target().y, k ? (int)out[0].type : -1);
    if (faces && ++frameNo % 3 == 0) {
      FaceObs f;
      int n = 0;
      if (c == kNone) {
        f.cx = hx / 80.0f - 1.0f;
        f.cy = 55.0f / 60.0f - 1.0f;
        f.size = 0.38f;
        f.score = 0.9f;
        n = 1;
      }
      k = vp.onFaces(&f, n, t, out, 8);
      for (int i = 0; i < k; ++i) ev.push_back(out[i]);
    }
    t += 125;
  }
  void arrive() {  // walks in from the side, then sits still
    for (int i = 0; i < 16; ++i) frame(80.0f, kGone);
    for (int i = 0; i < 8; ++i) frame(30.0f + 6.25f * i, kNone);
    for (int i = 0; i < 24; ++i) frame(80.0f, kNone);
  }
  int count(EventType type) const {
    int n = 0;
    for (const Event& e : ev) n += e.type == type;
    return n;
  }
  float last(EventType type) const {
    float v = -1.0f;
    for (const Event& e : ev)
      if (e.type == type) v = e.intensity;
    return v;
  }
};
}  // namespace

TEST(PeekabooHandsOverTheFaceThenBack) {
  Run r;
  r.faces = true;
  r.arrive();
  CHECK(r.vp.present());
  CHECK(r.vp.peekaboo().haveRef());
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kHands);  // 2 s behind the hands
  CHECK(r.count(EventType::PeekHide) == 1);
  for (int i = 0; i < 4; ++i) r.frame(80.0f, kNone);    // peekaboo!
  CHECK(r.count(EventType::PeekReveal) == 1);
  CHECK(r.count(EventType::PeekGiveUp) == 0);
  for (int i = 0; i < 24; ++i) r.frame(80.0f, kNone);   // and again
  for (int i = 0; i < 12; ++i) r.frame(80.0f, kHands);
  for (int i = 0; i < 4; ++i) r.frame(80.0f, kNone);
  CHECK(r.count(EventType::PeekHide) == 2);
  CHECK(r.count(EventType::PeekReveal) == 2);
}

TEST(PeekabooWithoutTheFaceDetectorOnlyTheCamera) {
  // No face detector: hands over the face can't be told from sitting differently, so only a
  // hand on the camera itself is a game — found again by the picture alone.
  Run r;
  r.vp.setRoomLight(0.8f);
  r.arrive();
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kHands);
  for (int i = 0; i < 8; ++i) r.frame(80.0f, kNone);
  CHECK(r.count(EventType::PeekHide) == 0);
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kDark);
  CHECK(r.count(EventType::PeekHide) == 1);
  for (int i = 0; i < 4; ++i) r.frame(80.0f, kNone);
  CHECK(r.count(EventType::PeekReveal) == 1);
}

TEST(PeekabooAHandPassingByIsNotHiding) {
  Run r;
  r.faces = true;
  r.arrive();
  for (int i = 0; i < 4; ++i) r.frame(80.0f, kHands);  // half a second
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kNone);
  CHECK(r.count(EventType::PeekHide) == 0);
}

TEST(PeekabooHandOnTheCamera) {
  Run r;
  r.vp.setRoomLight(0.8f);
  r.arrive();
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kDark);  // dark, but the room light is still on
  CHECK(r.count(EventType::PeekHide) == 1);
  for (int i = 0; i < 4; ++i) r.frame(80.0f, kNone);
  CHECK(r.count(EventType::PeekReveal) == 1);
}

TEST(PeekabooHandOffTheCameraEvenIfYouMoved) {
  // The real robot's log: after the hand came off the camera the picture was not the same as
  // before (you moved a little, the camera re-adjusted) — it's light again, so: found you.
  Run r;
  r.vp.setRoomLight(0.8f);
  r.arrive();
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kDark);
  CHECK(r.count(EventType::PeekHide) == 1);
  for (int i = 0; i < 4; ++i) r.frame(95.0f, kNone, false, 1.3f);  // sitting a bit to the side, brighter
  CHECK(r.count(EventType::PeekReveal) == 1);
}

TEST(PeekabooLightsOffIsNotAGame) {
  Run r;
  r.vp.setRoomLight(0.8f);
  r.arrive();
  r.vp.setRoomLight(0.05f);  // the LDR says the room went dark
  for (int i = 0; i < 24; ++i) r.frame(80.0f, kDark);
  CHECK(r.count(EventType::PeekHide) == 0);
}

TEST(PeekabooGivesUpAfterAWhile) {
  Run r;
  r.faces = true;
  r.arrive();
  for (int i = 0; i < 100; ++i) r.frame(80.0f, kHands);  // 12.5 s
  CHECK(r.count(EventType::PeekHide) == 1);
  CHECK(r.count(EventType::PeekGiveUp) == 1);
  CHECK_NEAR(r.last(EventType::PeekGiveUp), 1.0f, 0.01f);
  for (int i = 0; i < 4; ++i) r.frame(80.0f, kNone);
  CHECK(r.count(EventType::PeekReveal) == 0);  // too late: just there again
}

TEST(PeekabooCalledOffWhenTheRobotIsMoved) {
  Run r;
  r.faces = true;
  r.arrive();
  for (int i = 0; i < 12; ++i) r.frame(80.0f, kHands);
  CHECK(r.count(EventType::PeekHide) == 1);
  r.frame(80.0f, kHands, true);  // picked up
  CHECK(r.count(EventType::PeekGiveUp) == 1);
  CHECK_NEAR(r.last(EventType::PeekGiveUp), 0.0f, 0.01f);
}

TEST(PeekabooNotWithNobodyThere) {
  Run r;
  for (int i = 0; i < 40; ++i) r.frame(80.0f, kGone);
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kDark);
  for (int i = 0; i < 16; ++i) r.frame(80.0f, kGone);
  CHECK(r.count(EventType::PeekHide) == 0);
}

TEST(PeekabooFaceStillSeenIsNotHiding) {
  // Something changes around the face but the detector still sees the face (a cup, turning):
  // not hiding.
  Run r;
  r.faces = true;
  r.arrive();
  for (int i = 0; i < 24; ++i) {
    r.frame(80.0f, kHands);
    FaceObs f;
    f.cx = 0.0f;
    f.cy = -0.08f;
    f.size = 0.38f;
    f.score = 0.9f;
    Event out[8];
    const int k = r.vp.onFaces(&f, 1, r.t, out, 8);
    for (int j = 0; j < k; ++j) r.ev.push_back(out[j]);
  }
  CHECK(r.count(EventType::PeekHide) == 0);
}

// ---- behaviour

namespace {
BehaviorContext noonCtx(uint32_t now) {
  BehaviorContext c;
  c.now = now;
  c.minuteOfDay = 12 * 60;
  c.lightAvailable = true;
  c.brightLong = true;
  return c;
}
}  // namespace

TEST(PeekabooStopsDrawingWaitsAndLaughs) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noonCtx(1000);
  b.debugStartSolo(c.now);
  CHECK(b.solo() != Solo::None);
  c.now += 100;
  b.handle(makeEvent(EventType::PeekHide, c.now, 1.0f, 0.2f, -0.1f), c);
  CHECK(b.solo() == Solo::None);
  CHECK(b.peekWaiting());
  const FaceDirective w = b.face(c.now + 500);
  CHECK(w.expr == Expression::Curious);
  CHECK(w.gazeOverride);
  c.now += 2000;
  b.update(c);
  b.handle(makeEvent(EventType::PeekReveal, c.now, 1.0f, 0.2f, -0.1f), c);
  CHECK(!b.peekWaiting());
  CHECK(b.face(c.now).expr == Expression::Giggle);
  CHECK(b.face(c.now).hopAt == c.now);
  SoundRequest s;
  bool giggle = false;
  while (b.popSound(s)) giggle |= s.id == SoundId::Giggle;
  CHECK(giggle);
}

TEST(PeekabooGiveUpIsALittleSadAndCalledOffIsNothing) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noonCtx(1000);
  b.handle(makeEvent(EventType::PeekHide, c.now, 1.0f), c);
  c.now += 10000;
  b.handle(makeEvent(EventType::PeekGiveUp, c.now, 1.0f), c);
  CHECK(b.face(c.now).expr == Expression::Sad);
  c.now += 3000;
  b.update(c);
  b.handle(makeEvent(EventType::PeekHide, c.now, 1.0f), c);
  b.handle(makeEvent(EventType::PeekGiveUp, c.now, 0.0f), c);
  CHECK(!b.peekWaiting());
  CHECK(b.face(c.now).expr != Expression::Sad);
}

TEST(PeekabooNotWhileAsleep) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noonCtx(1000);
  c.minuteOfDay = 3 * 60;
  c.brightLong = false;
  c.darkLong = true;
  for (int i = 0; i < 2000 && b.activity() != Activity::Sleep; ++i) {
    c.now += 1000;
    b.update(c);
  }
  CHECK(b.activity() == Activity::Sleep);
  b.handle(makeEvent(EventType::PeekHide, c.now, 1.0f), c);
  CHECK(!b.peekWaiting());
}

TEST(PeekabooDetectorMissesAloneAreNotHiding) {
  // The face detector misses the face for a few seconds, but nothing in the picture changed.
  Run r;
  r.faces = true;
  r.arrive();
  for (int i = 0; i < 40; ++i) {
    r.room.render(r.img, 80.0f, kNone);
    Event out[8];
    int k = r.vp.processFrame(r.img, r.t, false, out, 8);
    for (int j = 0; j < k; ++j) r.ev.push_back(out[j]);
    FaceObs none;
    k = r.vp.onFaces(&none, 0, r.t, out, 8);
    for (int j = 0; j < k; ++j) r.ev.push_back(out[j]);
    r.t += 125;
  }
  CHECK(r.count(EventType::PeekHide) == 0);
}
