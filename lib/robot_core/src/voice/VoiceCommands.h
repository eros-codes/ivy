// =============================================================================
// VoiceCommands.h — فرمان‌های صوتی (آپدیت ۲۴)
//
// «Hi ESP» (کلمه‌ی بیدارباشِ آماده‌ی Espressif) و بعد یکی از این فرمان‌ها به انگلیسی.
// تشخیص روی خود ربات انجام می‌شود (ESP-SR / MultiNet7، بدون اینترنت). هر فرمان چند
// شکلِ گفتن دارد (hello = hi = hey …) و برای چند کلمه‌ی کوتاه، تلفظ رایج اینجا هم
// دستی اضافه شده («هِلو»، «دانس»): مدل آمریکایی است و کلمه‌ی کوتاه را با تلفظ دیگر نمی‌گیرد.
//
// Only data here (the firmware hands it to the recogniser; the simulator lists it).
// Update 25: eating (any meal or one of its 9 dishes), the bath, its hobbies (reading, tea,
// coding, drawing — one of its 6 pictures) and "look at me" — it stops what it is doing.
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class VoiceCommand : uint8_t {
  Time,       // what time is it → the clock for a few seconds
  Dice,       // roll the dice → two dice
  Coin,       // flip a coin → heads or tails
  Dance,      // dance → dances for a while (no music needed)
  Sleep,      // go to sleep → yawns and falls asleep
  Love,       // I love you → blushes, a heart
  Hello,      // hello → glad to see you
  HowAreYou,  // how are you → shows how it is (happy / tired / cross / missed you)
  // update 25: what it does by itself, now also when asked (it stops what it's doing)
  Eat,           // time to eat → the meal it's time for (or a snack)
                 // (update 52.3: "eat breakfast / lunch / dinner" are gone — "time to eat" picks the meal)
  EatToast,      // eat pizza, eat kebab … → exactly that dish (the 9 it knows)
  EatEgg,
  EatCereal,
  EatKabab,
  EatNoodles,
  EatBurger,
  EatSoup,
  EatPizza,
  EatSalad,
  Bath,          // take a bath
  Read,          // read a book
  Tea,           // drink some tea
  Code,          // start coding
  Draw,          // draw something → a picture of its choice
  DrawHouse,     // draw a house / cat / flower / sun / heart / yourself / car → just that one
  DrawCat,
  DrawFlower,
  DrawSun,
  DrawHeart,
  DrawSelf,
  DrawCar,       // (update 26)
  LookAtMe,      // look at me → eyes on you for a few seconds
  // update 52.3: talking to it, not only telling it what to do
  Insult,        // fuck you, shut up, I hate you … → hurt ("I didn't expect that from you")
  Sorry,         // I'm sorry → forgives (if there was something to forgive)
  Praise,        // well done, you are smart … → shy and proud
  Kiss,          // give me a kiss → sends a kiss
  AskLove,       // do you love me → depends on how close you are
  Bye,           // bye Ivy → a little sad wave
  Thanks,        // thank you → a small happy
  ImSad,         // I am sad → comforts you
  WeWon,         // we won / we did it / you won → the 23 s victory show (update 52.3)
  Count
};

const char* voiceCommandName(VoiceCommand c);  // "roll the dice"

struct VoicePhrase {
  VoiceCommand command;
  const char* text;      // what is said (lower case, English letters only)
  const char* phonemes;  // MultiNet phonemes spelled by hand (an accent); nullptr = from the text
};

extern const VoicePhrase kVoicePhrases[];
extern const int kVoicePhraseCount;

}  // namespace robot
