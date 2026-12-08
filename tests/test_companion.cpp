// Desk-companion behaviours: petting award, tickle, loud sounds, own activities, hiccups.
#include "../support/SignalSynth.h"
#include "Robot.h"
#include "TestHarness.h"
#include "audio/MusicDetector.h"
#include "behavior/BehaviorEngine.h"
#include "ui/GestureRecognizer.h"

using namespace robot;

namespace {
BehaviorContext day(uint32_t now) {
  BehaviorContext c;
  c.now = now;
  c.minuteOfDay = 12 * 60;
  c.lightAvailable = true;
  c.brightLong = true;
  return c;
}
}  // namespace

TEST(RestingFaceIsJustEyes) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  for (int i = 0; i < 5; ++i) b.handle(makeEvent(EventType::Pet, c.now), c);  // a very happy mood
  for (int i = 0; i < 30; ++i) { c.now += 1000; b.update(c); }
  CHECK(b.mood().valence > 0.3f);
  CHECK(b.face(c.now).expr == Expression::Neutral);  // no permanent smile
}

TEST(HighAffectionAndPositiveMoodShowsSubtleSmile) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  b.setAffection(0.8f);
  for (int i = 0; i < 3; ++i) {
    b.handle(makeEvent(EventType::Pet, c.now), c);
    c.now += 100;
  }
  c.now += 4000;
  b.update(c);
  CHECK(b.mood().expression() == Expression::Happy);
  CHECK(b.face(c.now).expr == Expression::Content);
}

TEST(LongPettingGivesBlushHeartsThenSmile) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  c.backDown = true;
  bool happyTremble = false, strongPurr = false, blush = false, heart = false;
  for (int i = 0; i < 80; ++i) {  // 8 s with the hand on the back
    c.now += 100;
    b.update(c);
    const FaceDirective d = b.face(c.now);
    happyTremble |= d.expr == Expression::Happy && d.purr == 1;
    strongPurr |= d.expr == Expression::Happy && d.purr == 2;
    blush |= d.blush;
    heart |= d.heartAt != 0;
  }
  CHECK(happyTremble);  // short: the happy face + a small tremble
  CHECK(strongPurr);    // long: purring harder
  CHECK(blush);
  CHECK(heart);
  c.backDown = false;
  c.now += 100;
  b.update(c);
  CHECK(b.face(c.now).expr == Expression::Content);  // the hand leaves: eyes open, a smile
  for (int i = 0; i < 40; ++i) { c.now += 100; b.update(c); }  // 4 s later
  CHECK(b.face(c.now).expr == Expression::Content);
  for (int i = 0; i < 30; ++i) { c.now += 100; b.update(c); }  // ~7 s after: just the eyes
  CHECK(b.face(c.now).expr == Expression::Neutral);
}

TEST(HeadAndBackSameFaceUntilLongPet) {
  BehaviorEngine bh, bb;
  bh.begin(0, 1);
  bb.begin(0, 1);
  BehaviorContext ch = day(0), cb = day(0);
  ch.headDown = true;
  cb.backDown = true;
  for (int i = 0; i < 10; ++i) {  // 1 s
    ch.now += 100;
    cb.now += 100;
    bh.update(ch);
    bb.update(cb);
  }
  FaceDirective h = bh.face(ch.now), k = bb.face(cb.now);
  CHECK(h.expr == Expression::Happy);
  CHECK(k.expr == Expression::Happy);
  CHECK(h.purr == 0 && h.squish == 0.0f && h.sway == 0.0f);  // head: just the happy face
  CHECK(k.purr == 1);                                        // back: + a small tremble
  for (int i = 0; i < 40; ++i) {  // 5 s total → long petting
    ch.now += 100;
    cb.now += 100;
    bh.update(ch);
    bb.update(cb);
  }
  h = bh.face(ch.now);
  k = bb.face(cb.now);
  CHECK(h.expr == Expression::Happy && h.squish > 0.0f && h.sway > 0.0f);
  CHECK(k.expr == Expression::Happy && k.purr == 2);
}

TEST(PetLaughs) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  b.handle(makeEvent(EventType::Tap, c.now), c);  // first touch of the day = greeting
  c.now += 5000;
  b.update(c);
  int laughs = 0;
  for (int i = 0; i < 10; ++i) {
    c.now += 2000;
    b.update(c);
    SoundRequest snd;
    while (b.popSound(snd)) {}
    c.backDown = true;  // the hand on its back
    for (int k = 0; k < 6; ++k) { c.now += 100; b.update(c); }
    b.handle(makeEvent(EventType::Pet, c.now), c);
    CHECK(b.face(c.now).expr == Expression::Happy);  // laughing eyes while petted
    while (b.popSound(snd)) laughs += snd.id == SoundId::Happy;
    c.backDown = false;
    c.now += 100;
    b.update(c);
    CHECK(b.face(c.now).expr == Expression::Content);  // released: normal eyes at once
  }
  CHECK(laughs >= 3);
}

TEST(ShortStrokeNoAward) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  c.backDown = true;
  for (int i = 0; i < 10; ++i) { c.now += 100; b.update(c); }  // 1 s
  c.backDown = false;
  c.now += 100;
  b.update(c);
  CHECK(b.face(c.now).expr == Expression::Content);  // a short smile
  CHECK(!b.face(c.now).blush);
  for (int i = 0; i < 35; ++i) { c.now += 100; b.update(c); }  // ~3.5 s later
  CHECK(b.face(c.now).expr == Expression::Neutral);
}

TEST(AlternatingHeadBackIsTickle) {
  GestureRecognizer g;
  uint32_t t = 0;
  int tickles = 0, seqs = 0;
  auto run = [&](bool h, bool bk, uint32_t ms) {
    for (uint32_t k = 0; k < ms; k += 10) {
      GestureEvent ev[8];
      const int n = g.update(t += 10, h, bk, ev, 8);
      for (int i = 0; i < n; ++i) {
        if (ev[i].type == GestureType::Tickle) ++tickles;
        if (ev[i].type == GestureType::HeadTapSeq && ev[i].count >= 2) ++seqs;
      }
    }
  };
  for (int i = 0; i < 4; ++i) {
    run(true, false, 120);
    run(false, false, 80);
    run(false, true, 120);
    run(false, false, 80);
  }
  run(false, false, 1000);
  CHECK(tickles >= 1);
  CHECK(seqs == 0);  // never mistaken for a double/triple head tap (clock / timer)
}

TEST(TickleGiggles) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(1000);
  b.handle(makeEvent(EventType::Tap, c.now), c);  // (the first touch of the day is a greeting)
  for (int i = 0; i < 40; ++i) { c.now += 100; b.update(c); }
  SoundRequest drop;
  while (b.popSound(drop)) {}
  b.handle(makeEvent(EventType::Tickle, c.now), c);
  CHECK(b.face(c.now).expr == Expression::Giggle);
  SoundRequest s;
  bool giggle = false;
  while (b.popSound(s)) giggle |= s.id == SoundId::Giggle;
  CHECK(giggle);
}

TEST(MissedYouIsAlsoTheDaysHello) {  // update 31
  BehaviorEngine b;
  BehaviorContext c;
  c.now = 1000;
  c.minuteOfDay = 9 * 60;
  c.lightAvailable = true;
  c.brightLong = true;
  b.begin(c.now, 3);
  for (int i = 0; i < 2 * 3600 + 600; ++i) {  // a long morning on its own
    c.now += 1000;
    c.minuteOfDay = 9 * 60 + i / 60;
    b.update(c);
  }
  CHECK(b.lonely());
  b.handle(makeEvent(EventType::Tap, c.now), c);
  CHECK(b.activeReaction() == ReactionKind::MissedYou);
  for (int i = 0; i < 20; ++i) {
    c.now += 1000;
    b.update(c);
  }
  b.handle(makeEvent(EventType::Tap, c.now), c);
  CHECK(b.activeReaction() != ReactionKind::Greeting);  // no "good morning" after "missed you"
  CHECK(b.exportState().greetedToday == 1);
}

TEST(TickleWakesFromSleep) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  b.forceActivity(Activity::Sleep, 0);
  b.handle(makeEvent(EventType::Tickle, c.now), c);
  CHECK(b.activity() == Activity::Idle);
}

TEST(ClapIsLoudSoundNotMusic) {
  MusicDetector d;
  synth::NoiseSynth quiet(0.001f);
  int16_t buf[512];
  uint32_t t = 0;
  int loud = 0, music = 0;
  for (int i = 0; i < 4 * 16000 / 512; ++i) {
    quiet.render(buf, 512);
    if (i == 60) for (int k = 0; k < 300; ++k) buf[k] = static_cast<int16_t>((k % 2 ? 1 : -1) * (20000 - k * 50));  // clap
    Event ev[2];
    const int n = d.push(buf, 512, t += 32, ev, 2);
    for (int k = 0; k < n; ++k) {
      loud += ev[k].type == EventType::LoudSound;
      music += ev[k].type == EventType::MusicStarted;
    }
  }
  CHECK(loud == 1);
  CHECK(music == 0);
}

TEST(LoudSoundMakesItJump) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(1000);
  b.handle(makeEvent(EventType::LoudSound, c.now, 25.0f), c);
  const FaceDirective d = b.face(c.now);
  CHECK(d.expr == Expression::Surprised);
  CHECK(d.hopAt != 0);
}

TEST(RepeatedBangsStartleLessAndLess) {
  // First bang: a real jump. The next ones: less. Then only a blink. After a quiet minute
  // it is jumpy again — like a creature getting used to a noise.
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(1000);
  int hops = 0, surprised = 0;
  for (int i = 0; i < 7; ++i) {
    c.now += 3000;
    b.update(c);
    b.handle(makeEvent(EventType::LoudSound, c.now, 25.0f), c);
    const FaceDirective d = b.face(c.now);
    hops += d.hopAt == c.now;
    surprised += d.expr == Expression::Surprised;
    if (i == 0) CHECK(d.hopAt == c.now);
    if (i == 6) CHECK(d.expr != Expression::Surprised);  // by now: just a blink
  }
  CHECK(hops >= 1 && hops <= 2);
  CHECK(surprised < 7);
  for (int i = 0; i < 90; ++i) { c.now += 1000; b.update(c); }  // a quiet minute and a half
  b.handle(makeEvent(EventType::LoudSound, c.now, 25.0f), c);
  CHECK(b.face(c.now).hopAt == c.now);
}

TEST(DoesItsOwnThingWhenLeftAlone) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  bool busy = false;
  for (int i = 0; i < 60 * 60; ++i) {  // an hour without anyone touching it
    c.now += 1000;
    b.update(c);
    busy |= b.solo() != Solo::None;
  }
  CHECK(busy);
  b.debugStartSolo(c.now);
  CHECK(b.solo() != Solo::None);
  b.handle(makeEvent(EventType::Tap, c.now), c);  // a touch ends it
  CHECK(b.solo() == Solo::None);
}

TEST(BusyFaceIsNormalWithShortMimics) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  b.handle(makeEvent(EventType::Tap, c.now), c);  // greeting out of the way
  for (int i = 0; i < 10; ++i) { c.now += 1000; b.update(c); }
  // Coding: normal eyes; now and then serious or annoyed for about a second — never sad.
  while (b.solo() != Solo::Coding) b.debugStartSolo(c.now);
  int neutral = 0, mimic = 0, sad = 0, longest = 0, run = 0;
  for (int i = 0; i < 900; ++i) {  // 90 s
    c.now += 100;
    b.update(c);
    if (b.solo() != Solo::Coding) break;
    const Expression e = b.face(c.now).expr;
    if (e == Expression::Neutral) { ++neutral; run = 0; }
    else {
      ++mimic;
      sad += e == Expression::Sad;
      longest = ++run > longest ? run : longest;
      CHECK(e == Expression::Focused || e == Expression::Angry);
    }
  }
  CHECK(neutral > mimic * 10);
  CHECK(mimic >= 1);
  CHECK(longest <= 15);  // ~1 s, never more than 1.5 s
  CHECK(sad == 0);
}

TEST(HiccupBout) {
  BehaviorEngine b;
  b.begin(0, 1);
  BehaviorContext c = day(0);
  b.debugHiccups(c.now);
  int hics = 0;
  for (int i = 0; i < 300; ++i) {
    c.now += 100;
    b.update(c);
    SoundRequest s;
    while (b.popSound(s)) hics += s.id == SoundId::Hic;
  }
  CHECK(hics >= 4 && hics <= 6);
}

TEST(MusicNotesFloat) {
  FaceRenderer r;
  FrameBuffer fb;
  r.begin(3, 0);
  FaceInput in;
  in.bounceBpm = 120.0f;
  in.bounceAmp = 3.0f;
  bool sideLit = false;
  for (uint32_t t = 0; t < 6000; t += 33) {
    r.render(t, in, fb);
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 10; ++x) sideLit |= fb.getPixel(x, y) || fb.getPixel(127 - x, y);
  }
  CHECK(sideLit);
}
