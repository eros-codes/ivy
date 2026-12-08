// Music detector, synth and haptics (spec §5, §6, §8).
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <initializer_list>
#include <utility>
#include <vector>

#include "../support/SignalSynth.h"
#include "TestHarness.h"
#include "audio/MicConditioner.h"
#include "audio/MusicDetector.h"
#include "config/Config.h"
#include "audio/SongClip.h"
#include "audio/SoundPlayer.h"
#include "haptics/HapticPatterns.h"

using namespace robot;

// Update 51: ROBOT_TEST_MIC=hpf (or =auto) runs every music test through the firmware's
// microphone conditioner first (the 100 Hz high-pass, and with "auto" the automatic gain too),
// to show it changes nothing the detector relies on.
namespace {
int micPush(MusicDetector& d, const int16_t* buf, size_t n, uint32_t t, Event* ev, int maxEv) {
  static const char* mode = std::getenv("ROBOT_TEST_MIC");
  if (!mode || !*mode) return d.push(buf, n, t, ev, maxEv);
  static std::map<const MusicDetector*, MicConditioner*> cond;
  MicConditioner*& c = cond[&d];
  if (!c) {
    const char* hz = std::getenv("ROBOT_TEST_MIC_HZ");
    c = new MicConditioner(hz ? static_cast<float>(std::atof(hz)) : cfg::kMicHighPassHz, 16000.0f);
    c->configure(1.0f, std::strcmp(mode, "auto") == 0);
  }
  float x[512];
  int16_t y[512];
  for (size_t i = 0; i < n; ++i) x[i] = buf[i];
  c->process(x, y, n, t, d.musicOn());
  d.setInputGainDb(c->gainDb());
  return d.push(y, n, t, ev, maxEv);
}
}  // namespace

namespace {
template <typename Gen>
int runDetector(MusicDetector& d, Gen& gen, int seconds, uint32_t& t, int& startedAtMs, int& stops) {
  int16_t buf[512];
  int started = 0;
  for (int i = 0; i < seconds * 16000 / 512; ++i) {
    gen.render(buf, 512);
    t += 32;
    Event ev[2];
    const int n = micPush(d, buf, 512, t, ev, 2);
    for (int k = 0; k < n; ++k) {
      if (ev[k].type == EventType::MusicStarted && !started) {
        started = 1;
        startedAtMs = i * 32;
      }
      if (ev[k].type == EventType::MusicStopped) ++stops;
    }
  }
  return started;
}
}  // namespace

// Update 12: every scenario starts in a quiet room (the INMP441 hears ~-66 dBFS there), the
// way the robot is used: switched on, then something happens. The full evaluation on hundreds
// of realistic recordings lives in tools/python/music_eval.py; these are the guard rails.
namespace {
struct Timeline {
  int starts = 0, stops = 0, louds = 0;
  std::vector<std::pair<float, EventType>> ev;  // (seconds, type)
};

template <typename Render>
Timeline listen(Render render, float seconds, MusicDetector* keep = nullptr) {
  MusicDetector local;
  MusicDetector& d = keep ? *keep : local;
  Timeline tl;
  int16_t buf[512];
  uint32_t ms = 0;
  while (ms < seconds * 1000.0f) {
    render(buf, 512, ms / 1000.0f);
    ms += 32;
    Event e[4];
    const int n = micPush(d, buf, 512, ms, e, 4);
    for (int i = 0; i < n; ++i) {
      tl.ev.push_back({ms / 1000.0f, e[i].type});
      tl.starts += e[i].type == EventType::MusicStarted;
      tl.stops += e[i].type == EventType::MusicStopped;
      tl.louds += e[i].type == EventType::LoudSound;
    }
  }
  return tl;
}

template <typename Src>
void mixIn(int16_t* out, size_t n, Src& src) {
  int16_t x[512];
  src.render(x, n);
  synth::mixInto(out, x, n);
}

int countIn(const Timeline& tl, EventType t, float a, float b) {
  int c = 0;
  for (const auto& e : tl.ev) c += e.second == t && e.first >= a && e.first < b;
  return c;
}

float firstStart(const Timeline& tl) {
  for (const auto& e : tl.ev)
    if (e.second == EventType::MusicStarted) return e.first;
  return -1.0f;
}
}  // namespace

TEST(MusicIsDetectedQuickly) {
  for (float bpm : {90.0f, 120.0f, 150.0f}) {
    synth::NoiseSynth room(0.0008f);
    synth::MusicSynth m(bpm, 0.5f);
    MusicDetector d;
    const Timeline tl = listen(
        [&](int16_t* o, size_t n, float t) {
          room.render(o, n);
          if (t >= 5.0f) mixIn(o, n, m);
        },
        20.0f, &d);
    const float at = firstStart(tl);
    CHECK(at >= 5.0f && at < 10.0f);
    CHECK(tl.stops == 0);
    CHECK_NEAR(d.features().bpm, bpm, bpm * 0.12f);  // tempo for the eye bounce
  }
}

TEST(PhoneMusicStartsAndStopsQuickly) {
  // A phone next to the robot: no bass, compressed, chords and a melody (the notes path).
  for (float bpm : {80.0f, 120.0f, 160.0f}) {
    synth::NoiseSynth room(0.0008f);
    synth::PhoneMusicSynth song(bpm, 0.25f);
    const Timeline tl = listen(
        [&](int16_t* o, size_t n, float t) {
          room.render(o, n);
          if (t >= 10.0f && t < 50.0f) mixIn(o, n, song);
        },
        60.0f);
    CHECK(countIn(tl, EventType::MusicStarted, 10.0f, 15.0f) == 1);
    CHECK(countIn(tl, EventType::MusicStopped, 50.0f, 54.0f) == 1);
    CHECK(tl.starts == 1 && tl.stops == 1);  // no dropouts while it plays
  }
}

TEST(QuietMusicIsIgnored) {
  // Far away / very soft (~-60 dBFS ≈ 42 dB SPL): not "for me".
  synth::NoiseSynth room(0.0008f);
  synth::PhoneMusicSynth song(110.0f, 0.004f);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= 5.0f) mixIn(o, n, song);
      },
      40.0f);
  CHECK(tl.starts == 0);
}

TEST(NeighboursMusicThroughTheWallIsIgnored) {
  // Bass through the wall: music, but quiet and dull — not next to the robot.
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth m(124.0f, 0.5f);
  synth::ThroughWall<synth::MusicSynth> wall(m, 0.02f);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= 5.0f) mixIn(o, n, wall);
      },
      60.0f);
  CHECK(tl.starts == 0);
}

TEST(MusicStopsWithinThreeSeconds) {
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth m(120.0f, 0.5f);
  MusicDetector d;
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= 5.0f && t < 20.0f) mixIn(o, n, m);
      },
      24.0f, &d);
  CHECK(countIn(tl, EventType::MusicStarted, 5.0f, 20.0f) == 1);
  CHECK(countIn(tl, EventType::MusicStopped, 20.0f, 23.0f) == 1);
  CHECK(!d.musicOn());
}

TEST(SilenceIsNotMusic) {
  synth::NoiseSynth n(0.0008f);
  const Timeline tl = listen([&](int16_t* o, size_t k, float) { n.render(o, k); }, 600.0f);
  CHECK(tl.starts == 0);
  CHECK(tl.louds == 0);
}

TEST(FanSwitchingOnIsNotMusic) {
  synth::NoiseSynth room(0.0008f), fan(0.05f);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t > 20.0f) mixIn(o, n, fan);
      },
      120.0f);
  CHECK(tl.starts == 0);
}

TEST(SteadyHumWithTicksIsNotMusic) {
  // A monitor / charger hum with a regular tick: loud, continuous, periodic — no notes, no band.
  for (float hz : {1.3f, 2.0f, 2.63f})
    for (float depth : {0.25f, 0.6f}) {
      synth::NoiseSynth room(0.0008f);
      synth::InterferenceSynth hum(0.05f, hz, depth);
      const Timeline tl = listen(
          [&](int16_t* o, size_t n, float t) {
            room.render(o, n);
            if (t > 5.0f) mixIn(o, n, hum);
          },
          90.0f);
      CHECK(tl.starts == 0);
    }
}

TEST(TalkingIsNotMusic) {
  for (uint32_t seed = 1; seed <= 5; ++seed) {
    synth::NoiseSynth room(0.0008f);
    synth::SpeechSynth talk(0.5f, seed * 13);
    const Timeline tl = listen(
        [&](int16_t* o, size_t n, float t) {
          room.render(o, n);
          if (t > 5.0f) mixIn(o, n, talk);
        },
        60.0f);
    CHECK(tl.starts == 0);
  }
}

TEST(CreakingBedIsNotMusic) {
  // The real complaint: getting up from the bed made the robot dance.
  for (uint32_t seed = 1; seed <= 6; ++seed) {
    synth::NoiseSynth room(0.0008f);
    synth::CreakSynth creak(0.4f, seed * 17);
    const Timeline tl = listen(
        [&](int16_t* o, size_t n, float t) {
          room.render(o, n);
          if (t > 5.0f) mixIn(o, n, creak);
        },
        60.0f);
    CHECK(tl.starts == 0);
  }
}

TEST(FootstepsAreNotMusic) {
  for (float step : {0.45f, 0.55f, 0.65f}) {
    synth::NoiseSynth room(0.0008f);
    synth::StepsSynth steps(0.5f, step);
    const Timeline tl = listen(
        [&](int16_t* o, size_t n, float t) {
          room.render(o, n);
          if (t > 5.0f) mixIn(o, n, steps);
        },
        60.0f);
    CHECK(tl.starts == 0);
  }
}

TEST(MetronomeIsNotMusicOrABang) {
  // A click track has no notes and nothing between the beats: not music (changed in update 12),
  // and its ticks are not sudden bangs either.
  synth::NoiseSynth room(0.0008f);
  synth::ClickSynth met(120.0f, 0.3f);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= 10.0f) mixIn(o, n, met);
      },
      60.0f);
  CHECK(tl.louds <= 1);  // at most the very first click
  CHECK(tl.starts == 0);
}

TEST(MusicOverTalkingStillDetected) {
  // People chatting in the room while a song plays next to the robot.
  synth::NoiseSynth room(0.0008f);
  synth::SpeechSynth talk(0.08f, 5);
  synth::PhoneMusicSynth song(104.0f, 0.3f);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        mixIn(o, n, talk);
        if (t >= 15.0f) mixIn(o, n, song);
      },
      40.0f);
  CHECK(countIn(tl, EventType::MusicStarted, 0.0f, 15.0f) == 0);
  CHECK(countIn(tl, EventType::MusicStarted, 15.0f, 22.0f) == 1);
}

TEST(MusicOverFanStillDetected) {
  synth::NoiseSynth room(0.0008f), fan(0.01f);
  synth::MusicSynth m(120.0f, 0.4f);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        mixIn(o, n, fan);
        if (t >= 15.0f) mixIn(o, n, m);
      },
      35.0f);
  CHECK(countIn(tl, EventType::MusicStarted, 15.0f, 22.0f) == 1);
}

TEST(EveryFistOnTheTableIsHeard) {
  synth::NoiseSynth room(0.0008f);
  synth::BangSynth bang(0.6f);
  float next = 30.0f;
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= next && next < 58.0f) {
          bang.hit();
          next += 3.0f;
        }
        mixIn(o, n, bang);
      },
      62.0f);
  CHECK(tl.louds == 10);
  CHECK(tl.starts == 0);
}

TEST(OwnSoundPausesDontFakeMusic) {
  // While the robot makes its own sounds the microphone is muted; the moment after such a
  // pause must not count as seconds of music at once.
  synth::NoiseSynth room(0.0008f);
  synth::InterferenceSynth hum(0.05f, 2.63f, 0.6f, 7);
  MusicDetector d;
  int16_t buf[512], x[512];
  uint32_t ms = 0;
  int starts = 0;
  while (ms < 300000) {
    if (ms % 8000 == 0 && ms > 20000) d.muteUntil(ms + 2500);
    room.render(buf, 512);
    hum.render(x, 512);
    synth::mixInto(buf, x, 512);
    ms += 32;
    Event e[4];
    const int n = micPush(d, buf, 512, ms, e, 4);
    for (int i = 0; i < n; ++i) starts += e[i].type == EventType::MusicStarted;
  }
  CHECK(starts == 0);
}

TEST(OwnSoundDoesNotStopTheSong) {
  // The robot squeaks while dancing (mic muted ~1.5 s): the song must go on afterwards.
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth m(120.0f, 0.5f);
  MusicDetector d;
  int16_t buf[512], x[512];
  uint32_t ms = 0;
  int starts = 0, stops = 0;
  while (ms < 40000) {
    room.render(buf, 512);
    if (ms >= 5000) {
      m.render(x, 512);
      synth::mixInto(buf, x, 512);
    }
    if (ms == 20000 || ms == 30016) d.muteUntil(ms + 1500);
    ms += 32;
    Event e[4];
    const int n = micPush(d, buf, 512, ms, e, 4);
    for (int i = 0; i < n; ++i) {
      starts += e[i].type == EventType::MusicStarted;
      stops += e[i].type == EventType::MusicStopped;
    }
  }
  CHECK(starts == 1);
  CHECK(stops == 0);
}

TEST(TempoAndBeatAreFollowed) {
  // While the song plays the detector keeps sending its tempo and when the latest beat was, so
  // the eyes can come down exactly on the beat. Kicks of the synthetic song are at 5 s + k·beat.
  for (float bpm : {110.0f, 128.0f, 160.0f}) {
    synth::NoiseSynth room(0.0008f);
    synth::MusicSynth m(bpm, 0.5f);
    MusicDetector d;
    int16_t buf[512], x[512];
    uint32_t ms = 0;
    int n = 0, bad = 0;
    float worst = 0.0f;
    while (ms < 35000) {
      room.render(buf, 512);
      if (ms >= 5000) {
        m.render(x, 512);
        synth::mixInto(buf, x, 512);
      }
      ms += 32;
      Event e[4];
      const int k = micPush(d, buf, 512, ms, e, 4);
      for (int i = 0; i < k; ++i) {
        if (e[i].type != EventType::MusicTempo || ms < 15000) continue;
        ++n;
        float folded = bpm;  // the eyes bounce in one octave: 128 → 64, 160 → 80
        while (folded >= 2.0f * cfg::kBounceMinBpm) folded *= 0.5f;
        if (std::fabs(e[i].intensity - folded) > folded * 0.03f) ++bad;
        const float beat = 60.0f / bpm;
        float ph = std::fmod(e[i].t / 1000.0f - 5.0f, beat);
        if (ph > 0.5f * beat) ph -= beat;
        worst = std::fabs(ph) > worst ? std::fabs(ph) : worst;
      }
    }
    CHECK(n >= 30);           // about twice a second
    CHECK(bad == 0);          // the right tempo, every time
    CHECK(worst < 0.050f);    // every reported beat within 50 ms of a real kick
  }
}

// The song's high points (update 14): when the drums pound on every beat of a fast song, the
// eyes bounce on every beat (128, not 64); in a calm half-time part, every other beat. Changes
// only between parts of the song: a few seconds each, never back and forth.
TEST(HighPointsBounceTwiceAsFast) {
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth m(128.0f, 0.5f);
  MusicDetector d;
  int16_t buf[512], x[512];
  uint32_t ms = 0, hypeAt = 0, calmAt = 0, hypeAgainAt = 0;
  int changes = 0;
  bool hype = false, on = false;
  float bpm = 0.0f;
  while (ms < 75000) {
    room.render(buf, 512);
    if (ms >= 5000) {
      m.setKickEvery(ms >= 30000 && ms < 50000 ? 2 : 1);  // calm part from 30 s to 50 s
      m.render(x, 512);
      synth::mixInto(buf, x, 512);
    }
    ms += 32;
    Event e[4];
    const int k = micPush(d, buf, 512, ms, e, 4);
    for (int i = 0; i < k; ++i) {
      on |= e[i].type == EventType::MusicStarted;
      if (e[i].type != EventType::MusicTempo) continue;
      bpm = e[i].intensity;
      const bool h = e[i].dirX > 0.5f;
      if (h != hype) {
        ++changes;
        if (h && hypeAt == 0) hypeAt = ms;
        else if (!h && calmAt == 0) calmAt = ms;
        else if (h && calmAt != 0 && hypeAgainAt == 0) hypeAgainAt = ms;
      }
      hype = h;
    }
  }
  CHECK(on);
  CHECK_NEAR(bpm, 64.0f, 2.0f);              // the song's tempo, in the bounce octave
  CHECK(hypeAt > 5000 && hypeAt < 15000);     // pounding: soon after the song starts
  CHECK(calmAt > 30000 && calmAt < 42000);    // the calm part calms the eyes down…
  CHECK(hypeAgainAt > 50000 && hypeAgainAt < 60000);  // …and the drums bring it back
  CHECK(changes == 3);                         // and nothing in between
}

// Update 40: songs whose drums only pound a little harder (they're counted at their own tempo,
// 60–120) have high points too: louder than the song's own average. Calm verse, loud chorus,
// calm verse, loud chorus — and quick: a few seconds into each part, nothing in between.
TEST(TheLoudPartsOfAnySongAreHighPoints) {
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth m(110.0f, 0.5f);
  MusicDetector d;
  int16_t buf[512], x[512];
  uint32_t ms = 0;
  std::vector<uint32_t> changes;
  bool hype = false;
  while (ms < 92000) {
    room.render(buf, 512);
    if (ms >= 5000) {
      const bool chorus = ((ms - 5000) / 20000) % 2 == 1;  // 25–45 s and 65–85 s, calm after
      m.setKickEvery(chorus ? 1 : 2);
      m.render(x, 512);
      if (!chorus)
        for (int16_t& v : x) v = static_cast<int16_t>(v * 0.6f);
      synth::mixInto(buf, x, 512);
    }
    ms += 32;
    Event e[4];
    const int k = micPush(d, buf, 512, ms, e, 4);
    for (int i = 0; i < k; ++i) {
      if (e[i].type != EventType::MusicTempo) continue;
      const bool h = e[i].dirX > 0.5f;
      if (h != hype) changes.push_back(ms);
      hype = h;
    }
  }
  CHECK(changes.size() == 4);
  if (changes.size() == 4) {
    CHECK(changes[0] > 25000 && changes[0] < 31000);  // the first chorus: within ~6 s
    CHECK(changes[1] > 45000 && changes[1] < 51000);  // the verse: calm again within ~6 s
    CHECK(changes[2] > 65000 && changes[2] < 71000);  // the second chorus
    CHECK(changes[3] > 85000 && changes[3] < 91000);  // and calm after it
  }
}

// Update 40: a half-time groove (kick on every other beat, hi-hats on every eighth) at 140–175
// BPM was taken at 2/3 of its tempo (140 → 93: three eighths) — the eyes bounced off the beat
// for the whole song. The kick drum decides between such related tempos now.
TEST(TheKickDrumPicksTheTempoNotThreeEighths) {
  for (float bpm : {140.0f, 150.0f, 165.0f, 175.0f}) {
    synth::NoiseSynth room(0.0008f);
    synth::MusicSynth m(bpm, 0.5f);
    m.setKickEvery(2);
    MusicDetector d;
    int16_t buf[512], x[512];
    uint32_t ms = 0;
    int good = 0, all = 0;
    const float want = bpm / 2.0f;  // the bounce octave (60–120)
    while (ms < 35000) {
      room.render(buf, 512);
      if (ms >= 5000) {
        m.render(x, 512);
        synth::mixInto(buf, x, 512);
      }
      ms += 32;
      Event e[4];
      const int k = micPush(d, buf, 512, ms, e, 4);
      for (int i = 0; i < k; ++i)
        if (e[i].type == EventType::MusicTempo && ms > 20000) {
          ++all;
          if (std::fabs(e[i].intensity - want) / want < 0.04f) ++good;
        }
    }
    CHECK(all >= 10);
    CHECK(good == all);
  }
}

TEST(CalmSongsNeverBounceFast) {
  // A steady groove with the kick only on the beats (hi-hats between them don't count), and a
  // calm half-time song: always every other beat.
  for (int kickEvery : {1, 2}) {
    synth::NoiseSynth room(0.0008f);
    synth::MusicSynth m(kickEvery == 1 ? 110.0f : 120.0f, 0.5f);
    m.setKickEvery(kickEvery);
    MusicDetector d;
    int16_t buf[512], x[512];
    uint32_t ms = 0;
    int tempos = 0, hype = 0;
    while (ms < 40000) {
      room.render(buf, 512);
      if (ms >= 5000) {
        m.render(x, 512);
        synth::mixInto(buf, x, 512);
      }
      ms += 32;
      Event e[4];
      const int k = micPush(d, buf, 512, ms, e, 4);
      for (int i = 0; i < k; ++i)
        if (e[i].type == EventType::MusicTempo) {
          ++tempos;
          hype += e[i].dirX > 0.5f;
        }
    }
    CHECK(tempos >= 30);
    CHECK(hype == 0);
  }
}

TEST(TempoChangeMidSongIsFollowed) {
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth slow(100.0f, 0.5f), fast(126.0f, 0.5f);
  MusicDetector d;
  int16_t buf[512], x[512];
  uint32_t ms = 0;
  float lastBpm = 0.0f, bpmAt20 = 0.0f;
  int stops = 0;
  while (ms < 40000) {
    room.render(buf, 512);
    if (ms >= 5000) {
      if (ms < 22000) slow.render(x, 512);
      else fast.render(x, 512);
      synth::mixInto(buf, x, 512);
    }
    ms += 32;
    Event e[4];
    const int k = micPush(d, buf, 512, ms, e, 4);
    for (int i = 0; i < k; ++i) {
      if (e[i].type == EventType::MusicTempo) lastBpm = e[i].intensity;
      stops += e[i].type == EventType::MusicStopped;
    }
    if (ms == 20000) bpmAt20 = lastBpm;
  }
  CHECK_NEAR(bpmAt20, 100.0f, 3.0f);
  CHECK_NEAR(lastBpm, 63.0f, 2.0f);   // the new speed (126, bounced every other beat), without stopping

  CHECK(stops == 0);
}

TEST(SingerAloneMidSongKeepsTheDance) {
  // A few seconds of only the singer in the middle of the song (here: talking-like voice, the
  // hardest case), then the band comes back: one dance, no stop, no second "start".
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth band(118.0f, 0.4f);
  synth::SpeechSynth voice(0.6f, 3);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= 5.0f && (t < 18.0f || t >= 22.0f)) mixIn(o, n, band);
        if (t >= 18.0f && t < 22.0f) mixIn(o, n, voice);
      },
      34.0f);
  CHECK(tl.starts == 1);
  CHECK(countIn(tl, EventType::MusicStopped, 5.0f, 34.0f) == 0);
}

TEST(SongComesBackAfterALongTalk) {
  // The song stops for a long chat (the dance ends), then plays again: it must be heard again
  // even though the room was loud meanwhile (the song never becomes "the room").
  synth::NoiseSynth room(0.0008f);
  synth::MusicSynth band(118.0f, 0.4f);
  synth::SpeechSynth voice(0.6f, 9);
  const Timeline tl = listen(
      [&](int16_t* o, size_t n, float t) {
        room.render(o, n);
        if (t >= 5.0f && t < 15.0f) mixIn(o, n, band);
        if (t >= 15.0f && t < 30.0f) mixIn(o, n, voice);
        if (t >= 30.0f) mixIn(o, n, band);
      },
      45.0f);
  CHECK(countIn(tl, EventType::MusicStarted, 5.0f, 15.0f) == 1);
  CHECK(countIn(tl, EventType::MusicStopped, 15.0f, 30.0f) == 1);
  CHECK(countIn(tl, EventType::MusicStarted, 30.0f, 37.0f) == 1);
}

TEST(MutedDetectorIgnoresAudio) {
  MusicDetector d;
  synth::MusicSynth m(120.0f, 0.5f);
  d.muteUntil(60000);
  uint32_t t = 0;
  int at = -1, stops = 0;
  CHECK(runDetector(d, m, 10, t, at, stops) == 0);
}

TEST(EverySoundRendersAndEnds) {
  for (int i = 1; i < static_cast<int>(SoundId::Count); ++i) {
    const SoundId id = static_cast<SoundId>(i);
    if (id == SoundId::Song && kSongClipSamples == 0) continue;  // update 51: no SongClip.inc here
    SoundPlayer p(16000);
    p.start(id, 1.0f, 1.0f);
    const size_t need = soundDurationMs(id) * 16 + 16000;  // the birthday song is ~10 s (update 38)
    std::vector<int16_t> buf(need > 16000 * 2 ? need : 16000 * 2);
    p.render(buf.data(), buf.size());
    int peak = 0;
    for (int16_t s : buf) peak = std::abs(s) > peak ? std::abs(s) : peak;
    CHECK(peak > 3000);
    CHECK(!p.playing());
    const size_t expect = soundDurationMs(id) * 16;
    CHECK(buf[expect + 10] == 0);
  }
}

TEST(HapticKickStart) {
  HapticPlayer h;
  h.start(HapticId::Purr, 0);
  CHECK(h.update(5) == cfg::kHapticKickDuty);   // kick
  CHECK(h.update(40) == 200);                   // settled duty
  CHECK(h.update(80) == 0);                     // pause
  CHECK(h.update(125) == cfg::kHapticKickDuty); // kick again after the pause
  h.update(5000);
  CHECK(!h.active());
}
