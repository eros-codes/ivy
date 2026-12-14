// Update 44: "Hey Ivy" + two claps → the recorded song, and it dances to it.
// The clap detector gets made-up sound (room noise, claps, speech-like and music-like bursts);
// the robot gets the event the voice task sends (VoiceClaps).
#include <cmath>
#include <cstdint>
#include <vector>

#include "Robot.h"
#include "TestHarness.h"
#include "audio/ClapDetector.h"
#include "audio/SongClip.h"
#include "audio/SoundPlayer.h"
#include "display/FaceRenderer.h"

using namespace robot;

namespace {

constexpr float kTwoPi = 6.2831853f;

struct Noise {
  uint32_t s = 12345;
  float next() {  // -1..1
    s = s * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int32_t>(s >> 8) - (1 << 23)) / static_cast<float>(1 << 23);
  }
};

float dbToAmp(float db) { return 32768.0f * std::pow(10.0f, db / 20.0f); }

// ms of quiet room (noise at roomDb, RMS)
void room(std::vector<int16_t>& v, uint32_t ms, float roomDb, Noise& n) {
  const float a = dbToAmp(roomDb) * 1.7f;  // uniform noise: RMS = a / sqrt(3)
  for (uint32_t i = 0; i < ms * 16; ++i) v.push_back(static_cast<int16_t>(n.next() * a));
}

// A clap: a burst of noise, ~2 ms attack, then dies away (tau ms), over the room.
void clap(std::vector<int16_t>& v, float peakDb, float tauMs, float roomDb, Noise& n) {
  const float a = dbToAmp(peakDb) * 1.7f, r = dbToAmp(roomDb) * 1.7f;
  for (uint32_t i = 0; i < 200 * 16; ++i) {
    const float t = i / 16.0f;
    const float env = t < 2.0f ? t / 2.0f : std::exp(-(t - 2.0f) / tauMs);
    float x = n.next() * (a * env + r);
    x = x > 32767.0f ? 32767.0f : (x < -32767.0f ? -32767.0f : x);
    v.push_back(static_cast<int16_t>(x));
  }
}

// A syllable: a voiced tone with a 30 ms rise, ms long, over the room.
void syllable(std::vector<int16_t>& v, uint32_t ms, float db, float roomDb, Noise& n) {
  const float a = dbToAmp(db) * 1.414f, r = dbToAmp(roomDb) * 1.7f;
  for (uint32_t i = 0; i < ms * 16; ++i) {
    const float t = i / 16.0f;
    float env = t < 30.0f ? t / 30.0f : 1.0f;
    if (ms - t < 30.0f) env *= (ms - t) / 30.0f;
    const float f = 180.0f;
    const float x = a * env * (0.6f * std::sin(kTwoPi * f * i / 16000.0f) + 0.3f * std::sin(kTwoPi * 2 * f * i / 16000.0f) +
                               0.1f * std::sin(kTwoPi * 3 * f * i / 16000.0f)) + n.next() * r;
    v.push_back(static_cast<int16_t>(x));
  }
}

int pairs(const std::vector<int16_t>& v) {
  ClapDetector d;
  int p = 0;
  for (int16_t s : v) p += d.pushSample(s) ? 1 : 0;
  return p;
}

struct Bot {
  Robot r;
  uint32_t now = 1000;
  uint32_t sec = 12 * 3600;
  Bot() {
    r.begin(now, 7);
    r.setLight(0.8f, true);
    run(3000);
  }
  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      if (now % 1000 == 0) ++sec;
      r.tick(now, sec);
      if (now % 30 == 0) r.render(now);
    }
  }
  bool soundWas(SoundId id) {
    SoundRequest s;
    bool found = false;
    while (r.popSound(s)) found |= s.id == id;
    return found;
  }
};

}  // namespace

TEST(TwoClapsAreAPair) {
  for (float roomDb : {-70.0f, -55.0f, -45.0f}) {
    Noise n;
    std::vector<int16_t> v;
    room(v, 600, roomDb, n);
    clap(v, roomDb + 30.0f, 12.0f, roomDb, n);
    room(v, 150, roomDb, n);  // claps ~350 ms apart (the 200 ms of each clap + this)
    clap(v, roomDb + 28.0f, 15.0f, roomDb, n);
    room(v, 400, roomDb, n);
    CHECK(pairs(v) == 1);
  }
}

TEST(OneClapIsNotAPair) {
  Noise n;
  std::vector<int16_t> v;
  room(v, 600, -60.0f, n);
  clap(v, -25.0f, 12.0f, -60.0f, n);
  room(v, 2000, -60.0f, n);
  CHECK(pairs(v) == 0);
  ClapDetector d;
  for (int16_t s : v) d.pushSample(s);
  CHECK(d.claps() == 1);  // heard, just alone
}

TEST(ClapsTooFarApartAreNoPair) {
  Noise n;
  std::vector<int16_t> v;
  room(v, 600, -60.0f, n);
  clap(v, -25.0f, 12.0f, -60.0f, n);
  room(v, 1200, -60.0f, n);  // 1.4 s apart
  clap(v, -25.0f, 12.0f, -60.0f, n);
  room(v, 400, -60.0f, n);
  CHECK(pairs(v) == 0);
}

// Update 46 made this the rule (ClapDetector.h): after the second clap must come 0.4 s of quiet,
// so three claps in a row are no "two claps" (it's applause, or more to come). Update 51: the
// test still expected one pair from the old days.
TEST(ThreeClapsAreNoPair) {
  Noise n;
  std::vector<int16_t> v;
  room(v, 600, -60.0f, n);
  for (int i = 0; i < 3; ++i) {
    clap(v, -25.0f, 12.0f, -60.0f, n);
    room(v, 150, -60.0f, n);
  }
  room(v, 400, -60.0f, n);
  CHECK(pairs(v) == 0);
}

TEST(SpeechIsNoClap) {
  Noise n;
  std::vector<int16_t> v;
  room(v, 600, -60.0f, n);
  // "what time is it": loud syllables with short gaps
  const uint32_t lens[] = {180, 140, 220, 160, 200};
  for (uint32_t ms : lens) {
    syllable(v, ms, -22.0f, -60.0f, n);
    room(v, 70, -60.0f, n);
  }
  room(v, 400, -60.0f, n);
  CHECK(pairs(v) == 0);
}

TEST(AQuietTapIsNoClap) {  // far below the room + 15 dB
  Noise n;
  std::vector<int16_t> v;
  room(v, 600, -50.0f, n);
  clap(v, -42.0f, 12.0f, -50.0f, n);
  room(v, 150, -50.0f, n);
  clap(v, -42.0f, 12.0f, -50.0f, n);
  room(v, 400, -50.0f, n);
  CHECK(pairs(v) == 0);
}

TEST(TheSongClipRendersAtItsOwnSpeed) {
  if (kSongClipSamples == 0) return;  // update 51: no SongClip.inc here (it isn't in the repository)
  CHECK(kSongClipSamples > 16000);  // more than a second
  SoundPlayer p(16000);
  p.start(SoundId::Song, 1.1f, 1.0f);  // the random pitch is ignored for a recording
  CHECK(p.playing());
  std::vector<int16_t> buf(kSongClipSamples + 1000);
  const size_t real = p.render(buf.data(), buf.size());
  CHECK(real == kSongClipSamples);
  CHECK(!p.playing());
  CHECK(soundDurationMs(SoundId::Song) == kSongClipSamples / 16);
  int peak = 0;
  for (int16_t s : buf) peak = std::abs(s) > peak ? std::abs(s) : peak;
  CHECK(peak > 15000 && peak <= 20000);  // 0.6 of full scale, like the synth's sounds
}

TEST(HeyIvyAndTwoClapsPlayTheSongAndItDances) {
  Bot b;
  b.r.postEvent(makeEvent(EventType::VoiceWake, b.now));
  b.run(30);
  CHECK(b.soundWas(SoundId::Huh));
  b.run(1200);
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));  // the claps themselves
  b.run(300);
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));
  b.run(20);
  CHECK(b.r.status().expression != Expression::Surprised);  // listening: a clap is no bang to jump at
  b.r.postEvent(makeEvent(EventType::VoiceClaps, b.now));
  b.run(30);
  CHECK(b.soundWas(SoundId::Song));
  CHECK(b.r.status().expression == Expression::Cool);  // too cool for a happy face
  CHECK(b.r.behavior().face(b.now).bounceBpm > 0.0f);  // dancing to it
  CHECK(b.r.behavior().face(b.now).shadesAt != 0);    // sunglasses on
  b.run(soundDurationMs(SoundId::Song) / 2);
  CHECK(b.r.behavior().face(b.now).bounceBpm > 0.0f);
  CHECK(b.r.status().expression == Expression::Cool);
  b.run(soundDurationMs(SoundId::Song) + 2000);
  CHECK(b.r.behavior().face(b.now).bounceBpm == 0.0f);  // and then it stops
  CHECK(b.r.behavior().face(b.now).shadesAt == 0);      // the sunglasses come off
  CHECK(b.r.status().expression != Expression::Cool);
}

TEST(AClapWhenNotListeningStillStartlesIt) {
  Bot b;
  b.run(70000);  // a quiet minute: jumpy
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));
  b.run(cfg::kSoundTouchAfterMs + 60);  // (update 55.2: it waits a moment - was it a hand?)
  CHECK(b.r.status().expression == Expression::Surprised);
}

TEST(TheSunglassesDropOnAndCoverTheEyes) {
  FaceRenderer r;
  FrameBuffer fb;
  uint32_t t = 1;
  r.begin(5, t);
  FaceInput in;
  in.expr = Expression::Cool;
  in.shadesAt = 1000;
  in.shadesUntil = 4000;
  for (; t < 1100; t += 33) r.render(t, in, fb);
  const bool dropping = fb.getPixel(1, 14);  // the arms are still above, on the way down
  for (; t < 2000; t += 33) r.render(t, in, fb);
  CHECK(!dropping);
  CHECK(fb.getPixel(1, 14) && fb.getPixel(126, 14));  // the arms reach the sides
  CHECK(fb.getPixel(64, 15));                         // the bridge between the lenses
  CHECK(fb.getPixel(40, 22) && fb.getPixel(88, 34));  // the lenses (lit glass)
  CHECK(!fb.getPixel(30, 27) && !fb.getPixel(78, 27)); // the dark glints
  CHECK(!fb.getPixel(40, 41));                         // nothing of the eyes below the lenses
  in.shadesAt = 0;  // off: just the eyes again
  for (; t < 3000; t += 33) r.render(t, in, fb);
  CHECK(!fb.getPixel(1, 14) && !fb.getPixel(64, 15));
}
