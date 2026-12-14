// Update 52.3: "Hey Ivy, we won!" — a 23 s show (fireworks, a fanfare, IEEE, a happy dance).
// And the three meal commands that "time to eat" already covers are gone.
#include <cstdint>
#include <cstring>
#include <vector>

#include "Robot.h"
#include "TestHarness.h"
#include "audio/SoundLibrary.h"
#include "display/VictoryShow.h"
#include "voice/VoiceCommands.h"

using namespace robot;

namespace {

struct Bot {
  Robot r;
  uint32_t now = 1000;
  uint32_t sec = 12 * 3600;
  std::vector<SoundId> sounds;  // every sound the robot sent to the speaker
  Bot() {
    r.begin(now, 11);
    r.setLight(0.8f, true);
    run(3000);
  }
  void run(uint32_t ms, bool head = false) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      if (now % 1000 == 0) ++sec;
      r.setTouch(head, false);
      r.tick(now, sec);
      SoundRequest s;
      while (r.popSound(s)) sounds.push_back(s.id);
      if (now % 30 == 0) r.render(now);
    }
  }
  void say(VoiceCommand c) {
    r.postEvent(makeEvent(EventType::VoiceWake, now));
    run(1500);
    r.postEvent(makeEvent(EventType::VoiceCommand, now, static_cast<float>(c), 0.4f));
    run(30);
  }
  int count(SoundId id) const {
    int n = 0;
    for (SoundId s : sounds) n += s == id ? 1 : 0;
    return n;
  }
  int litAll() {
    r.render(now);
    int n = 0;
    for (int y = 0; y < FrameBuffer::H; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x) n += r.frame().getPixel(x, y) ? 1 : 0;
    return n;
  }
};

VoiceCommand commandFor(const char* text) {
  for (int i = 0; i < kVoicePhraseCount; ++i)
    if (std::strcmp(kVoicePhrases[i].text, text) == 0) return kVoicePhrases[i].command;
  return VoiceCommand::Count;
}

}  // namespace

TEST(WeWonPhrasesAreThere) {
  CHECK(commandFor("we won") == VoiceCommand::WeWon);
  CHECK(commandFor("we did it") == VoiceCommand::WeWon);
  CHECK(commandFor("you won") == VoiceCommand::WeWon);
  CHECK(commandFor("i won") == VoiceCommand::WeWon);
  CHECK(std::strcmp(voiceCommandName(VoiceCommand::WeWon), "we won") == 0);
  // the meal commands "time to eat" covers are gone, the rest is still there
  CHECK(commandFor("eat breakfast") == VoiceCommand::Count);
  CHECK(commandFor("dinner time") == VoiceCommand::Eat);  // 55.4: back, as a way to say "time to eat"
  CHECK(commandFor("time to eat") == VoiceCommand::Eat);
  CHECK(commandFor("eat pizza") == VoiceCommand::EatPizza);
  CHECK(kVoicePhraseCount <= 400);  // MultiNet7's limit (esp-sr 2.5: ESP_MN_MAX_PHRASE_NUM; it was taken for 200)
}

TEST(TheVictorySoundIsAsLongAsTheShow) {
  CHECK(soundDurationMs(SoundId::Victory) == kVicEndMs);
  CHECK(std::strcmp(soundName(SoundId::Victory), "Victory") == 0);
  CHECK(soundSpec(SoundId::Victory).count > 100);
}

TEST(WeWonPlaysTheWholeShowThenItIsOverjoyed) {
  Bot b;
  b.say(VoiceCommand::WeWon);
  CHECK(b.r.victoryActive());
  CHECK(b.r.status().victoryActive);
  CHECK(b.count(SoundId::Victory) == 1);
  const size_t before = b.sounds.size();
  // every phase draws something
  const uint32_t steps[] = {500, 1500, 3000, 5000, 9000, 12000, 14500, 16500, 18500, 20000, 22000};
  uint32_t at = 30;
  for (uint32_t s : steps) {
    b.run(s - at);
    at = s;
    CHECK(b.r.victoryActive());
    CHECK(b.litAll() > 40);
  }
  // talking to it during the show doesn't cut the fanfare (the show owns the speaker)
  CHECK(b.sounds.size() == before);
  b.run(kVicEndMs - at + 300);
  CHECK(!b.r.victoryActive());
  CHECK(b.sounds.size() == before);  // nothing cut the long sound at the end either
  const FaceDirective d = b.r.behavior().face(b.now);
  CHECK(d.expr == Expression::Happy);
  CHECK(d.blush);
}

TEST(HoldingTheHeadEndsTheShowAndStopsTheFanfare) {
  Bot b;
  b.say(VoiceCommand::WeWon);
  b.run(5000);
  CHECK(b.r.victoryActive());
  const int happyBefore = b.count(SoundId::Happy);
  b.run(2300, true);
  b.run(100);
  CHECK(!b.r.victoryActive());
  CHECK(b.count(SoundId::Happy) > happyBefore);  // a newer sound stops the long one on the speaker
}

TEST(TheShowSkipsCueByCue) {
  VictoryShow v;
  v.start(1000);
  VictoryCue c[8];
  int n = v.poll(1000, c, 8);
  CHECK(n >= 1 && c[0] == VictoryCue::Start);
  int bursts = 0, big = 0, calm = 0, done = 0;
  for (uint32_t t = 1010; t <= 1000 + kVicEndMs + 100; t += 10) {
    n = v.poll(t, c, 8);
    for (int i = 0; i < n; ++i) {
      bursts += c[i] == VictoryCue::Burst;
      big += c[i] == VictoryCue::Big;
      calm += c[i] == VictoryCue::Calm;
      done += c[i] == VictoryCue::Done;
    }
  }
  CHECK(bursts == 9 && big == 3 && calm == 1 && done == 1);
  CHECK(!v.active() && v.completed());
  v.start(5000);
  v.poll(5000, c, 8);
  v.skip(6000);
  n = v.poll(6000, c, 8);
  CHECK(n == 1 && c[0] == VictoryCue::Done);
  CHECK(!v.active() && !v.completed());
}

// 52.3b: the hand-spelled phrases use only MultiNet's English phoneme letters (esp-sr multinet_g2p).
TEST(HandSpelledPhrasesUseMultiNetLetters) {
  const char* ok = "abcdefghijklmnopqrstuvwBDFGKLMNPRSTVWYZ ";
  int spelled = 0;
  for (int i = 0; i < kVoicePhraseCount; ++i) {
    const char* p = kVoicePhrases[i].phonemes;
    if (!p) continue;
    ++spelled;
    for (const char* c = p; *c; ++c) CHECK(std::strchr(ok, *c) != nullptr);
  }
  CHECK(spelled >= 15);
  CHECK(commandFor("i am sori") == VoiceCommand::Sorry);
  CHECK(commandFor("vel dan") == VoiceCommand::Praise);
  CHECK(commandFor("i hate you so much") == VoiceCommand::Insult);
}
