// Voice commands (update 24): "Hi ESP" → "!" + "woo-ee?", then a command — what the robot does.
// (The recogniser runs on the ESP32; here the events it sends are given directly.)
#include <cstring>
#include <initializer_list>

#include "Robot.h"
#include <cstdio>
#include <cstdlib>

#include "TestHarness.h"
#include "voice/VoiceCommands.h"

using namespace robot;

namespace {
struct Bot {
  Robot r;
  uint32_t now = 1000;
  uint32_t sec = 12 * 3600;  // noon
  explicit Bot(uint32_t secondsOfDay = 12 * 3600) : sec(secondsOfDay) {
    r.begin(now, 7);
    r.setLight(0.8f, true);
    run(3000);
  }
  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      if (now % 1000 == 0) ++sec;
      r.tick(now, sec);
      if (now % 30 == 0) r.render(now);  // (the shown expression comes from the renderer)
    }
  }
  // update 54: hours at a time (one tick a second, no drawing)
  void runCoarse(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) {
      now += 1000;
      ++sec;
      r.tick(now, sec);
    }
  }
  void wake() {
    r.postEvent(makeEvent(EventType::VoiceWake, now));
    run(30);
  }
  void say(VoiceCommand c) {
    wake();
    run(1500);
    r.postEvent(makeEvent(EventType::VoiceCommand, now, static_cast<float>(c), 0.4f));
    run(30);
  }
  bool soundWas(SoundId id) {
    SoundRequest s;
    bool found = false;
    while (r.popSound(s)) found |= s.id == id;
    return found;
  }
  FaceDirective face() { return r.behavior().face(now); }
  // the day's first hello is behind it (the first touch or word of the day is a greeting)
  void greeted() {
    say(VoiceCommand::Hello);
    run(4000);
  }
  // lit pixels in a box
  int lit(int x0, int y0, int x1, int y1) {
    r.render(now);
    int n = 0;
    for (int y = y0; y <= y1; ++y)
      for (int x = x0; x <= x1; ++x) n += r.frame().getPixel(x, y) ? 1 : 0;
    return n;
  }
};
}  // namespace

TEST(VoicePhrasesCoverEveryCommandWithEquivalents) {
  int per[static_cast<int>(VoiceCommand::Count)] = {};
  for (int i = 0; i < kVoicePhraseCount; ++i) {
    ++per[static_cast<int>(kVoicePhrases[i].command)];
    for (int j = 0; j < i; ++j) CHECK(std::strcmp(kVoicePhrases[i].text, kVoicePhrases[j].text) != 0);  // no twins
    for (const char* p = kVoicePhrases[i].text; *p; ++p) CHECK((*p >= 'a' && *p <= 'z') || *p == ' ');
  }
  for (int c = 0; c < static_cast<int>(VoiceCommand::Count); ++c) CHECK(per[c] >= 1);  // every command can be said
  for (int c = 0; c <= static_cast<int>(VoiceCommand::HowAreYou); ++c) CHECK(per[c] >= 3);  // hello = hi = hey …
}

TEST(HiEspShowsTheExclamationMarkAndListens) {
  Bot b;
  b.soundWas(SoundId::None);
  const int before = b.lit(60, 14, 67, 38);
  b.wake();
  CHECK(b.soundWas(SoundId::Huh));
  CHECK(b.face().alertAt != 0);
  b.run(300);
  CHECK(b.lit(60, 14, 67, 38) > before + 20);  // the "!" between the eyes
  CHECK(b.face().gazeOverride);                 // looking at you
  b.run(1500);
  CHECK(b.face().alertAt == 0);                 // only a moment
  CHECK(b.r.status().expression == Expression::Curious);  // still listening
  b.r.postEvent(makeEvent(EventType::VoiceUnheard, b.now));
  b.run(30);
  CHECK(b.r.status().expression == Expression::Confused);  // didn't understand
  CHECK(b.soundWas(SoundId::Confused));
}

// Update 42: not understood → the puzzled face and a "?" between the eyes (the twin of the "!").
TEST(NotUnderstoodShowsAQuestionMark) {
  Bot b;
  b.wake();
  b.run(1500);  // the "!" is gone, still listening
  CHECK(b.face().alertAt == 0);
  const int before = b.lit(60, 20, 68, 37);
  b.r.postEvent(makeEvent(EventType::VoiceUnheard, b.now));
  b.run(30);
  CHECK(b.face().questionAt != 0);
  CHECK(b.face().alertAt == 0);
  b.run(300);
  CHECK(b.lit(60, 20, 68, 37) > before + 30);  // the "?" between the eyes
  CHECK(b.r.status().expression == Expression::Confused);
  b.run(2000);
  CHECK(b.face().questionAt == 0);  // gone with the puzzled face
}

TEST(VoiceOpensTheClockDiceAndCoin) {
  Bot b;
  b.say(VoiceCommand::Time);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.run(6000);
  CHECK(b.r.status().uiMode == UiMode::Face);  // back to the face by itself
  b.say(VoiceCommand::Dice);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.say(VoiceCommand::Coin);
  CHECK(b.r.status().uiMode == UiMode::CoinFlip);
}

// Update 52: the clock, dice and coin go away by themselves, and a touch puts the face back.
TEST(TheToolsGoAwayByThemselvesOrAtATouch) {
  Bot b;
  b.say(VoiceCommand::Time);
  CHECK(b.r.status().uiMode == UiMode::Clock);
  b.run(cfg::kUiModeIdleMs + 200);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.say(VoiceCommand::Dice);
  CHECK(b.r.status().uiMode == UiMode::Dice);
  b.run(cfg::kToolResultShowMs + 200);
  CHECK(b.r.status().uiMode == UiMode::Face);
  b.say(VoiceCommand::Time);
  b.r.setTouch(true, false);
  b.run(80);
  b.r.setTouch(false, false);
  b.run(100);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

TEST(DanceWithoutMusic) {
  Bot b;
  b.say(VoiceCommand::Dance);
  CHECK(b.face().bounceBpm > 0.0f);
  b.run(5000);
  CHECK(b.face().bounceBpm > 0.0f);
  b.run(6000);
  CHECK(b.face().bounceBpm == 0.0f);  // for a while, then it stops
}

TEST(GoToSleepAndPeopleWalkingByDontWakeIt) {
  Bot b;
  b.say(VoiceCommand::Sleep);
  CHECK(b.r.status().activity == Activity::DrowsySleep);
  b.run(8000);
  CHECK(b.r.status().activity == Activity::Sleep);
  b.r.postEvent(makeEvent(EventType::PersonAppeared, b.now, 1.0f, 0.2f, 0.0f));
  b.r.postEvent(makeEvent(EventType::PersonMoved, b.now, 1.0f, 0.2f, 0.0f));
  b.run(500);
  CHECK(b.r.status().activity == Activity::Sleep);  // asked to sleep: not woken by someone passing
  b.r.postEvent(makeEvent(EventType::Tap, b.now));
  b.run(100);
  CHECK(b.r.status().activity != Activity::Sleep);  // a touch does
}

TEST(GoToSleepIsNotUndoneBySomeoneSitting) {
  // Daytime dozing off is cancelled when someone comes (update 23) — not when asked to sleep.
  Bot b;
  b.say(VoiceCommand::Sleep);
  for (int i = 0; i < 10; ++i) {
    b.r.postEvent(makeEvent(EventType::PersonMoved, b.now, 0.0f, 0.1f, 0.0f));
    b.run(700);
  }
  CHECK(b.r.status().activity == Activity::Sleep);
}

TEST(ILoveYouBlushesWithAHeart) {
  Bot b;
  const float before = b.r.status().affection;
  b.say(VoiceCommand::Love);
  b.run(200);
  const FaceDirective d = b.face();
  CHECK(d.blush);
  CHECK(d.heartAt != 0);
  CHECK(b.r.status().affection > before);
}

TEST(HelloIsTheGreetingThenAHappyHello) {
  Bot b;
  b.say(VoiceCommand::Hello);  // first of the day
  CHECK(b.r.status().reaction == ReactionKind::Greeting);
  b.run(4000);
  b.say(VoiceCommand::Hello);
  CHECK(b.r.status().reaction == ReactionKind::Voice);
  CHECK(b.r.status().expression == Expression::Excited);
}

TEST(HowAreYouShowsHowItIs) {
  Bot b;
  b.say(VoiceCommand::Hello);  // (the first words of the day are the good-morning)
  b.run(4000);
  b.r.behavior().setEnergy(0.1f);  // tired
  b.say(VoiceCommand::HowAreYou);
  CHECK(b.r.status().expression == Expression::Yawn);
}

TEST(SpokenToWhileDozingOffWakesUpAndListens) {
  Bot b;
  b.r.behavior().forceActivity(Activity::DrowsySleep, b.now);
  b.wake();
  CHECK(b.r.status().activity != Activity::DrowsySleep);
  CHECK(b.face().alertAt != 0);
}

// ------------------------------------------------- update 25: tasks by voice --
TEST(EatPizzaEatsPizza) {
  Bot b;
  b.say(VoiceCommand::EatPizza);
  CHECK(b.r.behavior().routine() == Routine::Meal);
  CHECK(b.r.behavior().currentDish() == Dish::Pizza);
  b.say(VoiceCommand::EatKabab);  // changed its mind: kebab now
  CHECK(b.r.behavior().currentDish() == Dish::Kabab);
}

TEST(AMealAtItsTimeCountsOtherwiseItsASnack) {
  Bot b(15 * 3600);  // 15:00: no meal due (lunch was at ~13:30, dinner ~20:00)
  b.say(VoiceCommand::EatPizza);  // a dinner dish, hours early: a snack
  CHECK(b.r.behavior().routine() == Routine::Meal);
  CHECK(!b.r.behavior().mealDoneToday(MealKind::Dinner));  // dinner is still to come
  Bot c(13 * 3600 + 25 * 60);  // 13:25: lunchtime
  c.say(VoiceCommand::Eat);    // "time to eat"
  CHECK(c.r.behavior().currentMeal() == MealKind::Lunch);
  CHECK(c.r.behavior().mealDoneToday(MealKind::Lunch));  // that was lunch
}

TEST(AskedForSomethingElseItStopsWhatItsDoing) {
  Bot b;
  b.say(VoiceCommand::EatSoup);
  CHECK(b.r.behavior().routine() == Routine::Meal);
  b.run(3000);
  b.say(VoiceCommand::Read);
  CHECK(b.r.behavior().routine() == Routine::None);  // the soup waits
  CHECK(b.r.behavior().solo() == Solo::Reading);
  b.say(VoiceCommand::Bath);
  CHECK(b.r.behavior().solo() == Solo::None);
  CHECK(b.r.behavior().routine() == Routine::Bath);
  b.say(VoiceCommand::Tea);
  CHECK(b.r.behavior().routine() == Routine::None);
  CHECK(b.r.behavior().solo() == Solo::Tea);
  b.say(VoiceCommand::Code);
  CHECK(b.r.behavior().solo() == Solo::Coding);
}

TEST(DrawACatStartsWithTheCat) {
  Bot b;
  b.say(VoiceCommand::DrawCat);
  b.run(500);
  CHECK(b.face().solo == Solo::Drawing);
  CHECK(b.face().soloVariant == 1);  // house, CAT, flower, sun, heart, itself
  b.say(VoiceCommand::DrawSelf);
  b.run(500);
  CHECK(b.face().soloVariant == 5);
}

TEST(TalkingToItDoesntStopItsHobbyButAskingForSomethingElseDoes) {
  Bot b;
  b.say(VoiceCommand::Read);
  b.run(500);
  CHECK(b.r.behavior().solo() == Solo::Reading);
  b.wake();  // "Hi ESP" ... (and nothing understood)
  b.run(300);
  CHECK(b.r.behavior().solo() == Solo::Reading);
  b.r.postEvent(makeEvent(EventType::VoiceUnheard, b.now));
  b.run(300);
  CHECK(b.r.behavior().solo() == Solo::Reading);
  b.say(VoiceCommand::Hello);  // just a reaction
  b.run(300);
  CHECK(b.r.behavior().solo() == Solo::Reading);
  b.say(VoiceCommand::Love);
  b.run(300);
  CHECK(b.r.behavior().solo() == Solo::Reading);
  b.say(VoiceCommand::Time);  // the clock on the screen: the book is put away
  b.run(300);
  CHECK(b.r.behavior().solo() == Solo::None);
}

TEST(DrawACatDrawsOnlyTheCatQuicklyAndCheersAtTheEnd) {
  Bot b;
  b.say(VoiceCommand::DrawCat);
  b.run(cfg::kVoiceDrawPictureMs - 5000);  // still drawing the cat (15 s, not 75)
  CHECK(b.r.behavior().solo() == Solo::Drawing);
  CHECK(b.face().soloVariant == 1);
  CHECK(b.face().drawPictureMs == cfg::kVoiceDrawPictureMs);
  b.soundWas(SoundId::Happy);  // (forget the "okay!")
  b.run(6000);  // the cat is done: shown proudly, with a happy sound
  CHECK(b.r.behavior().solo() == Solo::Drawing);
  CHECK(b.soundWas(SoundId::Happy));
  b.run(cfg::kDrawProudMs);
  CHECK(b.r.behavior().solo() == Solo::None);  // just the cat: no second picture
}

TEST(DrawACarDrawsTheCar) {  // update 26
  Bot b;
  b.say(VoiceCommand::DrawCar);
  b.run(500);
  CHECK(b.r.behavior().solo() == Solo::Drawing);
  CHECK(b.face().soloVariant == 6);  // house, cat, flower, sun, heart, itself, CAR
  CHECK(b.face().drawPictureMs == cfg::kVoiceDrawPictureMs);
}

TEST(TheShortDanceIsKnownToo) {  // update 26: "dans" said short, as /dəns/ and /dænts/
  bool duns = false, dants = false;
  for (int i = 0; i < kVoicePhraseCount; ++i) {
    const VoicePhrase& p = kVoicePhrases[i];
    if (p.command != VoiceCommand::Dance || !p.phonemes) continue;
    duns |= std::strcmp(p.phonemes, "DcNS") == 0;
    dants |= std::strcmp(p.phonemes, "DaNTS") == 0;
  }
  CHECK(duns && dants);
}

TEST(DrawSomethingDrawsSeveralPicturesAndShowsThemQuietly) {
  Bot b;
  b.say(VoiceCommand::Draw);
  CHECK(b.face().drawPictureMs == cfg::kDrawPictureMs);
  b.run(cfg::kDrawPictureMs - 5000);
  b.soundWas(SoundId::Happy);
  b.run(6000);  // its own picture is done: shown proudly, but without the sound
  CHECK(b.r.behavior().solo() == Solo::Drawing);
  CHECK(!b.soundWas(SoundId::Happy));
  CHECK(b.face().expr == Expression::Happy);
  b.run(cfg::kDrawProudMs + 5000);
  CHECK(b.r.behavior().solo() == Solo::Drawing);  // on to the next picture
}

TEST(AnAskedForHobbyGoesOnWhenASongStarts) {  // update 30
  Bot b;
  b.say(VoiceCommand::Code);
  b.run(500);
  CHECK(b.r.behavior().solo() == Solo::Coding);
  b.r.postEvent(makeEvent(EventType::MusicStarted, b.now, 120.0f));
  b.run(5000);
  CHECK(b.r.behavior().solo() == Solo::Coding);  // asked for: it goes on
}

TEST(ItsOwnHobbyStopsForASong) {
  Bot b;
  b.run(500);
  b.r.behavior().debugStartSolo(b.now);
  CHECK(b.r.behavior().solo() != Solo::None);
  b.r.postEvent(makeEvent(EventType::MusicStarted, b.now, 120.0f));
  b.run(500);
  CHECK(b.r.behavior().solo() == Solo::None);
}

TEST(GoToSleepWorksWhileASongPlays) {  // update 34
  Bot b;
  b.r.postEvent(makeEvent(EventType::MusicStarted, b.now, 120.0f));
  b.run(2000);
  b.say(VoiceCommand::Sleep);
  b.run(cfg::kVoiceSleepDrowsyMs + 5000);
  CHECK(b.r.status().activity == Activity::Sleep);  // asked to: the song doesn't keep it up
}

TEST(ASongStillKeepsItFromDozingOffByItself) {
  Bot b;
  b.r.behavior().forceActivity(Activity::DrowsySleep, b.now);
  b.r.postEvent(makeEvent(EventType::MusicStarted, b.now, 120.0f));
  b.run(5 * 60 * 1000);
  CHECK(b.r.status().activity != Activity::Sleep);
}

TEST(CrossItDoesntOpenTheClockOrTheDice) {  // update 35
  Bot b;
  b.sec = 2 * 3600;  // night
  b.r.behavior().forceActivity(Activity::Sleep, b.now);
  b.run(1000);
  b.r.postEvent(makeEvent(EventType::StrongHit, b.now, 2.0f));  // woken rudely: cross
  b.run(500);
  CHECK(b.r.behavior().wakeMood() == WakeMood::Upset);
  b.say(VoiceCommand::Time);
  b.run(300);
  CHECK(b.r.status().uiMode == UiMode::Face);  // "hmph", and no clock
  b.say(VoiceCommand::Dice);
  b.run(300);
  CHECK(b.r.status().uiMode == UiMode::Face);
}

// Update 36: "roll the dice" / "flip a coin": one go, the result, then back to the face — not
// a few more seconds of the empty tool.
TEST(VoiceDiceAndCoinGoBackToTheFaceRightAfterTheResult) {
  for (VoiceCommand c : {VoiceCommand::Dice, VoiceCommand::Coin}) {
    Bot b;
    b.say(c);
    b.run(200);
    CHECK(b.r.status().uiMode == (c == VoiceCommand::Dice ? UiMode::Dice : UiMode::CoinFlip));
    b.run(cfg::kToolResultShowMs);
    CHECK(b.r.status().uiMode == UiMode::Face);
  }
}

TEST(AnAskedForHobbyGoesOnEvenWhenTired) {
  Bot b;
  b.r.behavior().setEnergy(0.1f);  // it wouldn't start one by itself now
  b.say(VoiceCommand::Read);
  b.run(20000);
  CHECK(b.r.behavior().solo() == Solo::Reading);
}

TEST(LookAtMeLooksAtYouForAFewSeconds) {
  Bot b;
  b.say(VoiceCommand::Code);
  b.say(VoiceCommand::LookAtMe);
  CHECK(b.r.behavior().solo() == Solo::None);  // stopped coding to look
  b.run(500);
  CHECK(b.face().gazeOverride);
  b.run(3500);
  CHECK(b.face().gazeOverride);
  b.run(3000);
  CHECK(!b.face().gazeOverride);
}

TEST(TakeANapIsGoneSoItCantBeMistakenForTakeABath) {
  for (int i = 0; i < kVoicePhraseCount; ++i) CHECK(std::strcmp(kVoicePhrases[i].text, "take a nap") != 0);
}

// ---- update 52.3: talking to it
TEST(AnInsultHurtsAndASorryForgives) {
  Bot b;
  b.greeted();
  const float before = b.r.status().affection;
  b.say(VoiceCommand::Insult);
  b.run(300);
  // hurt, not cross (update 54: disappointed when it was close to you)
  CHECK(b.r.status().expression == Expression::Sad || b.r.status().expression == Expression::Hurt);
  CHECK(b.r.status().affection <= before);
  b.run(4000);
  b.say(VoiceCommand::Sorry);
  b.run(300);
  CHECK(b.r.status().expression == Expression::Content);  // forgiven
  b.run(3000);
  b.say(VoiceCommand::Kiss);  // and friends again: the kiss is sent
  b.run(200);
  CHECK(b.face().heartAt != 0);
}

TEST(TwoInsultsMakeItSulkAndOneSorryIsNotEnough) {
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Insult);
  b.run(3000);
  b.say(VoiceCommand::Insult);
  b.run(300);
  CHECK(b.r.status().expression == Expression::Grumpy);
  CHECK(b.r.behavior().emotions().sulking());
  b.run(5000);
  b.say(VoiceCommand::Sorry);  // softens it, doesn't end it
  b.run(300);
  CHECK(b.r.behavior().emotions().hurtShows());
  b.run(4000);
  b.say(VoiceCommand::Kiss);  // still hurt: no kiss
  b.run(300);
  CHECK(b.r.status().expression == Expression::Grumpy);
  b.run(4000);
  // update 54: a deep grudge takes petting first - then a sorry ends it
  b.r.setTouch(true, false);
  b.run(4000);
  b.r.setTouch(false, false);
  b.run(1500);
  b.say(VoiceCommand::Sorry);
  b.run(300);
  CHECK(b.r.status().expression == Expression::Content);
  CHECK(!b.r.behavior().emotions().hurtShows());
}

TEST(ADeepGrudgeTakesSeveralSorriesWithoutPetting) {  // update 54
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Insult);
  b.run(2000);
  b.say(VoiceCommand::Insult);
  b.run(2000);
  int sorries = 0;
  while (b.r.behavior().emotions().hurtShows() && sorries < 10) {
    b.run(3000);
    b.say(VoiceCommand::Sorry);
    ++sorries;
  }
  CHECK(sorries >= 3);
  CHECK(sorries <= 6);
}

TEST(ADeepGrudgeLeavesAScarThatNeverQuiteGoes) {  // update 54
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Insult);
  b.run(1000);
  b.say(VoiceCommand::Insult);
  b.run(1000);
  b.say(VoiceCommand::Insult);
  b.runCoarse(8UL * 3600UL * 1000UL);  // a long day later (asleep or not, the grudge fades)
  CHECK(!b.r.behavior().emotions().hurtShows());
  CHECK(b.r.behavior().emotions().scar() > 0.0f);
}

TEST(SorryForNothingIsAPuzzle) {
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Sorry);
  b.run(300);
  CHECK(b.r.status().expression == Expression::Curious);  // not the "didn't understand" face
}

TEST(TheHurtFadesByItself) {
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Insult);
  b.runCoarse(2UL * 3600UL * 1000UL);  // update 54: a small grudge is gone in a couple of hours
  b.run(3000);
  b.say(VoiceCommand::Kiss);  // long ago: it sends the kiss
  b.run(200);
  CHECK(b.face().heartAt != 0);
}

TEST(GiveMeAKissSendsOneWithItsSound) {
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Kiss);
  b.run(100);
  CHECK(b.soundWas(SoundId::Kiss));
  CHECK(b.face().blush);
  CHECK(b.face().heartAt != 0);
}

TEST(PraiseMakesItShyAndProud) {
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Praise);
  b.run(200);
  CHECK(b.r.status().expression == Expression::Happy);
  CHECK(b.face().blush);
}

TEST(TheNewSentencesAllAnswer) {
  const VoiceCommand cmds[] = {VoiceCommand::AskLove, VoiceCommand::Bye, VoiceCommand::Thanks, VoiceCommand::ImSad};
  for (VoiceCommand c : cmds) {
    Bot b;
  b.greeted();
    b.say(c);
    b.run(200);
    CHECK(b.r.status().reaction == ReactionKind::Voice);
  }
}

// ---- update 52.4
TEST(SorryAloneAndThePleaseFormsAreSentences) {
  const char* want[] = {"sorry", "sori", "sari", "please forgive me", "forgive me please"};
  for (const char* w : want) {
    bool found = false;
    for (int i = 0; i < kVoicePhraseCount; ++i)
      found |= kVoicePhrases[i].command == VoiceCommand::Sorry && std::strcmp(kVoicePhrases[i].text, w) == 0;
    CHECK(found);
  }
}

TEST(HurtISadCountsAsASorry) {  // "sorry" said here was heard as "i am sad"
  Bot b;
  b.greeted();
  b.say(VoiceCommand::Insult);
  b.run(4000);
  b.say(VoiceCommand::ImSad);
  b.run(300);
  CHECK(b.r.status().expression == Expression::Content);  // forgiven
  b.run(3000);
  b.say(VoiceCommand::Kiss);  // friends again
  b.run(200);
  CHECK(b.face().heartAt != 0);
}

TEST(NotHurtISadStillComfortsYou) {
  Bot b;
  b.greeted();
  b.say(VoiceCommand::ImSad);
  b.run(200);
  CHECK(b.r.status().reaction == ReactionKind::Voice);
  CHECK(b.r.status().expression == Expression::Content);
}

// ---- update 55.1: a hand landing is not a hit ------------------------------
TEST(AHandLandingForAPettingIsNotAHit) {
  Bot b;
  b.greeted();
  b.run(3000);
  const float fear0 = b.r.behavior().emotions().level(Emotion::Fear);
  b.r.postEvent(makeEvent(EventType::LightHit, b.now, 1.5f));  // the jolt of the hand...
  b.run(100);
  b.r.setTouch(true, false);  // ...and the touch, a moment later
  b.run(2000);
  b.r.setTouch(false, false);
  b.run(500);
  CHECK(b.r.behavior().emotions().level(Emotion::Fear) <= fear0 + 0.01f);
  CHECK(b.r.status().expression != Expression::Surprised);
}

TEST(AHitWithoutATouchStillCounts) {
  Bot b;
  b.greeted();
  b.run(3000);
  b.r.postEvent(makeEvent(EventType::LightHit, b.now, 1.5f));
  b.run(400);  // (it waits ~0.25 s for a touch)
  CHECK(b.r.behavior().emotions().level(Emotion::Fear) > 0.05f);
}

// ---- update 55.2: the hand on the body is a "bang" for the microphone too -----
TEST(ABangFromThePettingHandIsNotAScare) {
  Bot b;
  b.greeted();
  b.run(3000);
  const float fear0 = b.r.behavior().emotions().level(Emotion::Fear);
  b.r.setTouch(true, false);  // petting...
  b.run(800);
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));  // ...the body knocks
  b.run(1500);
  b.r.setTouch(false, false);
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));  // the hand comes off
  b.run(1000);
  CHECK(b.r.behavior().emotions().level(Emotion::Fear) <= fear0 + 0.01f);
}

TEST(ABangJustBeforeATouchIsTheHand) {
  Bot b;
  b.greeted();
  b.run(3000);
  const float fear0 = b.r.behavior().emotions().level(Emotion::Fear);
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));
  b.run(150);
  b.r.setTouch(false, true);  // the back pad notices a moment later
  b.run(1500);
  CHECK(b.r.behavior().emotions().level(Emotion::Fear) <= fear0 + 0.01f);
}

TEST(ABangWithNobodyTouchingStillStartles) {
  Bot b;
  b.greeted();
  b.run(5000);
  b.r.postEvent(makeEvent(EventType::LoudSound, b.now, 20.0f));
  b.run(500);
  CHECK(b.r.behavior().emotions().level(Emotion::Fear) > 0.05f);
}
