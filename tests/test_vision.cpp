// Vision (update 15): the robot's own movement, light, and people kept apart.
#include <cmath>
#include <initializer_list>
#include <vector>

#include "../support/SignalSynth.h"
#include "TestHarness.h"
#include "config/Config.h"
#include "sensing/ImuClassifier.h"
#include "vision/VisionPipeline.h"

using namespace robot;

namespace {

struct Run {
  VisionPipeline vp;
  synth::SceneSynth scene;
  std::vector<Event> events;
  uint32_t t = 1000;
  uint8_t img[160 * 120];

  void frame(bool person, float px, float py, float light = 1.0f, float camX = 0.0f, float camY = 0.0f,
             bool selfMoving = false, float halfLight = 1.0f) {
    scene.render(img, person, px, py, light, 3.0f, camX, camY, halfLight);
    Event ev[8];
    const int k = vp.processFrame(img, t, selfMoving, ev, 8);
    for (int i = 0; i < k; ++i) events.push_back(ev[i]);
    t += 125;  // 8 frames per second, like the robot
  }
  void face(float cx, float cy, float size = 0.2f) {
    FaceObs f;
    f.cx = cx;
    f.cy = cy;
    f.size = size;
    f.score = 0.9f;
    Event ev[8];
    const int k = vp.onFaces(&f, 1, t, ev, 8);
    for (int i = 0; i < k; ++i) events.push_back(ev[i]);
  }
  int count(EventType type) const {
    int n = 0;
    for (const Event& e : events) n += e.type == type;
    return n;
  }
  int personEvents() const { return count(EventType::PersonAppeared) + count(EventType::PersonMoved); }
};

}  // namespace

TEST(VisionStaticRoomIsQuiet) {
  Run r;
  for (int i = 0; i < 80; ++i) r.frame(false, 0, 0);
  CHECK(r.personEvents() == 0);
  CHECK(!r.vp.present());
}

TEST(VisionSeesSomeoneComeInOnTheRightSide) {
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 8; ++i) r.frame(true, 30.0f + 4.0f * i, 70.0f);  // walks in on the image's left
  CHECK(r.count(EventType::PersonAppeared) == 1);
  const Event& e = r.events.front();
  CHECK(e.dirX > 0.0f);  // image left = the robot's right on screen (mirrored)
  CHECK(r.vp.target().valid && r.vp.target().x < 0.0f);
  CHECK(r.vp.target().y < 0.1f);  // aimed at the head, not the belly
}

TEST(VisionIgnoresLightSwitchedOnAndOff) {
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (float light : {0.5f, 0.55f, 0.6f, 1.4f, 1.3f, 1.2f, 1.0f, 0.7f})
    for (int i = 0; i < 6; ++i) r.frame(false, 0, 0, light);
  CHECK(r.personEvents() == 0);
}

TEST(VisionIgnoresALampOnOneSide) {
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0, 1.0f, 0, 0, false, 1.6f);
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  CHECK(r.personEvents() == 0);
}

TEST(VisionDeskKnockIsNotAPerson) {
  // The desk is knocked: the camera shakes for half a second. Nothing told the robot (no IMU
  // hint): it has to see for itself that the whole picture moved together.
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  const float shake[] = {3.0f, -2.2f, 1.6f, -1.0f, 0.6f, -0.3f, 0.0f};
  for (int rep = 0; rep < 4; ++rep) {
    for (float s : shake) r.frame(false, 0, 0, 1.0f, s, 0.6f * s);
    for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  }
  CHECK(r.personEvents() == 0);
}

TEST(VisionSlowSlideIsNotAPerson) {
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0, 1.0f, 0.7f * i, 0.0f);  // the robot slides
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0, 1.0f, 11.2f, 0.0f);
  CHECK(r.personEvents() == 0);
}

TEST(VisionOwnMovementKeepsThePersonInPlace) {
  // Someone sits still in front of the robot (face seen); the robot is pushed 8 px to the side.
  // The person didn't move: in the picture they are now 8 px the other way, and the robot
  // keeps looking at them — no "someone moved", no surprise.
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(true, 60.0f, 70.0f);
  r.face(-0.25f, -0.2f);
  const float x0 = r.vp.target().x;
  r.events.clear();
  for (int i = 1; i <= 8; ++i) r.frame(true, 60.0f, 70.0f, 1.0f, static_cast<float>(i), 0.0f, true);
  for (int i = 0; i < 4; ++i) r.frame(true, 60.0f, 70.0f, 1.0f, 8.0f, 0.0f);
  CHECK(r.personEvents() == 0);
  // camera 8 px right → the person 8 px left = 0.1 in image units
  CHECK_NEAR(r.vp.target().x, x0 - 0.1f, 0.04f);
}

TEST(VisionMotorBuzzIsNotAPerson) {
  Run r;
  synth::Rng jitter(5);
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int rep = 0; rep < 3; ++rep) {
    for (int i = 0; i < 8; ++i) r.frame(false, 0, 0, 1.0f, 1.5f * jitter.sym(), 1.5f * jitter.sym(), true);
    for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  }
  CHECK(r.personEvents() == 0);
}

TEST(VisionStillPersonStopsCountingAsMotion) {
  // When the user stops moving the robot calms down: a motionless person makes no motion.
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 8; ++i) r.frame(true, 40.0f + 6.0f * i, 70.0f);
  // (the eyes may still finish their step to where the person stopped: ~1 s)
  for (int i = 0; i < 12; ++i) r.frame(true, 82.0f, 70.0f);
  r.events.clear();
  for (int i = 0; i < 16; ++i) r.frame(true, 82.0f, 70.0f);
  CHECK(r.count(EventType::PersonMoved) == 0);
  CHECK(r.vp.present());
}

TEST(VisionFaceWinsOverAWavingHand) {
  // A face on the left; then something moves on the far right (a hand, a cat): the eyes stay
  // on the face, but the robot does notice that something is going on.
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(true, 40.0f, 70.0f);
  r.face(-0.5f, -0.25f);
  r.events.clear();
  for (int i = 0; i < 6; ++i) {
    r.frame(true, 40.0f, 70.0f);
    if (i % 3 == 0) r.face(-0.5f, -0.25f);
  }
  // a second, smaller thing moving on the right
  synth::SceneSynth other(9);
  for (int i = 0; i < 6; ++i) {
    r.scene.render(r.img, true, 40.0f, 70.0f, 1.0f);
    for (int y = 20; y < 50; ++y)
      for (int x = 120 + 3 * i; x < 132 + 3 * i && x < 160; ++x) r.img[y * 160 + x] = static_cast<uint8_t>(200 - 20 * (i % 2));
    Event ev[8];
    const int k = r.vp.processFrame(r.img, r.t, false, ev, 8);
    for (int j = 0; j < k; ++j) r.events.push_back(ev[j]);
    r.t += 125;
    if (i % 3 == 0) r.face(-0.5f, -0.25f);
  }
  CHECK(r.vp.target().x < -0.3f);         // still on the face
  CHECK(r.count(EventType::PersonMoved) >= 1);  // but it noticed
  for (const Event& e : r.events)
    if (e.type == EventType::PersonMoved) CHECK(e.dirX > 0.3f);  // every look goes to the face (mirrored: right)
}

TEST(VisionFaceAndMotionUseOneGazeMapping) {
  // The same spot in the picture means the same eye direction, face or motion.
  CHECK_NEAR(VisionPipeline::gazeX(-0.4f), 0.4f * cfg::kVisionGazeGainX, 1e-4f);
  CHECK_NEAR(VisionPipeline::gazeX(0.9f), -1.0f, 1e-4f);
  CHECK_NEAR(VisionPipeline::gazeY(0.3f), 0.3f * cfg::kVisionGazeGainY, 1e-4f);
}

TEST(VisionPersonLeavesAfterTheTimeout) {
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 8; ++i) r.frame(true, 30.0f + 4.0f * i, 70.0f);
  CHECK(r.vp.present());
  Event ev[2];
  CHECK(r.vp.update(r.t + cfg::kPresenceTimeoutMs - 2000, ev, 2) == 0);
  CHECK(r.vp.update(r.t + cfg::kPresenceTimeoutMs + 1000, ev, 2) == 1 && ev[0].type == EventType::PersonLeft);
  CHECK(!r.vp.present());
}

TEST(ImuTellsTheCameraTheRobotMoved) {
  // At rest: still. A knock on the desk or a push: moving, for a short moment after it too.
  // The vibration motor: moving.
  ImuClassifier imu(200.0f);
  Event ev[4];
  uint32_t t = 0;
  synth::Rng noise(4);
  for (int i = 0; i < 600; ++i, t += 5) imu.push(0.002f * noise.sym(), 0.002f * noise.sym(), 1.0f, t, ev, 4);
  CHECK(!imu.moving(t));
  for (int i = 0; i < 6; ++i, t += 5) imu.push(0.15f, 0.0f, 1.0f, t, ev, 4);  // a push
  CHECK(imu.moving(t));
  for (int i = 0; i < 200; ++i, t += 5) imu.push(0.002f * noise.sym(), 0.0f, 1.0f, t, ev, 4);
  CHECK(!imu.moving(t));
  imu.setMotorActive(true, t);
  imu.push(0.0f, 0.0f, 1.0f, t, ev, 4);
  CHECK(imu.moving(t));
}

TEST(VisionWithAnImuNeverTakesMovementForCameraShake) {
  // On the robot the IMU says when the camera moves. Then a big coherent movement in the
  // picture (someone close, filling it) is a movement, not the camera — it must be seen.
  Run r;
  r.vp.setImageEgo(false);
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 6; ++i) r.frame(false, 0, 0, 1.0f, 3.0f * (i % 2), 0.0f);  // the whole picture moves
  CHECK(r.personEvents() >= 1);
  CHECK(!r.vp.debug().suppressed);
  // …and when the IMU does say so, it is ignored as before
  Run q;
  q.vp.setImageEgo(false);
  for (int i = 0; i < 16; ++i) q.frame(false, 0, 0);
  // (the robot keeps the hint up a little after the shake — kSelfMotionTailMs — so the
  // step back to rest is inside it too)
  for (int i = 0; i < 7; ++i) q.frame(false, 0, 0, 1.0f, 3.0f * (i % 2), 0.0f, true);
  for (int i = 0; i < 4; ++i) q.frame(false, 0, 0);
  CHECK(q.personEvents() == 0);
}

TEST(VisionWalkingPersonIsFollowedToWhereTheyStop) {
  // Update 23 (no face detector): someone in a plain shirt walks across the picture and stops.
  // Their shirt only changes at its two edges; both edges are the same person, and the eyes end
  // up on them — not halfway, where the last movement was smoothed to.
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  float worst = 0.0f;
  for (int i = 0; i <= 10; ++i) {
    const float px = 30.0f + 10.0f * i;
    r.frame(true, px, 70.0f);
    if (i >= 3) worst = std::fmax(worst, std::fabs(r.vp.target().x - (px / 80.0f - 1.0f)));
  }
  CHECK(worst < 0.3f);  // never far behind while walking
  for (int i = 0; i < 12; ++i) r.frame(true, 130.0f, 70.0f);
  CHECK(r.vp.target().valid);
  CHECK_NEAR(r.vp.target().x, 130.0f / 80.0f - 1.0f, 0.12f);
  // the behaviour heard where they ended up
  float lastX = 0.0f;
  for (const Event& e : r.events)
    if (e.type == EventType::PersonMoved) lastX = e.dirX;
  CHECK_NEAR(lastX, VisionPipeline::gazeX(r.vp.target().x), 0.15f);
}

TEST(VisionSomeoneWalkingOutLeavesAtOnce) {
  // Update 23: walking out of the picture is leaving — not "nobody moved for 3 minutes".
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i < 6; ++i) r.frame(true, 80.0f, 70.0f + (i % 2));  // here, moving a little
  CHECK(r.vp.present());
  for (int i = 0; i <= 10; ++i) r.frame(true, 80.0f + 10.0f * i, 70.0f);  // walks out on the image's right
  r.events.clear();
  for (int i = 0; i < 24; ++i) r.frame(false, 0, 0);  // 3 s of empty room
  CHECK(r.count(EventType::PersonLeft) == 1);
  CHECK(!r.vp.present());
  for (const Event& e : r.events)
    if (e.type == EventType::PersonLeft) {
      CHECK(e.intensity > 0.5f);
      CHECK(e.dirX * VisionPipeline::gazeX(1.0f) > 0.3f);  // towards where they went
    }
}

TEST(VisionStoppingInsideThePictureIsNotLeaving) {
  Run r;
  for (int i = 0; i < 16; ++i) r.frame(false, 0, 0);
  for (int i = 0; i <= 6; ++i) r.frame(true, 40.0f + 10.0f * i, 70.0f);  // walks to the middle-right
  r.events.clear();
  for (int i = 0; i < 40; ++i) r.frame(true, 100.0f, 70.0f);  // and sits still
  CHECK(r.count(EventType::PersonLeft) == 0);
  CHECK(r.vp.present());
}

// ---- update 33: a grainy picture (dim room, the camera's gain up) ----------------------------
namespace {
int grainyPersonEvents(VisionPipeline& vp, synth::SceneSynth& sc, uint32_t& t, int frames, float light, float noise,
                       bool person = false, float px0 = 0.0f) {
  static uint8_t img[160 * 120];
  int n = 0;
  for (int i = 0; i < frames; ++i) {
    sc.render(img, person, px0 + 6.0f * i, 70.0f, light, noise);
    Event ev[8];
    const int k = vp.processFrame(img, t, false, ev, 8);
    for (int j = 0; j < k; ++j) n += ev[j].type == EventType::PersonAppeared || ev[j].type == EventType::PersonMoved;
    t += 125;
  }
  return n;
}
}  // namespace

TEST(CameraStartingInADimGrainyRoomSeesNobody) {
  // Before: the grain was learned only from cells that looked calm — and in a grainy picture
  // none did at first, so the first frames after every camera start "saw" someone.
  for (float noise : {10.0f, 16.0f}) {
    VisionPipeline vp;
    synth::SceneSynth sc(7);
    uint32_t t = 1000;
    CHECK(grainyPersonEvents(vp, sc, t, 80, 0.4f, noise) == 0);
  }
}

TEST(LightsGoingOffInventsNobody) {
  VisionPipeline vp;
  synth::SceneSynth sc(7);
  uint32_t t = 1000;
  CHECK(grainyPersonEvents(vp, sc, t, 40, 1.0f, 3.0f) == 0);
  CHECK(grainyPersonEvents(vp, sc, t, 240, 0.35f, 10.0f) == 0);  // dim now, and much grainier
}

TEST(TooDarkToSeeAnyoneMeansNobody) {
  VisionPipeline vp;
  synth::SceneSynth sc(7);
  uint32_t t = 1000;
  CHECK(grainyPersonEvents(vp, sc, t, 200, 0.15f, 10.0f) == 0);
}

TEST(SomeoneIsStillSeenInADimRoom) {
  VisionPipeline vp;
  synth::SceneSynth sc(7);
  uint32_t t = 1000;
  grainyPersonEvents(vp, sc, t, 40, 0.4f, 6.0f);
  CHECK(grainyPersonEvents(vp, sc, t, 16, 0.4f, 6.0f, true, 30.0f) >= 1);
}
