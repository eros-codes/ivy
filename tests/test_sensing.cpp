// IMU classifier, motion detector, presence, light, battery (spec §3, §7, §9).
#include <vector>

#include "../support/SignalSynth.h"
#include "TestHarness.h"
#include "sensing/BatteryMonitor.h"
#include "sensing/ImuClassifier.h"
#include "sensing/LightSensor.h"

using namespace robot;

namespace {
struct ImuRun {
  ImuClassifier c;
  uint32_t t = 0;
  std::vector<Event> events;
  synth::Rng rng{9};
  void sample(float ax, float ay, float az) {
    Event ev[4];
    t += 5;
    const int n = c.push(ax, ay, az, t, ev, 4);
    for (int i = 0; i < n; ++i) events.push_back(ev[i]);
  }
  void rest(int ms, float noise = 0.01f) {
    for (int i = 0; i < ms / 5; ++i) sample(noise * rng.sym(), noise * rng.sym(), 1.0f + noise * rng.sym());
  }
  void spike(float g) {  // ~25 ms triangular pulse on x
    const float shape[5] = {0.4f, 0.8f, 1.0f, 0.7f, 0.3f};
    for (float s : shape) sample(g * s, 0.0f, 1.0f);
  }
  void shake(float amp, float hz, int ms) {
    for (int i = 0; i < ms / 5; ++i) {
      const float tt = i * 0.005f;
      sample(amp * std::sin(2.0f * synth::kPi * hz * tt), 0.0f, 1.0f);
    }
  }
  int count(EventType type) const {
    int n = 0;
    for (const Event& e : events) n += e.type == type ? 1 : 0;
    return n;
  }
};
}  // namespace

TEST(ImuRestIsQuiet) {
  ImuRun r;
  r.rest(5000, 0.03f);
  CHECK(r.events.empty());
}

TEST(ImuLightAndStrongHit) {
  ImuRun r;
  r.rest(1500);
  r.spike(2.2f);
  r.rest(1500);
  CHECK(r.count(EventType::LightHit) == 1);
  r.spike(4.5f);
  r.rest(1500);
  CHECK(r.count(EventType::StrongHit) == 1);
  CHECK(r.count(EventType::GentleShake) == 0);
  CHECK(r.count(EventType::StrongShake) == 0);
}

TEST(ImuGentleShake) {
  ImuRun r;
  r.rest(1500);
  r.shake(0.8f, 4.0f, 1500);
  r.rest(1000);
  CHECK(r.count(EventType::GentleShake) >= 1);
  CHECK(r.count(EventType::StrongShake) == 0);
  CHECK(r.count(EventType::LightHit) + r.count(EventType::StrongHit) == 0);
}

// Update 49: picking it up / a small wobble (what the real robot logged) isn't a shake any more.
TEST(ImuSmallWobbleIsNotAShake) {
  ImuRun r;
  r.rest(1500);
  r.shake(0.35f, 3.0f, 1500);
  r.rest(1000);
  CHECK(r.count(EventType::GentleShake) + r.count(EventType::StrongShake) == 0);
}

TEST(ImuShakeThresholdCanBeLowered) {
  ImuRun r;
  r.c.setShakeThreshold(0.2f);
  r.rest(1500);
  r.shake(0.5f, 4.0f, 1500);
  r.rest(1000);
  CHECK(r.count(EventType::GentleShake) >= 1);
}

TEST(ImuStrongShake) {
  ImuRun r;
  r.rest(1500);
  r.shake(1.6f, 5.0f, 1500);
  r.rest(1000);
  CHECK(r.count(EventType::StrongShake) >= 1);
}

TEST(ImuTypingOnDeskIgnored) {
  ImuRun r;
  r.rest(1000);
  for (int k = 0; k < 40; ++k) {  // 40 key presses
    r.sample(0.08f, 0.0f, 1.0f);
    r.rest(100, 0.01f);
  }
  CHECK(r.events.empty());
}

TEST(ImuMotorVibrationMasked) {
  ImuRun r;
  r.rest(1500);
  r.c.setMotorActive(true, r.t);
  for (int i = 0; i < 300; ++i) r.sample(0.3f * r.rng.sym(), 0.3f * r.rng.sym(), 1.0f + 0.3f * r.rng.sym());
  r.c.setMotorActive(false, r.t);
  r.rest(1500);
  CHECK(r.events.empty());
}

TEST(LightHysteresis) {
  LightSensor l;
  uint32_t t = 0;
  l.update(0.8f, true, t);
  CHECK(!l.isDark());
  for (int i = 0; i < 300; ++i) l.update(0.03f, true, t += 100);
  CHECK(l.isDark());
  CHECK(!l.darkFor(5 * 60 * 1000, t));
  for (int i = 0; i < 3000; ++i) l.update(0.03f, true, t += 100);
  CHECK(l.darkFor(5 * 60 * 1000, t));
  for (int i = 0; i < 300; ++i) l.update(0.11f, true, t += 100);  // between thresholds
  CHECK(l.isDark());
}

TEST(BatteryStates) {
  BatteryMonitor b;
  Event e;
  CHECK(b.update(3.9f, 0, e) && e.type == EventType::BatteryOk);
  uint32_t t = 0;
  bool low = false, crit = false;
  for (int i = 0; i < 2000; ++i) {
    if (b.update(3.2f, t += 100, e)) {
      low |= e.type == EventType::BatteryLow;
      crit |= e.type == EventType::BatteryCritical;
    }
  }
  CHECK(low && crit);
}

