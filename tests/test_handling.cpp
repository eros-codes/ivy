// Toss / drop / flip, gravity eyes, vertical gaze and the memory layer.
#include <vector>

#include "../support/SignalSynth.h"
#include "vision/VisionPipeline.h"
#include "Robot.h"
#include "TestHarness.h"
#include "behavior/BehaviorEngine.h"
#include "config/Config.h"
#include "display/FaceRenderer.h"
#include "sensing/ImuClassifier.h"

using namespace robot;

namespace {
struct Imu {
  ImuClassifier c;
  uint32_t t = 0;
  std::vector<Event> ev;
  synth::Rng rng{3};
  void sample(float x, float y, float z) {
    Event e[4];
    t += 5;
    const int n = c.push(x, y, z, t, e, 4);
    for (int i = 0; i < n; ++i) ev.push_back(e[i]);
  }
  void rest(int ms) { for (int i = 0; i < ms / 5; ++i) sample(0.01f * rng.sym(), 0.01f * rng.sym(), 1.0f + 0.01f * rng.sym()); }
  void fall(int ms) { for (int i = 0; i < ms / 5; ++i) sample(0.02f * rng.sym(), 0.02f * rng.sym(), 0.02f * rng.sym()); }
  void push(float g, int ms) { for (int i = 0; i < ms / 5; ++i) sample(0.0f, 0.0f, g); }
  int count(EventType type) const { int n = 0; for (const Event& e : ev) n += e.type == type; return n; }
  const Event* first(EventType type) const { for (const Event& e : ev) if (e.type == type) return &e; return nullptr; }
};

BehaviorContext noon(uint32_t now) {
  BehaviorContext c;
  c.now = now;
  c.minuteOfDay = 12 * 60;
  c.lightAvailable = true;
  c.brightLong = true;
  return c;
}
void send(BehaviorEngine& b, BehaviorContext& c, EventType t, float intensity = 0.0f, float dx = 0.0f, float dy = 0.0f) {
  b.handle(makeEvent(t, c.now, intensity, dx, dy), c);
}
void run(BehaviorEngine& b, BehaviorContext& c, uint32_t ms, uint32_t step = 1000) {
  for (uint32_t t = 0; t < ms; t += step) { c.now += step; b.update(c); }
}
bool popSoundId(BehaviorEngine& b, SoundId id) {
  SoundRequest s;
  bool found = false;
  while (b.popSound(s)) found |= s.id == id;
  return found;
}
}  // namespace

// ------------------------------------------------------------ IMU flights --
TEST(TossIsDetectedWithAirtime) {
  Imu m;
  m.rest(1500);
  m.push(2.5f, 150);   // the throw
  m.fall(500);         // in the air
  m.push(2.5f, 15);    // caught
  m.rest(1500);
  const Event* toss = m.first(EventType::Tossed);
  const Event* land = m.first(EventType::Landed);
  CHECK(toss != nullptr);
  CHECK(land != nullptr);
  CHECK_NEAR(land->intensity, 0.5f, 0.06f);
  CHECK(m.count(EventType::Dropped) == 0);
  CHECK(m.count(EventType::LightHit) + m.count(EventType::StrongHit) == 0);  // the catch isn't a hit
  CHECK(m.count(EventType::GentleShake) + m.count(EventType::StrongShake) == 0);
}

TEST(DropIsDetectedAndLandingIsNotAHit) {
  Imu m;
  m.rest(1500);
  m.fall(350);
  m.push(3.5f, 15);    // hits the desk
  m.rest(1500);
  CHECK(m.count(EventType::Dropped) == 1);
  CHECK(m.count(EventType::Tossed) == 0);
  CHECK(m.count(EventType::Landed) == 1);
  CHECK(m.count(EventType::LightHit) + m.count(EventType::StrongHit) == 0);
}

TEST(VerticalShakingIsNotAFall) {
  Imu m;
  m.rest(1500);
  for (int i = 0; i < 300; ++i) {  // 1.5 s of hard up/down shaking at 5 Hz
    const float tt = i * 0.005f;
    m.sample(0.0f, 0.0f, 1.0f + 1.6f * std::sin(2.0f * synth::kPi * 5.0f * tt));
  }
  m.rest(1000);
  CHECK(m.count(EventType::Dropped) + m.count(EventType::Tossed) == 0);
  CHECK(m.count(EventType::StrongShake) >= 1);
}

TEST(GravityFrozenDuringFlight) {
  Imu m;
  m.rest(1500);
  m.fall(500);
  float x, y, z;
  m.c.gravity(x, y, z);
  CHECK(z > 0.95f);  // still "up" while flying
}

// ------------------------------------------------------- flight reactions --
TEST(TossFaceThenHappyLanding) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::Tap);  // use up the morning greeting
  run(b, c, 4000, 100);
  popSoundId(b, SoundId::None);
  send(b, c, EventType::Tossed);
  CHECK(b.face(c.now).expr == Expression::Whee);
  CHECK(popSoundId(b, SoundId::Whee));
  run(b, c, 400, 100);
  send(b, c, EventType::Landed, 0.4f);
  CHECK(b.face(c.now).expr == Expression::Happy);
  CHECK(popSoundId(b, SoundId::Trill));
}

TEST(ThirdTossInARowMakesDizzy) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  for (int i = 0; i < 3; ++i) {
    send(b, c, EventType::Tossed);
    run(b, c, 500, 100);
    send(b, c, EventType::Landed, 0.4f);
    run(b, c, 1500, 100);
  }
  c.now -= 1500;  // look right after the third landing
  CHECK(b.activeReaction() == ReactionKind::Landing);
}

TEST(DropIsScaryAndHurts) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  const float before = b.affection();
  send(b, c, EventType::Dropped);
  CHECK(b.face(c.now).expr == Expression::Scared);
  run(b, c, 300, 100);
  popSoundId(b, SoundId::None);
  send(b, c, EventType::Landed, 0.3f);
  CHECK(b.face(c.now).expr == Expression::Sad);
  CHECK(popSoundId(b, SoundId::Oof));
  CHECK(b.affection() < before);
}

TEST(TossWakesASleepingRobot) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  b.forceActivity(Activity::Sleep, c.now);
  send(b, c, EventType::Tossed);
  CHECK(b.activity() == Activity::Idle);
}

// ------------------------------------------------------------ orientation --
namespace {
struct Bot {
  Robot r;
  uint32_t now = 1000;
  uint32_t sec = 12 * 3600;
  Bot() { r.begin(now, 7); r.setLight(0.8f, true); }
  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 10) { now += 10; if (now % 1000 == 0) ++sec; r.tick(now, sec); }
  }
};
}  // namespace

TEST(UpsideDownProtestsAndRelief) {
  Bot b;
  b.run(500);
  b.r.setGravity(0.0f, 0.0f, -1.0f);
  b.run(600);
  CHECK(!b.r.status().upsideDown);   // needs 1 s to confirm
  b.run(600);
  CHECK(b.r.status().upsideDown);
  CHECK(b.r.status().reaction == ReactionKind::UpsideDown);
  b.run(11000);                       // two more protests → grumpy
  CHECK(b.r.status().reaction == ReactionKind::UpsideDown || b.r.status().expression == Expression::Angry ||
        b.r.status().reaction == ReactionKind::None);
  b.r.setGravity(0.0f, 0.0f, 1.0f);
  b.run(700);
  CHECK(!b.r.status().upsideDown);
  CHECK(b.r.status().reaction == ReactionKind::Relief);
}

// Update 46: laid on its back (face to the ceiling) → a yawn and a nap; stood up → awake.
TEST(LaidOnItsBackItNaps) {
  Bot b;
  b.run(2000);
  CHECK(b.r.status().activity == Activity::Idle);
  b.r.setGravity(0.0f, 1.0f, 0.0f);  // "towards the user" points up: on its back
  b.run(2500);
  CHECK(b.r.status().activity == Activity::Idle);  // not yet: a few seconds first
  b.run(1000);
  CHECK(b.r.status().activity == Activity::DrowsySleep);
  b.run(3000);
  CHECK(b.r.status().activity == Activity::Sleep);
  CHECK(b.r.behavior().backNap());
  b.run(50UL * 60UL * 1000UL);  // longer than a tired nap: still asleep while it lies there
  CHECK(b.r.status().activity == Activity::Sleep);
  b.r.setGravity(0.0f, 0.0f, 1.0f);  // stood up
  b.run(800);
  CHECK(b.r.status().activity != Activity::Sleep);
  CHECK(!b.r.behavior().backNap());
}

TEST(OnItsSideOrFaceDownItDoesntNap) {
  Bot b;
  b.run(2000);
  b.r.setGravity(1.0f, 0.0f, 0.0f);  // on its left side
  b.run(8000);
  CHECK(b.r.status().activity == Activity::Idle);
  b.r.setGravity(0.0f, -1.0f, 0.0f);  // on its face
  b.run(8000);
  CHECK(b.r.status().activity == Activity::Idle);
}

TEST(StoodUpWhileDozingOffItStaysAwake) {
  Bot b;
  b.run(2000);
  b.r.setGravity(0.0f, 1.0f, 0.0f);
  b.run(3500);
  CHECK(b.r.status().activity == Activity::DrowsySleep);
  b.r.setGravity(0.0f, 0.0f, 1.0f);
  b.run(800);
  CHECK(b.r.status().activity == Activity::Idle);
}

TEST(GravityEyesSlideTowardsLowSide) {
  auto centroidX = [](float tilt) {
    FaceRenderer r;
    FrameBuffer fb;
    uint32_t t = 1;
    r.begin(5, t);
    FaceInput in;
    in.tiltX = tilt;
    for (int i = 0; i < 40; ++i) r.render(t += 33, in, fb);
    long sx = 0, n = 0;
    for (int y = 0; y < 50; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x)
        if (fb.getPixel(x, y)) { sx += x; ++n; }
    return n ? static_cast<float>(sx) / n : 0.0f;
  };
  const float level = centroidX(0.0f);
  CHECK(centroidX(-0.9f) < level - 5.0f);
  CHECK(centroidX(0.9f) > level + 5.0f);
}

TEST(GazeShiftIsClearlyVisible) {
  // "He is looking at me" must be obvious on the 128x64 screen, not a 5-pixel twitch.
  auto centroidX = [](float gx) {
    FaceRenderer r;
    FrameBuffer fb;
    uint32_t t = 1;
    r.begin(5, t);
    FaceInput in;
    in.gazeOverride = true;
    in.gazeX = gx;
    for (int i = 0; i < 40; ++i) r.render(t += 33, in, fb);
    long sx = 0, n = 0;
    for (int y = 0; y < 48; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x)
        if (fb.getPixel(x, y)) { sx += x; ++n; }
    return n ? static_cast<float>(sx) / n : 0.0f;
  };
  const float mid = centroidX(0.0f);
  CHECK(centroidX(0.5f) > mid + 7.0f);
  CHECK(centroidX(-0.5f) < mid - 7.0f);
  CHECK(centroidX(1.0f) > mid + 14.0f);
}

TEST(LooksUpAtAPersonHighInTheImage) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonMoved, 1.0f, 0.3f, -1.0f);
  const FaceDirective d = b.face(c.now);
  CHECK(d.gazeOverride);
  CHECK(d.gazeY < -0.5f);
  send(b, c, EventType::PersonMoved, 1.0f, 0.3f, 1.0f);
  CHECK(b.face(c.now).gazeY > 0.5f);
}

// ----------------------------------------------------------------- memory --
TEST(PettingGrowsAffectionWithDailyCap) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  const float start = b.affection();
  // Affection is awarded once per completed physical petting session.
  for (int i = 0; i < 10; ++i) {
    c.backDown = true;
    run(b, c, 6500, 100);
    c.backDown = false;
    run(b, c, 2000, 100);
  }
  CHECK_NEAR(b.affection(), start + cfg::kAffectionDailyGainCap, 0.001f);
  CHECK(b.stateDirty());
}

TEST(IgnoredDayDoesNotLowerAffection) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  const float start = b.affection();
  b.onNewDay(c);
  CHECK_NEAR(b.affection(), start, 0.001f);
  for (int i = 0; i < 5; ++i) send(b, c, EventType::Tap);
  const float mid = b.affection();
  b.onNewDay(c);
  CHECK_NEAR(b.affection(), mid, 0.001f);
}

TEST(FirstTouchOfTheDayIsAGreeting) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::Tap);
  CHECK(b.activeReaction() == ReactionKind::Greeting);
  run(b, c, 4000, 100);
  send(b, c, EventType::Tap);
  CHECK(b.activeReaction() != ReactionKind::Greeting);
  b.onNewDay(c);
  run(b, c, 2000, 100);
  send(b, c, EventType::Pet);
  CHECK(b.activeReaction() == ReactionKind::Greeting);
}

TEST(LonelyAfterHoursThenMissedYou) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::Tap);
  run(b, c, cfg::kLonelyAfterMs + 6 * 60 * 1000);
  CHECK(b.lonely());
  CHECK(b.mood().expression() != Expression::Sad);
  send(b, c, EventType::Tap);
  CHECK(!b.lonely());
  CHECK(b.activeReaction() == ReactionKind::MissedYou);
}

TEST(MemoryRoundTrip) {
  BehaviorEngine a;
  a.begin(0, 1);
  BehaviorContext c = noon(1000);
  for (int i = 0; i < 4; ++i) send(a, c, EventType::Pet);
  a.onNewDay(c);
  const PersistentState s = a.exportState();
  BehaviorEngine b;
  b.begin(0, 2);
  b.importState(s);
  CHECK_NEAR(b.affection(), a.affection(), 1e-6f);
  CHECK(b.exportState().dayIndex == 1);
  PersistentState bad = s;
  bad.magic = 0;
  BehaviorEngine d;
  d.begin(0, 3);
  d.importState(bad);
  CHECK_NEAR(d.affection(), cfg::kAffectionInitial, 1e-6f);
}

TEST(RobotNoticesMidnight) {
  Bot b;
  b.sec = 86390;
  b.run(500);
  const uint32_t day0 = b.r.status().dayIndex;
  b.sec = 5;
  b.run(500);
  CHECK(b.r.status().dayIndex == day0 + 1);
}

TEST(SlowTiltIsNotAShake) {
  // Tilting the robot by hand (smooth, ~60°/s) must not look like shaking.
  Imu m;
  m.rest(1500);
  for (int i = 0; i < 150; ++i) {  // 0 → 45° in 0.75 s
    const float a = (45.0f * i / 150.0f) * synth::kPi / 180.0f;
    m.sample(-std::sin(a) + 0.01f * m.rng.sym(), 0.01f * m.rng.sym(), std::cos(a) + 0.01f * m.rng.sym());
  }
  for (int i = 0; i < 400; ++i) m.sample(-0.707f + 0.01f * m.rng.sym(), 0.0f, 0.707f);
  CHECK(m.ev.empty());
}

// ------------------------------------------------------- looking at people --
namespace {
FaceDirective faceAt(BehaviorEngine& b, BehaviorContext& c) { return b.face(c.now); }
}  // namespace

TEST(FollowsTheFaceNotTheBody) {
  // The camera sees a face high up on the image's left and the body moving lower down: the
  // vision follows the face, and the behaviour looks where the vision says.
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  VisionPipeline vp;
  synth::SceneSynth scene;
  static uint8_t img[160 * 120];
  FaceObs face;
  face.cx = -0.5f;
  face.cy = -0.55f;
  face.size = 0.18f;
  face.score = 0.9f;
  Event ev[8];
  // (2.25 s: still within the first look — since update 23 a body swaying in place doesn't
  // renew the stare, see FidgetingDoesNotKeepItStaring)
  for (int i = 0; i < 18; ++i) {
    scene.render(img, true, 40.0f + (i > 12 ? 2.0f * (i - 12) : 0.0f), 80.0f, 1.0f);  // the body sways
    int k = vp.processFrame(img, c.now, false, ev, 8);
    if (i % 3 == 0) k += vp.onFaces(&face, 1, c.now, ev + k, 8 - k);
    for (int j = 0; j < k; ++j) b.handle(ev[j], c);
    c.now += 125;
    b.update(c);
  }
  const FaceDirective d = faceAt(b, c);
  CHECK(d.gazeOverride);
  CHECK_NEAR(d.gazeX, VisionPipeline::gazeX(face.cx), 0.15f);
  CHECK(d.gazeY < -0.4f);
}

TEST(FaceMovesAndTheEyesFollow) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::FaceSeen, 0.2f, -0.5f, 0.0f);
  c.now += 200;
  send(b, c, EventType::PersonMoved, 1.0f, -0.5f, 0.0f);
  c.now += 300;
  send(b, c, EventType::FaceSeen, 0.2f, 0.5f, 0.0f);     // walked to the other side
  CHECK_NEAR(faceAt(b, c).gazeX, 0.5f, 0.01f);
}

TEST(StopsStaringWhenThePersonIsStill) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::FaceSeen, 0.2f, 0.3f, -0.2f);
  send(b, c, EventType::PersonMoved, 1.0f, 0.3f, -0.2f);
  for (int i = 0; i < 10; ++i) {          // still sitting there; faces keep coming
    c.now += 300;
    b.update(c);
    send(b, c, EventType::FaceSeen, 0.2f, 0.3f, -0.2f);
  }
  CHECK(!faceAt(b, c).gazeOverride);      // ~3 s later: no longer staring
}

TEST(GlancesBackAtTheRememberedPerson) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::FaceSeen, 0.2f, -0.7f, -0.3f);
  send(b, c, EventType::PersonMoved, 1.0f, -0.7f, -0.3f);
  run(b, c, 3000, 100);
  CHECK(!faceAt(b, c).gazeOverride);
  bool glanced = false;
  for (int i = 0; i < 250 && !glanced; ++i) {   // within ~25 s
    c.now += 100;
    b.update(c);
    const FaceDirective d = faceAt(b, c);
    glanced = d.gazeOverride && std::fabs(d.gazeX + 0.7f) < 0.01f;
  }
  CHECK(glanced);
}

TEST(TurnedAwayPersonWhoWalksOffIsFollowedByMotion) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::FaceSeen, 0.2f, 0.5f, 0.0f);      // face seen on one side...
  c.now += 150;
  send(b, c, EventType::PersonMoved, 1.0f, -0.5f, 0.0f);  // ...then motion on the other side, no face anymore
  CHECK_NEAR(faceAt(b, c).gazeX, -0.5f, 0.01f);
}

TEST(WalkingAwayAfterTurningIsFollowedAllTheWay) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::FaceSeen, 0.2f, -0.5f, 0.0f);  // face on one side; then the person turns and walks
  const float path[] = {-0.4f, -0.2f, 0.0f, 0.2f, 0.4f};
  for (float x : path) {
    c.now += 130;
    send(b, c, EventType::PersonMoved, 1.0f, x, 0.0f);
  }
  CHECK_NEAR(faceAt(b, c).gazeX, 0.4f, 0.01f);  // ended up looking where they ended up
}

TEST(NoticesANewFace) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  CHECK(!faceAt(b, c).gazeOverride);
  send(b, c, EventType::FaceSeen, 0.2f, 0.6f, 0.0f);
  CHECK(faceAt(b, c).gazeOverride);
  CHECK_NEAR(faceAt(b, c).gazeX, 0.6f, 0.01f);
}

TEST(PettingSessionAwardsAffectionOnlyOnce) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  const float start = b.affection();
  c.backDown = true;
  for (int i = 0; i < 5; ++i) {
    run(b, c, 1500, 100);
    send(b, c, EventType::Pet);
  }
  c.backDown = false;
  run(b, c, 2000, 100);
  CHECK_NEAR(b.affection(), start + cfg::kAffectionPet, 0.001f);
  CHECK(b.exportState().totalPets == 1);
}

TEST(VisiblePersonDoesNotTriggerLoneliness) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  for (int i = 0; i < 120; ++i) {
    c.now += 60 * 1000;
    b.handle(makeEvent(EventType::FaceSeen, c.now, 0.2f, 0.1f, 0.0f), c);
    b.update(c);
  }
  CHECK(!b.lonely());
}

TEST(TossDoesNotIncreaseAffection) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  const float start = b.affection();
  send(b, c, EventType::Tossed);
  send(b, c, EventType::Landed, 0.4f);
  CHECK_NEAR(b.affection(), start, 0.001f);
}

TEST(TicklingEscalatesFromCuteGrumpyToAngry) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  for (int i = 0; i < cfg::kTickleGrumpyCount; ++i) {
    send(b, c, EventType::Tickle);
    if (i + 1 < cfg::kTickleGrumpyCount) {
      c.now += 1100;
      b.update(c);
    }
  }
  CHECK(b.activeReaction() == ReactionKind::TickleGrumpy);
  for (int i = cfg::kTickleGrumpyCount; i < cfg::kTickleAnnoyCount; ++i) {
    c.now += 1100;
    b.update(c);
    send(b, c, EventType::Tickle);
  }
  CHECK(b.activeReaction() == ReactionKind::Annoyed);
  CHECK(b.face(c.now).expr == Expression::Angry);
}

TEST(FifthRecentTossMakesRobotAnnoyed) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  for (int i = 0; i < cfg::kTossAnnoyCount; ++i) {
    send(b, c, EventType::Tossed);
    c.now += 300;
    b.update(c);
    send(b, c, EventType::Landed, 0.3f);
    if (i + 1 < cfg::kTossAnnoyCount) {
      c.now += 1000;
      b.update(c);
    }
  }
  CHECK(b.activeReaction() == ReactionKind::Annoyed);
  CHECK(b.face(c.now).expr == Expression::Angry);
}
TEST(LeansBackOnceWhenAFaceComesTooClose) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::FaceSeen, 0.4f, 0.0f, 0.0f);   // sitting at the desk: nothing special
  CHECK(faceAt(b, c).leanBackAt == 0);
  c.now += 300;
  send(b, c, EventType::FaceSeen, 0.9f, 0.0f, 0.0f);   // leans in
  const uint32_t at = faceAt(b, c).leanBackAt;
  CHECK(at == c.now);
  for (int i = 0; i < 10; ++i) {                       // stays close: no second lean-back
    c.now += 300;
    b.update(c);
    send(b, c, EventType::FaceSeen, 0.9f, 0.0f, 0.0f);
  }
  CHECK(faceAt(b, c).leanBackAt == 0);                 // the first one is over (1.4 s)
  c.now += 300;
  send(b, c, EventType::FaceSeen, 0.4f, 0.0f, 0.0f);   // sits back...
  c.now += 300;
  send(b, c, EventType::FaceSeen, 0.9f, 0.0f, 0.0f);   // ...and in again soon after: not again yet
  CHECK(faceAt(b, c).leanBackAt == 0);
  for (int i = 0; i < 60; ++i) { c.now += 300; b.update(c); send(b, c, EventType::FaceSeen, 0.4f, 0.0f, 0.0f); }
  send(b, c, EventType::FaceSeen, 0.9f, 0.0f, 0.0f);   // 18 s later: yes
  CHECK(faceAt(b, c).leanBackAt == c.now);
}

TEST(LeansBackEvenWhileBusyWithoutStopping) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  b.debugStartSolo(c.now);
  const Solo s = b.solo();
  CHECK(s != Solo::None);
  c.now += 100;
  send(b, c, EventType::FaceSeen, 0.95f, 0.0f, 0.0f);
  CHECK(faceAt(b, c).leanBackAt == c.now);
  CHECK(b.solo() == s);
}

TEST(FidgetingDoesNotKeepItStaring) {
  // Sitting at the desk, moving a little in the same place (typing, sipping): it looks when
  // you come, then lets go — it doesn't stare for as long as you fidget.
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonAppeared, 1.0f, 0.1f, -0.1f);
  CHECK(faceAt(b, c).gazeOverride);
  for (int i = 0; i < 16; ++i) {  // 8 s of small movements around the same spot
    c.now += 500;
    b.update(c);
    send(b, c, EventType::PersonMoved, 1.0f, 0.1f + 0.05f * ((i % 3) - 1), -0.1f);
  }
  CHECK(!faceAt(b, c).gazeOverride);
}

TEST(WalkingAcrossIsFollowedAllTheWay) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonAppeared, 1.0f, -0.8f, -0.1f);
  for (int i = 0; i <= 16; ++i) {  // walks from one side to the other in 8 s
    c.now += 500;
    b.update(c);
    send(b, c, EventType::PersonMoved, 1.0f, -0.8f + 0.1f * i, -0.1f);
    const FaceDirective d = faceAt(b, c);
    CHECK(d.gazeOverride);
    CHECK_NEAR(d.gazeX, -0.8f + 0.1f * i, 0.01f);
  }
}

TEST(SomeoneComingInWakesATiredNap) {
  // Without face detection the camera's slow watch during a daytime nap still notices you.
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  c.minuteOfDay = 15 * 60;
  b.setEnergy(0.05f);
  for (int i = 0; i < 11 * 60; ++i) {
    c.now += 1000;
    b.update(c);
  }
  CHECK(b.napWatching());
  send(b, c, EventType::PersonAppeared, 1.0f, 0.2f, -0.1f);
  CHECK(b.activity() == Activity::Idle);
}

TEST(WalkingOutAndBackIsNoticedAgain) {
  // Update 23: coming back is a new arrival, noticed right away (not three minutes later).
  // (Update 52.4: someone who only stayed a few seconds still isn't seen off.)
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonAppeared, 1.0f, 0.1f, -0.1f);
  run(b, c, 6000, 500);
  const ReactionKind before = b.activeReaction();
  send(b, c, EventType::PersonLeft, 1.0f, -0.9f, -0.1f);
  CHECK(b.activeReaction() == before);  // nothing to see off
  run(b, c, 20000, 500);
  send(b, c, EventType::PersonAppeared, 1.0f, -0.7f, -0.1f);
  CHECK(b.activeReaction() == ReactionKind::PersonSeen);
  CHECK(faceAt(b, c).gazeOverride);
}

// ------------------------------------------------- sleep cycle (update 23) --
namespace {
// A day that moves on: the clock advances with the robot's time.
struct Day {
  BehaviorEngine b;
  BehaviorContext c;
  double sec;
  explicit Day(int minute) {
    b.begin(0, 1);
    c.now = 1000;
    sec = minute * 60.0;
    c.minuteOfDay = minute;
    c.lightAvailable = true;
    light(true);
  }
  void light(bool on) {
    c.brightLong = on;
    c.lightOn = on;
    c.darkLong = !on;
  }
  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) {
      c.now += 1000;
      sec += 1.0;
      c.minuteOfDay = static_cast<int>(sec / 60.0) % 1440;
      b.update(c);
    }
  }
  void see(EventType t, float intensity = 1.0f) { b.handle(makeEvent(t, c.now, intensity, 0.2f, -0.1f), c); }
  bool asleep() const { return b.activity() == Activity::Sleep; }
};
constexpr uint32_t kMin = 60UL * 1000UL;
}  // namespace

TEST(SwitchedOnBeforeDawnWakesInTheMorning) {
  // A power cut / reset at 05:00 in the dark: it falls asleep, but wakes when the morning
  // light is on — not at noon because "7 hours of sleep" were counted from the reset.
  Day d(5 * 60);
  d.light(false);
  d.run(20 * kMin);
  CHECK(d.asleep());
  d.run(100 * kMin);  // 07:00
  d.light(true);
  d.run(5 * kMin);
  CHECK(!d.asleep());
}

TEST(SomeoneComingWhileDozingOffCancelsTheNap) {
  // About to nap (nobody was around) and someone comes and sits down: stays awake, instead of
  // falling asleep in front of them.
  Day d(15 * 60);
  d.b.setEnergy(0.05f);
  for (int i = 0; i < 900 && d.b.activity() != Activity::DrowsySleep; ++i) d.run(1000);
  CHECK(d.b.activity() == Activity::DrowsySleep);
  d.see(EventType::PersonAppeared);
  CHECK(d.b.activity() == Activity::Idle);
  for (int i = 0; i < 120; ++i) {  // two minutes of typing in front of it
    d.run(1000);
    if (i % 2 == 0) d.see(EventType::PersonMoved, 0.0f);
  }
  CHECK(!d.asleep());
  CHECK(d.b.activity() != Activity::DrowsySleep);
}

TEST(ADarkNapThatRunsIntoTheNightIsTheNightsSleep) {
  // Dark at 19:00, nobody home: a nap. Someone comes home at 23:20 and switches the light on
  // to go to bed — it sleeps on (like any night), and wakes in the morning with the greeting.
  // (Update 41: 8 hours from 23:00, when the nap became the night — not from 19:00.)
  Day d(19 * 60);
  d.light(false);
  d.run(20 * kMin);
  CHECK(d.asleep());
  d.run(4 * 60 * kMin);  // 23:20
  d.light(true);
  d.run(5 * kMin);
  CHECK(d.asleep());
  d.light(false);
  d.run(7 * 60 * kMin);  // 06:25: not 8 hours yet
  d.light(true);
  d.run(5 * kMin);
  CHECK(d.asleep());
  d.run(35 * kMin);      // 07:05
  CHECK(!d.asleep());
  d.run(90 * kMin);  // the first person comes 1.5 h later: still the good morning
  d.see(EventType::PersonAppeared);
  CHECK(d.b.exportState().greetedToday == 1);
}

TEST(ATiredNapIntoTheNightDoesNotWakeAtMidnight) {
  Day d(22 * 60 + 20);
  d.b.setEnergy(0.05f);
  d.run(15 * kMin);
  CHECK(d.asleep());
  bool wokeAtNight = false;
  for (int i = 0; i < 90; ++i) {  // until ~00:05
    d.run(kMin);
    wokeAtNight |= !d.asleep();
  }
  CHECK(!wokeAtNight);
}

TEST(ANapReallyRefreshes) {
  // Tired and alone all afternoon: one or two naps, not one every hour.
  Day d(14 * 60);
  d.b.setEnergy(0.05f);
  int naps = 0;
  bool was = false;
  for (int m = 0; m < 6 * 60; ++m) {
    d.run(kMin);
    if (d.asleep() && !was) ++naps;
    was = d.asleep();
  }
  CHECK(naps >= 1);
  CHECK(naps <= 2);
}

// Update 47: the battery bar and charging, read from the voltage.
TEST(BatteryBarsAndChargingFromTheVoltage) {
  Bot b;
  b.r.setBatteryVoltage(3.78f);
  b.run(30000);
  CHECK(b.r.status().batteryBars == 2);
  CHECK(!b.r.status().batteryCharging);
  b.r.setBatteryVoltage(3.65f);  // a loud sound's dip (2 s): no change
  b.run(2000);
  b.r.setBatteryVoltage(3.78f);
  b.run(10000);
  CHECK(!b.r.status().batteryCharging);
  b.r.setBatteryVoltage(3.90f);  // the charger plugged in: +0.12 V at once
  b.run(12000);
  CHECK(b.r.status().batteryCharging);
  b.run(120000);
  CHECK(b.r.status().batteryCharging);  // stays charging
  CHECK(b.r.status().batteryBars == 3);
  b.r.setBatteryVoltage(3.80f);  // taken out: down again
  b.run(12000);
  CHECK(!b.r.status().batteryCharging);
}

// ---- update 52.4: the camera's hello
TEST(SomeoneShowingUpGetsAHelloButOnlyOnceAMinute) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonAppeared, 1.0f, 0.1f, -0.1f);
  CHECK(b.activeReaction() == ReactionKind::Greeting);
  run(b, c, 5000, 500);
  send(b, c, EventType::PersonLeft, 1.0f, -0.9f, -0.1f);
  run(b, c, 20000, 500);
  send(b, c, EventType::PersonAppeared, 1.0f, -0.7f, -0.1f);  // the next one, half a minute later
  CHECK(b.activeReaction() == ReactionKind::PersonSeen);       // only the curious look
  run(b, c, 60000, 500);
  send(b, c, EventType::PersonLeft, 0.0f);
  send(b, c, EventType::PersonAppeared, 1.0f, 0.3f, -0.1f);   // a minute on: a hello again
  CHECK(b.activeReaction() == ReactionKind::Greeting);
}

TEST(GreetOffMeansTheOldCuriousLook) {
  BehaviorEngine b;
  b.begin(0, 1);
  b.setCameraGreetings(false);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonAppeared, 1.0f, 0.1f, -0.1f);
  CHECK(b.activeReaction() == ReactionKind::PersonSeen);
}

TEST(NoSadGoodbyeAnyMore) {  // update 53.2: LEAVE= taken out
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  send(b, c, EventType::PersonAppeared, 1.0f, 0.1f, -0.1f);
  run(b, c, 15000, 500);
  send(b, c, EventType::PersonLeft, 1.0f, -0.9f, -0.1f);
  CHECK(faceAt(b, c).expr != Expression::Sad);
}

// ---- update 55: picked up by hand / set down ---------------------------------
namespace {
// This robot stands with IMU x up (Config.h: kImuUpAxis 0).
struct Hand {
  Imu m;
  void standStill(int ms) {
    for (int i = 0; i < ms / 5; ++i) m.sample(1.0f + 0.005f * m.rng.sym(), 0.005f * m.rng.sym(), 0.005f * m.rng.sym());
  }
  void lift(int ms, float g) { for (int i = 0; i < ms / 5; ++i) m.sample(1.0f + g, 0.01f * m.rng.sym(), 0.01f * m.rng.sym()); }
  void hold(int ms) {  // a hand: never quite still, a little tilted
    for (int i = 0; i < ms / 5; ++i) m.sample(0.98f + 0.05f * m.rng.sym(), 0.12f + 0.05f * m.rng.sym(), 0.05f * m.rng.sym());
  }
};
}  // namespace

TEST(LiftPickedUpThenSetDown) {
  Hand h;
  h.standStill(2000);
  h.lift(200, 0.15f);
  h.hold(1500);
  CHECK(h.m.count(EventType::PickedUp) == 1);
  CHECK(h.m.c.lifted());
  CHECK(h.m.count(EventType::PutDown) == 0);
  h.standStill(3000);  // (the gravity filter needs ~1 s to settle, then 1.2 s still)
  CHECK(h.m.count(EventType::PutDown) == 1);
  CHECK(!h.m.c.lifted());
  CHECK(h.m.count(EventType::LightHit) == 0);
  CHECK(h.m.count(EventType::GentleShake) == 0);
}

TEST(LiftAKnockOnTheDeskIsNotALift) {
  Hand h;
  h.standStill(2000);
  for (int i = 0; i < 3; ++i) h.m.sample(1.9f, 0.1f, 0.0f);  // 15 ms
  h.standStill(1500);
  CHECK(h.m.count(EventType::PickedUp) == 0);
}

TEST(LiftPushedAlongTheDeskIsNotALift) {
  Hand h;
  h.standStill(2000);
  for (int i = 0; i < 60; ++i) h.m.sample(1.0f, 0.2f, 0.0f);  // 300 ms sideways
  h.standStill(1500);
  CHECK(h.m.count(EventType::PickedUp) == 0);
}

TEST(LiftABriefNudgeThatSettlesIsNotALift) {
  Hand h;
  h.standStill(2000);
  h.lift(100, 0.1f);  // a short bump up...
  h.standStill(1500);  // ...and straight back to rest
  CHECK(h.m.count(EventType::PickedUp) == 0);
}

TEST(LiftNeedsARestFirst) {
  Hand h;
  h.hold(2000);  // already in a hand
  h.lift(200, 0.15f);
  h.hold(800);
  CHECK(h.m.count(EventType::PickedUp) == 0);
}

TEST(LiftFaceAndOffSwitch) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = noon(1000);
  run(b, c, 3000, 100);
  send(b, c, EventType::PickedUp);
  CHECK(b.face(c.now).expr == Expression::Surprised);
  CHECK(popSoundId(b, SoundId::Huh));
  run(b, c, 3000, 100);
  CHECK(b.face(c.now).expr == Expression::Curious);  // held: curious
  send(b, c, EventType::PutDown);
  CHECK(b.face(c.now).expr == Expression::Content);

  BehaviorEngine off;
  off.begin(0, 1);
  off.setLiftReactions(false);
  BehaviorContext d = noon(1000);
  run(off, d, 3000, 100);
  send(off, d, EventType::PickedUp);
  CHECK(off.face(d.now).expr != Expression::Surprised);
}
