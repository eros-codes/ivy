// Update 38: the birthday (Persian calendar) — asked once after starting up, set by touch, and
// celebrated with a cake, a song and candles you blow out — and setting the clock by touch.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Robot.h"
#include "TestHarness.h"
#include "audio/BlowDetector.h"
#include "audio/SoundLibrary.h"
#include "config/Config.h"
#include "display/BirthdayParty.h"
#include "display/FaceRenderer.h"
#include "display/Font5x7.h"
#include "util/Jalali.h"

using namespace robot;

namespace {

struct Bot {
  Robot r;
  uint32_t now = 1000;
  uint32_t sec = 12 * 3600;
  Bot() {
    r.begin(now, 42);
    r.setLight(0.8f, true);
  }
  void run(uint32_t ms, bool head = false, bool back = false) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      if (now % 1000 == 0) sec = (sec + 1) % 86400u;
      r.setTouch(head, back);
      r.tick(now, sec);
      int h = 0, m = 0;
      if (applyClock && r.takeClockSet(h, m)) sec = static_cast<uint32_t>(h * 3600 + m * 60);  // the platform's clock
    }
  }
  void tapHead(int times) {
    for (int i = 0; i < times; ++i) { run(80, true); run(120); }
  }
  void tapBack(int times) {
    for (int i = 0; i < times; ++i) { run(80, false, true); run(120); }
  }
  void tapHeadSlow(int times) {  // one by one, each a single tap
    for (int i = 0; i < times; ++i) { run(80, true); run(450); }
  }
  void holdHead() { run(2300, true); run(100); }
  UiView view() { return r.ui().view(now, static_cast<int>(sec / 3600u), static_cast<int>((sec / 60u) % 60u)); }
  UiMode mode() { return r.status().uiMode; }
  bool applyClock = false;
};

// 2026-11-02 = 11 Aban 1405
const uint16_t kAban11 = static_cast<uint16_t>(days2000FromGregorian(2026, 11, 2));

uint32_t lcg(uint32_t& s) {
  s = s * 1664525u + 1013904223u;
  return s;
}
float noise(uint32_t& s) { return static_cast<float>(static_cast<int32_t>(lcg(s) >> 8) - (1 << 23)) / (1 << 23); }

}  // namespace

// ------------------------------------------------------------ calendar ----
TEST(PersianCalendarKnownDates) {
  JalaliDate j = jalaliFromDays2000(kAban11);
  CHECK(j.year == 1405 && j.month == 8 && j.day == 11);
  j = jalaliFromDays2000(days2000FromGregorian(2026, 3, 21));  // Nowruz 1405
  CHECK(j.year == 1405 && j.month == 1 && j.day == 1);
  j = jalaliFromDays2000(days2000FromGregorian(2025, 3, 20));  // 1403 was a leap year
  CHECK(j.year == 1403 && j.month == 12 && j.day == 30);
  j = jalaliFromDays2000(0);  // 2000-01-01
  CHECK(j.year == 1378 && j.month == 10 && j.day == 11);
  CHECK(jalaliLeap(1403) && !jalaliLeap(1404));
  CHECK(jalaliMonthDays(1404, 12) == 29 && jalaliMonthDays(1403, 12) == 30 && jalaliMonthDays(0, 12) == 30);
  CHECK(jalaliMonthDays(1405, 6) == 31 && jalaliMonthDays(1405, 7) == 30);
  int y = 0, m = 0, d = 0;  // and back (the robot keeps the date when the time is set by touch)
  gregorianFromDays2000(kAban11, y, m, d);
  CHECK(y == 2026 && m == 11 && d == 2);
}

TEST(BornOn30EsfandItsKeptOnThe29thInOtherYears) {
  CHECK(jalaliIsBirthday(12, 30, JalaliDate{1403, 12, 30}));
  CHECK(!jalaliIsBirthday(12, 30, JalaliDate{1403, 12, 29}));  // a leap year has the 30th
  CHECK(jalaliIsBirthday(12, 30, JalaliDate{1404, 12, 29}));   // 1404 hasn't
  CHECK(!jalaliIsBirthday(12, 29, JalaliDate{1404, 12, 28}));
  CHECK(jalaliIsBirthday(8, 11, jalaliFromDays2000(kAban11)));
}

// ------------------------------------------------------- the clock ----
TEST(HoldOnTheClockSetsTheHourThenTheMinute) {
  Bot b;
  b.tapHead(2);
  b.run(500);
  CHECK(b.mode() == UiMode::Clock);
  b.holdHead();
  CHECK(b.view().editStage == 1);
  CHECK(b.view().editA == 12);
  b.tapHeadSlow(3);  // +1 each
  CHECK(b.view().editA == 15);
  b.holdHead();
  CHECK(b.view().editStage == 2);
  b.tapBack(1);  // -1: 00 → 59
  b.run(400);
  CHECK(b.view().editB == 59);
  int h = -1, m = -1;
  CHECK(!b.r.takeClockSet(h, m));  // nothing saved yet
  b.holdHead();
  CHECK(b.r.takeClockSet(h, m));
  CHECK(h == 15 && m == 59);
  CHECK(b.mode() == UiMode::Clock);
  CHECK(b.view().editStage == 0);
  CHECK(b.view().savedFlash);
  CHECK(b.view().clockHour == 15 && b.view().clockMinute == 59);  // shown at once
  CHECK(!b.r.takeClockSet(h, m));  // once
}

TEST(WhileSettingADoubleTapIsTwoStepsNotTheTimer) {
  Bot b;
  b.tapHead(2);
  b.run(500);
  b.holdHead();
  b.tapHead(2);  // a quick double tap
  b.run(800);    // (long past the double-tap window)
  CHECK(b.mode() == UiMode::Clock);
  CHECK(b.view().editStage == 1);
  CHECK(b.view().editA == 14);
  b.tapBack(2);  // ...and on the back it isn't the dice
  b.run(800);
  CHECK(b.mode() == UiMode::Clock);
  CHECK(b.view().editA == 12);
  b.tapHead(3);
  b.run(800);
  CHECK(b.view().editA == 15);
}

TEST(WithoutHoldingTheClockStillGoesOnToTheTimer) {
  Bot b;
  b.tapHead(2);
  b.run(500);
  b.tapHead(2);
  b.run(500);
  CHECK(b.mode() == UiMode::TimerSetup);
}

TEST(HoursAndMinutesWrapAround) {
  Bot b;
  b.sec = 23 * 3600 + 58 * 60;
  b.tapHead(2);
  b.run(500);
  b.holdHead();
  b.tapHeadSlow(2);
  CHECK(b.view().editA == 1);  // 23 → 0 → 1
  b.holdHead();
  b.tapHeadSlow(3);
  CHECK(b.view().editB == 1);  // 58 → 59 → 0 → 1
}

TEST(SettingTheClockLeftAloneSavesNothing) {
  Bot b;
  b.tapHead(2);
  b.run(500);
  b.holdHead();
  b.tapHeadSlow(2);
  b.run(cfg::kUiModeIdleMs + 1000);  // the usual few seconds: still setting
  CHECK(b.view().editStage == 1);
  b.run(cfg::kUiEditIdleMs);
  CHECK(b.mode() == UiMode::Face);
  int h, m;
  CHECK(!b.r.takeClockSet(h, m));
}

TEST(ItStaysAwakeWhileTheClockIsBeingSet) {
  Bot b;
  b.tapHead(2);
  b.run(500);
  b.holdHead();
  b.run(cfg::kUiModeIdleMs + 2000);
  CHECK(b.r.ui().toolInUse(b.now));
}

TEST(MovingTheClockPastMidnightByHandIsNotANewDay) {
  Bot b;
  b.applyClock = true;
  b.sec = 23 * 3600;
  b.run(1000);
  const uint32_t days = b.r.persistentState().dayIndex;
  b.tapHead(2);
  b.run(500);
  b.holdHead();
  b.tapHeadSlow(2);  // 23 → 1
  b.holdHead();
  b.holdHead();      // saved: 01:00
  CHECK(b.sec / 3600u == 1);
  b.run(2000);
  CHECK(b.r.persistentState().dayIndex == days);
}

// ---------------------------------------------------- the birthday ----
TEST(AskedForTheBirthdayAfterStartingUp) {
  Bot b;
  b.r.askBirthdayIfUnknown();
  b.run(cfg::kBirthdayAskDelayMs - 500);
  CHECK(b.mode() == UiMode::Face);
  b.run(1000);
  CHECK(b.mode() == UiMode::BirthdayAsk);
  CHECK(b.r.ui().toolInUse(b.now));
}

TEST(NoMeansNotAskedAgain) {
  Bot b;
  b.r.askBirthdayIfUnknown();
  b.run(cfg::kBirthdayAskDelayMs + 500);
  CHECK(b.mode() == UiMode::BirthdayAsk);
  b.tapBack(1);
  b.run(300);
  CHECK(b.mode() == UiMode::Face);
  CHECK(b.r.stateDirty());
  CHECK(b.r.saveSoon());  // "no" is kept right away too (update 43)
  const PersistentState s = b.r.persistentState();
  CHECK((s.birthdayFlags & PersistentState::kBirthdayAsked) != 0);
  CHECK(s.birthdayMonth == 0);
  Bot again;  // switched on again
  again.r.restoreState(s);
  again.r.askBirthdayIfUnknown();
  again.run(cfg::kBirthdayAskDelayMs + 3000);
  CHECK(again.mode() == UiMode::Face);
}

TEST(NobodyAnswersTheQuestionGoesAndCountsAsAsked) {
  Bot b;
  b.r.askBirthdayIfUnknown();
  b.run(cfg::kBirthdayAskDelayMs + 500);
  CHECK(b.mode() == UiMode::BirthdayAsk);
  b.run(cfg::kBirthdayAskIdleMs + 500);
  CHECK(b.mode() == UiMode::Face);
  CHECK((b.r.persistentState().birthdayFlags & PersistentState::kBirthdayAsked) != 0);
}

TEST(OnlyAskedWhenAskedForAndNotKnown) {
  Bot b;  // the platform didn't ask for it (tests, a robot whose memory isn't loaded yet)
  b.run(cfg::kBirthdayAskDelayMs + 2000);
  CHECK(b.mode() == UiMode::Face);
  Bot k;
  k.r.setBirthday(3, 5);
  k.r.askBirthdayIfUnknown();
  k.run(cfg::kBirthdayAskDelayMs + 2000);
  CHECK(k.mode() == UiMode::Face);
}

TEST(YesThenMonthAndDayByTouch) {
  Bot b;
  b.r.askBirthdayIfUnknown();
  b.run(cfg::kBirthdayAskDelayMs + 500);
  b.tapHead(1);  // yes
  b.run(300);
  CHECK(b.mode() == UiMode::Birthday);
  CHECK(b.view().editStage == 1 && b.view().editA == 1 && b.view().editB == 1);
  b.tapHeadSlow(7);  // Aban (8)
  CHECK(b.view().editA == 8);
  b.holdHead();
  CHECK(b.view().editStage == 2);
  b.tapHeadSlow(10);
  CHECK(b.view().editB == 11);
  b.holdHead();
  CHECK(b.r.birthdayMonth() == 8 && b.r.birthdayDay() == 11);
  CHECK(b.mode() == UiMode::Birthday && b.view().savedFlash);
  CHECK(b.r.stateDirty());
  CHECK(b.r.saveSoon());  // update 43: saved right away, not after 10 minutes
  const PersistentState s = b.r.persistentState();
  CHECK(s.birthdayMonth == 8 && s.birthdayDay == 11 && (s.birthdayFlags & PersistentState::kBirthdayAsked));
  Bot again;
  again.r.restoreState(s);
  CHECK(again.r.birthdayMonth() == 8 && again.r.birthdayDay() == 11);
}

TEST(TheBirthdayToolChangesItLater) {
  Bot b;
  b.r.setBirthday(6, 31);
  for (int i = 0; i < 3; ++i) {  // dice, coin, birthday
    b.tapBack(2);
    b.run(500);
  }
  CHECK(b.mode() == UiMode::Birthday);
  CHECK(b.view().birthdayMonth == 6 && b.view().birthdayDay == 31);
  b.holdHead();
  CHECK(b.view().editA == 6 && b.view().editB == 31);
  b.tapHeadSlow(1);  // Mehr has 30 days: the 31st comes down to the 30th
  CHECK(b.view().editA == 7 && b.view().editB == 30);
  b.holdHead();
  b.tapHeadSlow(1);  // 30 → 1
  CHECK(b.view().editB == 1);
  b.tapBack(2);  // 1 → 30 → 29
  b.run(500);
  CHECK(b.view().editB == 29);
  b.holdHead();
  CHECK(b.r.birthdayMonth() == 7 && b.r.birthdayDay() == 29);
}

TEST(PettingDuringTheQuestionIsJustPetting) {
  Bot b;
  b.r.askBirthdayIfUnknown();
  b.run(cfg::kBirthdayAskDelayMs + 500);
  b.run(1200, false, true);  // a hand on the back
  b.run(300);
  CHECK(b.mode() == UiMode::Face);
  CHECK((b.r.persistentState().birthdayFlags & PersistentState::kBirthdayAsked) != 0);
}

// ------------------------------------------------------- the party ----
namespace {
void birthdayToday(Bot& b) {
  b.r.setBirthday(8, 11);
  b.r.setCalendarDay(kAban11);
  b.run(100);
}
bool songQueued(Bot& b) {
  SoundRequest s;
  bool song = false;
  while (b.r.popSound(s))
    if (s.id == SoundId::BirthdaySong) song = true;
  return song;
}
}  // namespace

TEST(OnItsBirthdayItCelebratesWhenSomeoneIsThere) {
  Bot b;
  birthdayToday(b);
  b.run(3000);
  CHECK(!b.r.partyActive());  // nobody around yet
  b.r.postEvent(makeEvent(EventType::PersonAppeared, b.now));
  bool started = false, song = false;
  for (int i = 0; i < 600 && !song; ++i) {
    b.run(10);
    started = started || b.r.partyActive();
    song = songQueued(b) || song;
  }
  CHECK(started);
  CHECK(song);
  CHECK(b.r.status().partyActive);
  CHECK(b.r.party().candlesLit(b.now) == cfg::kPartyCandles);
  // blowing during the song does nothing (the microphone hears the song anyway)
  b.r.postEvent(makeEvent(EventType::Blow, b.now));
  b.run(100);
  CHECK(b.r.party().candlesLit(b.now) == cfg::kPartyCandles);
  CHECK(!b.r.partyWantsBlow(b.now));
  b.run(soundDurationMs(SoundId::BirthdaySong) + 500);
  CHECK(b.r.partyWantsBlow(b.now));
  b.r.postEvent(makeEvent(EventType::Blow, b.now));
  b.run(cfg::kPartyCandleStepMs * cfg::kPartyCandles + 100);
  CHECK(b.r.party().candlesLit(b.now) == 0);
  CHECK(b.r.party().blownBySomeone());
  b.run(cfg::kPartyCheerMs + 1500);
  CHECK(!b.r.partyActive());
  CHECK(b.r.persistentState().partyDay == kAban11);
  // once a day: seen again the same day, no second party
  b.r.postEvent(makeEvent(EventType::PersonLeft, b.now));
  b.run(2000);
  b.r.postEvent(makeEvent(EventType::PersonAppeared, b.now));
  b.run(5000);
  CHECK(!b.r.partyActive());
}

TEST(ATouchCountsAsSomeoneBeingThere) {
  Bot b;
  birthdayToday(b);
  b.tapHead(1);
  b.run(3000);
  CHECK(b.r.partyActive());
}

TEST(NobodyBlowsSoItBlowsThemOutItself) {
  Bot b;
  birthdayToday(b);
  b.r.startParty(b.now);
  b.run(cfg::kPartyAppearMs + soundDurationMs(SoundId::BirthdaySong) + cfg::kPartyBlowWaitMs - 1000);
  CHECK(b.r.party().candlesLit(b.now) == cfg::kPartyCandles);
  b.run(2500);
  CHECK(b.r.party().candlesLit(b.now) == 0);
  CHECK(!b.r.party().blownBySomeone());
  b.run(cfg::kPartyCheerMs + 1000);
  CHECK(!b.r.partyActive());
}

TEST(HoldingTheHeadEndsTheParty) {
  Bot b;
  birthdayToday(b);
  b.r.startParty(b.now);
  b.run(3000);
  CHECK(b.r.partyActive());
  b.holdHead();
  CHECK(!b.r.partyActive());
}

TEST(NoPartyOnOtherDaysOrWithoutADate) {
  Bot b;
  b.r.setBirthday(8, 12);  // tomorrow
  b.r.setCalendarDay(kAban11);
  b.r.postEvent(makeEvent(EventType::PersonAppeared, b.now));
  b.run(5000);
  CHECK(!b.r.partyActive());
  Bot n;  // the date isn't known
  n.r.setBirthday(8, 11);
  n.r.postEvent(makeEvent(EventType::PersonAppeared, n.now));
  n.run(5000);
  CHECK(!n.r.partyActive());
  Bot c;  // the clock lost its power
  c.r.setBirthday(8, 11);
  c.r.setCalendarDay(kAban11);
  c.r.setClockKnown(false);
  c.r.postEvent(makeEvent(EventType::PersonAppeared, c.now));
  c.run(5000);
  CHECK(!c.r.partyActive());
}

TEST(ThePartyComesBackNextYear) {
  Bot b;
  birthdayToday(b);
  b.r.startParty(b.now);
  b.holdHead();
  CHECK(b.r.persistentState().partyDay == kAban11);
  const uint16_t nextYear = static_cast<uint16_t>(days2000FromGregorian(2027, 11, 2));
  CHECK(jalaliFromDays2000(nextYear).month == 8 && jalaliFromDays2000(nextYear).day == 11);
  b.r.setCalendarDay(nextYear);
  b.r.postEvent(makeEvent(EventType::PersonAppeared, b.now));
  b.run(5000);
  CHECK(b.r.partyActive());
}

TEST(ThePartyDrawsACakeAndKeepsOtherSoundsOff) {
  Bot b;
  birthdayToday(b);
  b.r.startParty(b.now);
  b.run(cfg::kPartyAppearMs + 300);
  b.r.render(b.now);
  int plate = 0;
  for (int x = 30; x < 98; ++x) plate += b.r.frame().getPixel(x, 63) ? 1 : 0;
  CHECK(plate > 50);
  songQueued(b);
  b.r.postEvent(makeEvent(EventType::StrongHit, b.now));  // would "oof"
  b.run(500);
  SoundRequest s;
  CHECK(!b.r.popSound(s));  // nothing may cut the song
}

// ---------------------------------------------------------- blowing ----
namespace {
int blowEvents(BlowDetector& d, const std::vector<int16_t>& pcm, uint32_t& t) {
  int n = 0;
  for (size_t i = 0; i < pcm.size(); i += 160) {  // 10 ms chunks
    const size_t k = pcm.size() - i < 160 ? pcm.size() - i : 160;
    t += 10;
    if (d.push(pcm.data() + i, k, t)) ++n;
  }
  return n;
}
std::vector<int16_t> room(int ms, uint32_t& seed) {
  std::vector<int16_t> v(static_cast<size_t>(ms) * 16);
  for (auto& s : v) s = static_cast<int16_t>(noise(seed) * 60.0f);  // a quiet room
  return v;
}
std::vector<int16_t> blowSound(int ms, uint32_t& seed, float amp, bool rumbly) {
  std::vector<int16_t> v(static_cast<size_t>(ms) * 16);
  float lp = 0.0f;
  for (auto& s : v) {
    float x = noise(seed);
    if (rumbly) {  // breath on a microphone is mostly low rumble (below ~60 Hz here)
      lp += (x - lp) * 0.02f;
      x = lp * 9.0f;
    }
    float y = x * amp;
    y = y > 32767.0f ? 32767.0f : (y < -32768.0f ? -32768.0f : y);
    s = static_cast<int16_t>(y);
  }
  return v;
}
void append(std::vector<int16_t>& a, const std::vector<int16_t>& b) { a.insert(a.end(), b.begin(), b.end()); }
}  // namespace

TEST(ABlowIsHeardOnce) {
  uint32_t seed = 7, t = 0;
  BlowDetector d;
  std::vector<int16_t> s = room(1500, seed);
  append(s, blowSound(700, seed, 12000.0f, false));
  append(s, room(500, seed));
  CHECK(blowEvents(d, s, t) == 1);
  // a rumbling one, close to the microphone
  BlowDetector d2;
  std::vector<int16_t> r = room(1500, seed);
  append(r, blowSound(700, seed, 9000.0f, true));
  append(r, room(500, seed));
  t = 0;
  CHECK(blowEvents(d2, r, t) == 1);
  // two blows: two
  BlowDetector d3;
  std::vector<int16_t> two = room(1500, seed);
  append(two, blowSound(600, seed, 12000.0f, false));
  append(two, room(2000, seed));
  append(two, blowSound(600, seed, 12000.0f, false));
  t = 0;
  CHECK(blowEvents(d3, two, t) == 2);
}

TEST(ABlowRightWhenTheCandlesStartWaitingIsHeardToo) {
  uint32_t seed = 5, t = 0;
  BlowDetector d;
  const std::vector<int16_t> before = room(1500, seed);  // the room, while the cake isn't listening yet
  for (size_t i = 0; i < before.size(); i += 160) d.push(before.data() + i, 160, t += 10, false);
  CHECK(blowEvents(d, blowSound(700, seed, 12000.0f, false), t) == 1);  // blowing from the first moment
}

TEST(AShortPuffAClapOrAQuietHissIsNotABlow) {
  uint32_t seed = 9, t = 0;
  BlowDetector d;
  std::vector<int16_t> s = room(1500, seed);
  append(s, blowSound(150, seed, 15000.0f, false));  // a clap / a puff
  append(s, room(800, seed));
  append(s, blowSound(800, seed, 400.0f, false));    // a hiss from afar
  append(s, room(500, seed));
  CHECK(blowEvents(d, s, t) == 0);
}

TEST(TalkingOrSingingIntoItIsNotABlow) {
  uint32_t seed = 11, t = 0;
  BlowDetector d;
  std::vector<int16_t> s = room(1500, seed);
  // "aaaah", loud: a 150 Hz voice with harmonics, for a second
  for (int i = 0; i < 16000; ++i) {
    const float ph = 2.0f * 3.14159265f * 150.0f * i / 16000.0f;
    float v = 0.0f;
    for (int h = 1; h <= 8; ++h) v += std::sin(h * ph) / h;
    s.push_back(static_cast<int16_t>(v * 9000.0f + noise(seed) * 300.0f));
  }
  append(s, room(500, seed));
  // talking: loud bursts with gaps between the syllables (~5 a second)
  for (int k = 0; k < 8; ++k) {
    append(s, blowSound(120, seed, 9000.0f, false));
    append(s, room(80, seed));
  }
  append(s, room(500, seed));
  CHECK(blowEvents(d, s, t) == 0);
}

// ------------------------------------------------------ the pictures ----
TEST(TheNewLettersExist) {
  for (char c : {'B', 'F', 'G', 'H', 'K', 'M', 'V', 'W', 'Y', '/'}) {
    const uint8_t* g = font5x7Glyph(c);
    CHECK(g != font5x7Glyph(' '));
  }
  CHECK(soundDurationMs(SoundId::BirthdaySong) > 9000 && soundDurationMs(SoundId::BirthdaySong) < 11000);
}

TEST(TheQuestionAndTheSettingScreensShowTheirWords) {
  FaceRenderer fr;
  fr.begin(1, 0);
  FrameBuffer fb;
  FaceInput in;
  auto footerPixels = [&]() {
    int n = 0;
    for (int y = 53; y <= 60; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x) n += fb.getPixel(x, y) ? 1 : 0;
    return n;
  };
  in.ui.mode = UiMode::BirthdayAsk;
  fr.render(1000, in, fb);
  CHECK(footerPixels() > 40);  // HEAD:YES  BACK:NO
  int cake = 0;
  for (int x = 48; x < 80; ++x) cake += fb.getPixel(x, 21) ? 1 : 0;  // the small cake's plate
  CHECK(cake > 20);
  in.ui.mode = UiMode::Clock;
  in.ui.editStage = 1;
  in.ui.editA = 15;
  in.ui.editB = 30;
  fr.render(1000, in, fb);  // (1000 / 300) % 3 == 0: the hour is shown
  CHECK(footerPixels() > 20);  // SET HOUR
  int digitsShown = 0;
  for (int y = 20; y < 40; ++y)
    for (int x = 20; x < 50; ++x) digitsShown += fb.getPixel(x, y) ? 0 : 1;  // black digits in the white eye
  fr.render(2 * cfg::kEditBlinkMs + 10, in, fb);  // the hidden part of the blink
  int digitsHidden = 0;
  for (int y = 20; y < 40; ++y)
    for (int x = 20; x < 50; ++x) digitsHidden += fb.getPixel(x, y) ? 0 : 1;
  CHECK(digitsHidden < digitsShown);
  in.ui.mode = UiMode::Birthday;
  in.ui.editStage = 0;
  in.ui.birthdayMonth = 0;
  fr.render(1000, in, fb);
  CHECK(footerPixels() > 30);  // HOLD HEAD: SET
}

// Update 43: only the birthday hurries the save; once saved, nothing waits.
TEST(OnlyTheBirthdayIsSavedRightAway) {
  Bot b;
  CHECK(!b.r.saveSoon());
  b.r.postEvent(makeEvent(EventType::Pet, b.now));
  b.run(500);
  CHECK(!b.r.saveSoon());  // a pet waits for the usual 10-minute save
  b.r.setBirthday(2, 19);
  CHECK(b.r.saveSoon());
  b.r.markStateSaved();
  CHECK(!b.r.saveSoon());
  CHECK(!b.r.stateDirty());
}
