// Update 51: the microphone conditioner (high-pass + careful automatic gain).
#include <cmath>
#include <cstdint>
#include <vector>

#include "TestHarness.h"
#include "audio/MicConditioner.h"
#include "config/Config.h"

using namespace robot;

namespace {
constexpr float kFs = 16000.0f;
constexpr float kPi = 3.14159265f;

// Feeds `ms` of a signal in 256-sample blocks (16 ms, as the firmware reads), returns the
// highest |output| seen in the last 500 ms and fills clippedOut with clipped samples there.
struct Run {
  MicConditioner c{cfg::kMicHighPassHz, kFs};
  uint32_t now = 0;
  double phase = 0.0;
  template <typename Gen>
  float feed(Gen gen, uint32_t ms, bool frozen = false, int* clippedOut = nullptr) {
    float x[256];
    int16_t y[256];
    float peak = 0.0f;
    int clipped = 0;
    const uint32_t end = now + ms;
    while (now < end) {
      for (int i = 0; i < 256; ++i) x[i] = gen(phase++);
      now += 16;
      c.process(x, y, 256, now, frozen);
      if (end - now <= 500)
        for (int i = 0; i < 256; ++i) {
          const float a = std::fabs(static_cast<float>(y[i]));
          peak = a > peak ? a : peak;
          if (y[i] == 32767 || y[i] == -32768) ++clipped;
        }
    }
    if (clippedOut) *clippedOut = clipped;
    return peak;
  }
};

auto tone(float hz, float amp) {
  return [hz, amp](double n) { return amp * static_cast<float>(std::sin(2.0 * kPi * hz * n / kFs)); };
}
inline float dbfs(float peak) { return 20.0f * std::log10(peak / 32768.0f); }
}  // namespace

TEST(MicHighPassStopsRumbleKeepsVoiceAndMusic) {
  HighPass2 hp;
  hp.setup(cfg::kMicHighPassHz, kFs);
  CHECK(hp.gainAt(30.0f, kFs) < 0.16f);           // engine rumble: < -16 dB (80 Hz: -17 dB)
  CHECK(hp.gainAt(1000.0f, kFs) > 0.99f);         // speech / melody: untouched
  CHECK(hp.gainAt(200.0f, kFs) > 0.95f);
  // a car's rumble at 4x full scale (that clipped the old input solid) passes well below the top
  Run r;
  r.c.configure(1.0f, false);
  int clipped = 0;
  const float peak = r.feed(tone(25.0f, 4.0f * 32767.0f), 2000, false, &clipped);
  CHECK(clipped == 0);
  CHECK(peak < 32767.0f * 0.5f);
}

TEST(MicAgcLeavesANormalRoomAlone) {
  Run r;
  r.c.configure(1.0f, true);
  r.feed(tone(440.0f, 0.3f * 32767.0f), 20000);  // music at -10 dBFS for 20 s
  CHECK(r.c.gainDb() == 0.0f);
  r.feed(tone(440.0f, 0.02f * 32767.0f), 20000);  // quiet: it never goes above normal
  CHECK(r.c.gainDb() == 0.0f);
}

TEST(MicAgcIgnoresAClapButTurnsDownSteadyOverload) {
  Run r;
  r.c.configure(1.0f, true);
  r.feed(tone(440.0f, 0.01f * 32767.0f), 2000);
  // a clap: 30 ms far over the top, then quiet again
  r.feed(tone(2000.0f, 3.0f * 32767.0f), 32);
  r.feed(tone(440.0f, 0.01f * 32767.0f), 2000);
  CHECK(r.c.gainDb() == 0.0f);
  // the car: loud and clipping all the time
  r.feed(tone(300.0f, 2.0f * 32767.0f), 600);
  CHECK(r.c.gainDb() < -6.0f);
  int clipped = 0;
  const float peak = r.feed(tone(300.0f, 2.0f * 32767.0f), 1500, false, &clipped);
  CHECK(clipped == 0);
  CHECK(dbfs(peak) < -6.0f && dbfs(peak) > -13.0f);  // lands around -9 dBFS
}

TEST(MicAgcComesBackSlowlyAndOnlyToNormal) {
  Run r;
  r.c.configure(1.0f, true);
  r.feed(tone(300.0f, 2.0f * 32767.0f), 1500);
  const float low = r.c.gainDb();
  CHECK(low < -6.0f);
  r.feed(tone(300.0f, 0.01f * 32767.0f), 2000);  // quiet for 2 s: not yet
  CHECK(r.c.gainDb() == low);
  r.feed(tone(300.0f, 0.01f * 32767.0f), 5000);  // a little
  CHECK(r.c.gainDb() > low && r.c.gainDb() < 0.0f);
  r.feed(tone(300.0f, 0.01f * 32767.0f), 40000);  // all the way, never past it
  CHECK(r.c.gainDb() == 0.0f);
}

TEST(MicAgcHoldsStillWhileMusicIsFollowedUnlessItClips) {
  Run r;
  r.c.configure(1.0f, true);
  // loud but not clipping (peaks at -0.5 dBFS): "hot", but frozen -> unchanged
  r.feed(tone(300.0f, 0.95f * 32767.0f), 3000, true);
  CHECK(r.c.gainDb() == 0.0f);
  // really clipping: down even while frozen
  r.feed(tone(300.0f, 3.0f * 32767.0f), 2000, true);
  CHECK(r.c.gainDb() < 0.0f);
  // frozen: no coming back up either
  const float g = r.c.gainDb();
  r.feed(tone(300.0f, 0.01f * 32767.0f), 10000, true);
  CHECK(r.c.gainDb() == g);
}

TEST(MicManualGainNeverMoves) {
  Run r;
  r.c.configure(0.5f, false);
  r.feed(tone(300.0f, 4.0f * 32767.0f), 3000);
  CHECK(r.c.gainDb() == 0.0f);
}

TEST(MicAgcLogsOnlyRealChanges) {
  MicAgc a;
  CHECK(!a.takeLogNote(0));
  uint32_t t = 0;
  int notes = 0;
  // overload: one big step and maybe a follow-up, but not a line per block
  for (int i = 0; i < 200; ++i) {
    t += 16;
    a.block(2.5f, 128, 256, t, false);
    if (a.takeLogNote(t)) ++notes;
  }
  CHECK(a.gainDb() < -6.0f);
  CHECK(notes >= 1 && notes <= 2);
  // back to normal: one more line when it reaches 0
  notes = 0;
  for (int i = 0; i < 4000; ++i) {
    t += 16;
    a.block(0.01f, 0, 256, t, false);
    if (a.takeLogNote(t)) ++notes;
  }
  CHECK(a.gainDb() == 0.0f);
  CHECK(notes >= 1 && notes <= 9);
}
