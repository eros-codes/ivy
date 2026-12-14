// Copying the person's head and smile (update 19).
#include "TestHarness.h"

#include <cmath>
#include <vector>

#include "behavior/BehaviorEngine.h"
#include "config/Config.h"
#include "display/FaceRenderer.h"
#include "vision/FaceMimic.h"
#include "vision/VisionPipeline.h"
#include "../support/SignalSynth.h"

using namespace robot;

namespace {
// A face in the camera picture (image coordinates -1..1, not mirrored). angleDeg: the line of
// the eyes turned (in pixels, so the 4:3 picture is taken into account); + = image-left eye lower.
FaceObs face(float angleDeg = 0.0f, float noseDx = 0.0f, float noseDy = 0.0f, float mouthW = 1.0f) {
  const float a = angleDeg * 3.14159265f / 180.0f;
  // in "width units" (y × 0.75), centred on the face
  const float px[5] = {-0.2f, -0.12f * mouthW, 0.0f + noseDx, 0.2f, 0.12f * mouthW};
  const float py[5] = {-0.12f, 0.15f, 0.02f + noseDy, -0.12f, 0.15f};
  FaceObs f;
  f.cx = 0.0f;
  f.cy = -0.1f;
  f.size = 0.6f;
  f.score = 0.9f;
  f.marks = true;
  for (int i = 0; i < 5; ++i) {
    // rotate so that a positive angle puts the image-left eye (x < 0) lower (y larger)
    const float x = px[i] * std::cos(a) + py[i] * std::sin(a);
    const float y = -px[i] * std::sin(a) + py[i] * std::cos(a);
    f.mx[i] = x;
    f.my[i] = (y - 0.075f) / 0.75f;
  }
  return f;
}

struct Feed {
  FaceMimic m;
  std::vector<Event> ev;
  uint32_t t = 1000;
  void see(const FaceObs& f) {
    Event out[4];
    const int k = m.onFace(f, t, out, 4);
    for (int i = 0; i < k; ++i) ev.push_back(out[i]);
    t += 370;  // ~2.7 faces a second
  }
  int smiles(float v) const {
    int n = 0;
    for (const Event& e : ev) n += e.type == EventType::Smile && std::fabs(e.intensity - v) < 0.01f;
    return n;
  }
};
}  // namespace

TEST(MimicStraightFaceIsStraight) {
  Feed f;
  for (int i = 0; i < 8; ++i) f.see(face());
  CHECK_NEAR(f.m.pose().roll, 0.0f, 0.01f);
  CHECK_NEAR(f.m.pose().yaw, 0.0f, 0.01f);
  CHECK_NEAR(f.m.pose().pitch, 0.0f, 0.01f);
}

TEST(MimicTiltIsCopiedLikeAMirror) {
  // The camera faces the user: the image-left eye is the user's right eye. Lower it (head tilted
  // to the user's right) → in the mirror the right side is lower → roll > 0.
  Feed f;
  f.see(face(20.0f));
  CHECK(f.m.pose().roll > 0.5f);
  f.see(face(-20.0f));
  CHECK(f.m.pose().roll < -0.5f);
  f.see(face(4.0f));  // a little: stays straight
  CHECK_NEAR(f.m.pose().roll, 0.0f, 0.01f);
}

TEST(MimicTurnIsCopiedLikeAMirror) {
  // Nose to the image left = the user turned to their right → in the mirror: to the right.
  Feed f;
  f.see(face(0.0f, -0.09f));
  CHECK(f.m.pose().yaw > 0.4f);
  f.see(face(0.0f, 0.09f));
  CHECK(f.m.pose().yaw < -0.4f);
}

TEST(MimicLooksDownAfterLearningTheUsualFace) {
  Feed f;
  for (int i = 0; i < 8; ++i) f.see(face());
  f.see(face(0.0f, 0.0f, 0.05f));  // nose lower: looking down
  CHECK(f.m.pose().pitch > 0.3f);
  f.see(face(0.0f, 0.0f, -0.05f));
  CHECK(f.m.pose().pitch < -0.3f);
}

TEST(MimicSmileStartsAndEnds) {
  Feed f;
  for (int i = 0; i < 8; ++i) f.see(face());
  for (int i = 0; i < 4; ++i) f.see(face(0.0f, 0.0f, 0.0f, 1.3f));
  CHECK(f.m.smiling());
  CHECK(f.smiles(1.0f) == 1);
  for (int i = 0; i < 4; ++i) f.see(face());
  CHECK(!f.m.smiling());
  CHECK(f.smiles(0.0f) == 1);
}

TEST(MimicNoSmileFromWobblyPoints) {
  Feed f;
  synth::Rng rng(4);
  for (int i = 0; i < 80; ++i) f.see(face(2.0f * rng.sym(), 0.01f * rng.sym(), 0.01f * rng.sym(), 1.0f + 0.04f * rng.sym()));
  CHECK(f.smiles(1.0f) == 0);
}

TEST(MimicSmileOnlyOnAFaceTurnedToIt) {
  Feed f;
  for (int i = 0; i < 8; ++i) f.see(face());
  for (int i = 0; i < 4; ++i) f.see(face(0.0f, -0.09f, 0.0f, 1.3f));  // turned away (and wider)
  CHECK(!f.m.smiling());
}

TEST(MimicSmileEndsWhenTheFaceIsGone) {
  Feed f;
  for (int i = 0; i < 8; ++i) f.see(face());
  for (int i = 0; i < 3; ++i) f.see(face(0.0f, 0.0f, 0.0f, 1.3f));
  CHECK(f.m.smiling());
  Event out[2];
  CHECK(f.m.noFace(f.t + 2000, out, 2) == 1);
  CHECK(!f.m.smiling());
}

// ---- update 53.2: by time, and the usual mouth remembered

TEST(MimicSmileOnArrivalIsSeenWithAUsualMouthRemembered) {
  Feed f;
  f.m.remember(0.6f);  // face(): mouth 0.24 / eyes 0.4 — remembered from before
  f.see(face(0.0f, 0.0f, 0.0f, 1.3f));  // arrives smiling
  f.see(face(0.0f, 0.0f, 0.0f, 1.3f));
  CHECK(f.m.smiling());
  CHECK(f.smiles(1.0f) == 1);
}

TEST(MimicWithoutAMemoryASmileOnArrivalBecomesTheUsual) {  // (why the memory is needed)
  Feed f;
  for (int i = 0; i < 8; ++i) f.see(face(0.0f, 0.0f, 0.0f, 1.3f));
  CHECK(!f.m.smiling());
}

TEST(MimicWarmsUpByTimeWithASlowDetector) {
  Feed f;
  Event out[4];
  // one face a second (face detection squeezed): up-down after 2 s, not after 6 faces
  for (int i = 0; i < 3; ++i) {
    f.m.onFace(face(), f.t, out, 4);
    f.t += 1000;
  }
  f.m.onFace(face(0.0f, 0.0f, 0.05f), f.t, out, 4);
  CHECK(f.m.pose().pitch > 0.3f);
}

TEST(MimicANeverEndingSmileBecomesTheUsualFace) {
  Feed f;
  f.m.remember(0.45f);  // a wrong memory: everyone looks "smiling" against it
  for (int i = 0; i < 4; ++i) f.see(face());
  CHECK(f.m.smiling());
  for (int i = 0; i < 60; ++i) f.see(face());  // 22 s of the same face
  CHECK(!f.m.smiling());
  CHECK_NEAR(f.m.rememberNow(), 0.6f, 0.03f);  // learned it instead
}

TEST(MimicRemembersTheUsualMouthItLearned) {
  Feed f;
  CHECK(f.m.rememberNow() == 0.0f);
  for (int i = 0; i < 8; ++i) f.see(face());
  CHECK_NEAR(f.m.rememberNow(), 0.6f, 0.02f);
  f.m.reset();  // a reset keeps it
  CHECK_NEAR(f.m.rememberNow(), 0.6f, 0.02f);
}

TEST(MimicNeedsThePoints) {
  Feed f;
  FaceObs o = face(20.0f);
  o.marks = false;
  f.see(o);
  CHECK(f.ev.empty());
}

// ---- behaviour: copies when it has time for you, not while busy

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

TEST(BehaviorCopiesTheHeadWhenIdle) {
  BehaviorEngine b;
  b.begin(0, 1);
  b.setCameraGreetings(false);  // (update 55.3: a first face gets a hello first)
  BehaviorContext c = noonCtx(1000);
  b.handle(makeEvent(EventType::FaceSeen, c.now, 0.5f), c);
  b.handle(makeEvent(EventType::FacePose, c.now, 0.7f, -0.4f, 0.2f), c);
  FaceDirective d = b.face(c.now);
  CHECK_NEAR(d.headRoll, 0.7f, 0.001f);
  CHECK_NEAR(d.headYaw, -0.4f, 0.001f);
  CHECK_NEAR(d.headPitch, 0.2f, 0.001f);
  c.now += cfg::kMimicFreshMs + 100;  // nothing new: back to its own pose
  CHECK_NEAR(b.face(c.now).headRoll, 0.0f, 0.001f);
}

TEST(BehaviorSmilesBack) {
  BehaviorEngine b;
  b.begin(0, 1);
  b.setCameraGreetings(false);  // (update 55.3: a first face gets a hello first)
  BehaviorContext c = noonCtx(1000);
  b.handle(makeEvent(EventType::FaceSeen, c.now, 0.5f), c);
  b.handle(makeEvent(EventType::Smile, c.now, 1.0f), c);
  b.handle(makeEvent(EventType::FacePose, c.now, 0.0f), c);
  CHECK(b.face(c.now).expr == Expression::Happy);
  b.handle(makeEvent(EventType::Smile, c.now, 0.0f), c);
  CHECK(b.face(c.now).expr != Expression::Happy);
}

TEST(BehaviorDoesNotCopyWhileBusy) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noonCtx(1000);
  b.debugStartSolo(c.now);
  b.handle(makeEvent(EventType::Smile, c.now, 1.0f), c);
  b.handle(makeEvent(EventType::FacePose, c.now, 0.7f), c);
  const FaceDirective d = b.face(c.now);
  CHECK_NEAR(d.headRoll, 0.0f, 0.001f);
  CHECK(b.solo() != Solo::None);
}

TEST(RendererTiltsTheEyes) {
  auto eyeRowCentre = [](const FrameBuffer& fb, int x0, int x1) {
    float sum = 0.0f;
    int n = 0;
    for (int y = 0; y < FrameBuffer::H; ++y)
      for (int x = x0; x < x1; ++x)
        if (fb.getPixel(x, y)) {
          sum += y;
          ++n;
        }
    return n ? sum / n : 0.0f;
  };
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  in.headRoll = 1.0f;
  for (int i = 0; i < 30; ++i) r.render(t += 33, in, fb);
  // the right eye (as seen on the screen) is lower than the left one
  CHECK(eyeRowCentre(fb, 64, 128) > eyeRowCentre(fb, 0, 64) + 6.0f);
}
