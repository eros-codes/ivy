// Update 54: the emotion engine on its own (behavior/Emotions).
#include <initializer_list>

#include "TestHarness.h"
#include "behavior/Emotions.h"
#include "config/Config.h"

using namespace robot;

namespace {
void age(Emotions& e, uint32_t& now, uint32_t ms, float love = 0.5f, uint32_t quietMs = 0) {
  for (uint32_t t = 0; t < ms; t += 1000) {
    now += 1000;
    e.update(1000.0f, now, love, quietMs + t, true, false, false);
  }
}
}  // namespace

TEST(EmoASmallGrudgeEndsWithOneSorry) {
  Emotions e;
  uint32_t now = 1000;
  age(e, now, 2000, 0.1f);  // not close: an insult hurts less
  e.insulted(now);
  CHECK(e.hurtShows());
  CHECK(!e.sulking());
  CHECK(e.apologized(now) == Emotions::Sorry::Forgiven);
  CHECK(!e.hurtShows());
}

TEST(EmoTheCloserTheMoreItHurts) {
  Emotions a, b;
  uint32_t now = 1000;
  age(a, now, 1000, 0.0f);
  age(b, now, 1000, 1.0f);
  a.insulted(now);
  b.insulted(now);
  CHECK(b.level(Emotion::Hurt) > a.level(Emotion::Hurt) + 0.15f);
}

TEST(EmoPettingFirstLetsASorryReachASulk) {
  Emotions alone, petted;
  uint32_t now = 1000;
  for (Emotions* e : {&alone, &petted}) {
    e->update(10.0f, now, 0.5f, 0, true, false, false);  // someone it's fond of
    e->insulted(now);
    e->insulted(now);
    CHECK(e->sulking());
  }
  petted.petted(now, 1.0f);
  const float before = alone.level(Emotion::Hurt);
  alone.apologized(now);
  petted.apologized(now);
  CHECK(before - alone.level(Emotion::Hurt) < 0.15f);           // a sorry alone barely reaches it
  CHECK(petted.level(Emotion::Hurt) < alone.level(Emotion::Hurt) - 0.25f);
}

TEST(EmoSorryForNothing) {
  Emotions e;
  CHECK(e.apologized(1000) == Emotions::Sorry::NothingToForgive);
}

TEST(EmoHitWhileHappyIsSadMoreThanScared) {
  Emotions happy, calm;
  happy.praised();
  happy.loved();
  CHECK(happy.level(Emotion::Joy) >= cfg::kEmoJoyShow);
  happy.hit(1000, 1.0f);
  calm.hit(1000, 1.0f);
  CHECK(happy.level(Emotion::Sadness) > calm.level(Emotion::Sadness));
  CHECK(calm.level(Emotion::Fear) > happy.level(Emotion::Fear));
}

TEST(EmoFearPassesQuickly) {
  Emotions e;
  uint32_t now = 1000;
  e.frightened(0.8f);
  CHECK(e.dominant() == Emotion::Fear);
  age(e, now, 30000);
  CHECK(e.level(Emotion::Fear) < 0.1f);
}

TEST(EmoLonelyAfterHoursWithoutKindness) {
  Emotions e;
  uint32_t now = 1000;
  age(e, now, 60000, 0.5f, cfg::kLonelyAfterMs + 3UL * 3600UL * 1000UL);
  CHECK(e.level(Emotion::Loneliness) > 0.03f);  // rising
  age(e, now, 2UL * 3600UL * 1000UL, 0.5f, cfg::kLonelyAfterMs + 3UL * 3600UL * 1000UL);
  CHECK(e.level(Emotion::Loneliness) > cfg::kEmoLonelyShow);
  e.petted(now, 1.0f);
  CHECK(e.level(Emotion::Loneliness) < cfg::kEmoLonelyShow);
}

TEST(EmoTheGrudgeAndItsScarSurviveARestart) {
  Emotions e;
  e.restore(0.5f, 0.06f);
  CHECK(e.hurtShows());
  CHECK(e.scar() > 0.05f);
  e.reset();  // a reset keeps the scar
  CHECK(e.scar() > 0.05f);
  CHECK(!e.hurtShows());
}

TEST(EmoTheScarNeverGoesBelowItsFloor) {
  Emotions e;
  uint32_t now = 1000;
  e.restore(0.0f, 0.1f);
  for (int d = 0; d < 120; ++d) {  // 120 days
    now += 24UL * 3600UL * 1000UL;
    e.update(24.0f * 3600.0f * 1000.0f, now, 0.5f, 0, false, true, false);
  }
  CHECK(e.scar() >= cfg::kEmoScarFloor * 0.99f);
  CHECK(e.scar() < 0.02f);
}

TEST(EmoJoyFromPettingWaitsForASorryWhileHurt) {
  Emotions hurt, fine;
  hurt.insulted(1000);
  hurt.petted(2000, 1.0f);
  fine.petted(2000, 1.0f);
  CHECK(hurt.level(Emotion::Joy) < fine.level(Emotion::Joy) * 0.5f);
}
