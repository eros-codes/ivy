#include "voice/VoiceCommands.h"

namespace robot {

const char* voiceCommandName(VoiceCommand c) {
  switch (c) {
    case VoiceCommand::Time: return "what time is it";
    case VoiceCommand::StopTimer: return "stop the timer";
    case VoiceCommand::Dice: return "roll the dice";
    case VoiceCommand::Coin: return "flip a coin";
    case VoiceCommand::Dance: return "dance";
    case VoiceCommand::Sleep: return "go to sleep";
    case VoiceCommand::Love: return "i love you";
    case VoiceCommand::Hello: return "hello";
    case VoiceCommand::HowAreYou: return "how are you";
    case VoiceCommand::Eat: return "time to eat";
    case VoiceCommand::EatBreakfast: return "eat breakfast";
    case VoiceCommand::EatLunch: return "eat lunch";
    case VoiceCommand::EatDinner: return "eat dinner";
    case VoiceCommand::EatToast: return "eat toast";
    case VoiceCommand::EatEgg: return "eat an egg";
    case VoiceCommand::EatCereal: return "eat cereal";
    case VoiceCommand::EatKabab: return "eat kebab";
    case VoiceCommand::EatNoodles: return "eat noodles";
    case VoiceCommand::EatBurger: return "eat a burger";
    case VoiceCommand::EatSoup: return "eat soup";
    case VoiceCommand::EatPizza: return "eat pizza";
    case VoiceCommand::EatSalad: return "eat salad";
    case VoiceCommand::Bath: return "take a bath";
    case VoiceCommand::Read: return "read a book";
    case VoiceCommand::Tea: return "drink some tea";
    case VoiceCommand::Code: return "start coding";
    case VoiceCommand::Draw: return "draw something";
    case VoiceCommand::DrawHouse: return "draw a house";
    case VoiceCommand::DrawCat: return "draw a cat";
    case VoiceCommand::DrawFlower: return "draw a flower";
    case VoiceCommand::DrawSun: return "draw the sun";
    case VoiceCommand::DrawHeart: return "draw a heart";
    case VoiceCommand::DrawSelf: return "draw yourself";
    case VoiceCommand::DrawCar: return "draw a car";
    case VoiceCommand::LookAtMe: return "look at me";
    default: return "?";
  }
}

// Ways to say each command. Tested on the robot (voice test, update 24): every recognised
// command was the right one; single short words are the weakest ("hello", "dance"), so they
// also get the way they are often said here, spelled in MultiNet's phonemes:
//   hello  → model: /hcLb/ "huh-lo"; here: /hfLb/ "heh-lo", /hnLb/ "hah-lo"
//   dance  → model: /DaNS/ "daens";  here: /DnNS/ "dahns" (worked), /DfNS/ "dens" (worked),
//            and (update 26) the short "dans" that the model's own /DaNS/ missed: /DcNS/ "duns",
//            and /DaNTS/ "dants" (a t slips in between n and s in quick speech)
const VoicePhrase kVoicePhrases[] = {
    // what time is it
    {VoiceCommand::Time, "what time is it", nullptr},
    {VoiceCommand::Time, "whats the time", nullptr},
    {VoiceCommand::Time, "tell me the time", nullptr},
    {VoiceCommand::Time, "show me the time", nullptr},
    {VoiceCommand::Time, "show the clock", nullptr},
    // stop the timer
    {VoiceCommand::StopTimer, "stop the timer", nullptr},
    {VoiceCommand::StopTimer, "cancel the timer", nullptr},
    {VoiceCommand::StopTimer, "turn off the timer", nullptr},
    {VoiceCommand::StopTimer, "stop the alarm", nullptr},
    // roll the dice
    {VoiceCommand::Dice, "roll the dice", nullptr},
    {VoiceCommand::Dice, "roll a dice", nullptr},
    {VoiceCommand::Dice, "roll dice", nullptr},
    {VoiceCommand::Dice, "throw the dice", nullptr},
    // flip a coin
    {VoiceCommand::Coin, "flip a coin", nullptr},
    {VoiceCommand::Coin, "toss a coin", nullptr},
    {VoiceCommand::Coin, "heads or tails", nullptr},
    // dance
    {VoiceCommand::Dance, "dance", nullptr},
    {VoiceCommand::Dance, "lets dance", nullptr},
    {VoiceCommand::Dance, "dance for me", nullptr},
    {VoiceCommand::Dance, "dance with me", nullptr},
    {VoiceCommand::Dance, "start dancing", nullptr},
    {VoiceCommand::Dance, "dahns", "DnNS"},
    {VoiceCommand::Dance, "lets dahns", "LfTS DnNS"},
    {VoiceCommand::Dance, "dens", "DfNS"},
    {VoiceCommand::Dance, "lets dens", "LfTS DfNS"},
    {VoiceCommand::Dance, "duns", "DcNS"},  // (update 26)
    {VoiceCommand::Dance, "lets duns", "LfTS DcNS"},
    {VoiceCommand::Dance, "dants", "DaNTS"},
    // go to sleep
    {VoiceCommand::Sleep, "go to sleep", nullptr},
    {VoiceCommand::Sleep, "time to sleep", nullptr},
    {VoiceCommand::Sleep, "good night", nullptr},
    {VoiceCommand::Sleep, "go to bed", nullptr},
    // ("take a nap" went in update 25: one word away from "take a bath")
    // i love you
    {VoiceCommand::Love, "i love you", nullptr},
    {VoiceCommand::Love, "i like you", nullptr},
    {VoiceCommand::Love, "you are cute", nullptr},
    {VoiceCommand::Love, "good robot", nullptr},
    {VoiceCommand::Love, "good job", nullptr},
    // hello
    {VoiceCommand::Hello, "hello", nullptr},
    {VoiceCommand::Hello, "hi", nullptr},
    {VoiceCommand::Hello, "hey", nullptr},
    {VoiceCommand::Hello, "hi there", nullptr},
    {VoiceCommand::Hello, "hey there", nullptr},
    {VoiceCommand::Hello, "hello there", nullptr},
    {VoiceCommand::Hello, "hello robot", nullptr},
    {VoiceCommand::Hello, "hi robot", nullptr},
    {VoiceCommand::Hello, "good morning", nullptr},
    {VoiceCommand::Hello, "heh lo", "hfLb"},
    {VoiceCommand::Hello, "hah lo", "hnLb"},
    {VoiceCommand::Hello, "heh lo robot", "hfLb RbBnT"},
    // how are you
    {VoiceCommand::HowAreYou, "how are you", nullptr},
    {VoiceCommand::HowAreYou, "how are you doing", nullptr},
    {VoiceCommand::HowAreYou, "how do you feel", nullptr},
    {VoiceCommand::HowAreYou, "are you okay", nullptr},
    {VoiceCommand::HowAreYou, "whats up", nullptr},
    // ---- update 25 ----
    // eating: the meal it's time for ("eat" alone is too short to be heard reliably)
    {VoiceCommand::Eat, "time to eat", nullptr},
    {VoiceCommand::Eat, "lets eat", nullptr},
    {VoiceCommand::Eat, "are you hungry", nullptr},
    {VoiceCommand::Eat, "eat something", nullptr},
    {VoiceCommand::Eat, "eat your food", nullptr},
    {VoiceCommand::EatBreakfast, "eat breakfast", nullptr},
    {VoiceCommand::EatBreakfast, "have breakfast", nullptr},
    {VoiceCommand::EatBreakfast, "breakfast time", nullptr},
    {VoiceCommand::EatLunch, "eat lunch", nullptr},
    {VoiceCommand::EatLunch, "have lunch", nullptr},
    {VoiceCommand::EatLunch, "lunch time", nullptr},
    {VoiceCommand::EatDinner, "eat dinner", nullptr},
    {VoiceCommand::EatDinner, "have dinner", nullptr},
    {VoiceCommand::EatDinner, "dinner time", nullptr},
    // one dish
    {VoiceCommand::EatToast, "eat toast", nullptr},
    {VoiceCommand::EatToast, "eat some toast", nullptr},
    {VoiceCommand::EatEgg, "eat an egg", nullptr},
    {VoiceCommand::EatEgg, "eat eggs", nullptr},
    {VoiceCommand::EatEgg, "eat a fried egg", nullptr},
    {VoiceCommand::EatCereal, "eat cereal", nullptr},
    {VoiceCommand::EatCereal, "eat some cereal", nullptr},
    {VoiceCommand::EatKabab, "eat kebab", nullptr},
    {VoiceCommand::EatKabab, "eat kabob", nullptr},
    {VoiceCommand::EatKabab, "eat kabab", "mT KaBnB"},  // "kabâb", as it's said here
    {VoiceCommand::EatNoodles, "eat noodles", nullptr},
    {VoiceCommand::EatNoodles, "eat some noodles", nullptr},
    {VoiceCommand::EatBurger, "eat a burger", nullptr},
    {VoiceCommand::EatBurger, "eat a hamburger", nullptr},
    {VoiceCommand::EatBurger, "eat burger", nullptr},
    {VoiceCommand::EatSoup, "eat soup", nullptr},
    {VoiceCommand::EatSoup, "eat some soup", nullptr},
    {VoiceCommand::EatPizza, "eat pizza", nullptr},
    {VoiceCommand::EatPizza, "eat a pizza", nullptr},
    {VoiceCommand::EatPizza, "eat some pizza", nullptr},
    {VoiceCommand::EatSalad, "eat salad", nullptr},
    {VoiceCommand::EatSalad, "eat a salad", nullptr},
    // the bath
    {VoiceCommand::Bath, "take a bath", nullptr},
    {VoiceCommand::Bath, "have a bath", nullptr},
    {VoiceCommand::Bath, "bath time", nullptr},
    {VoiceCommand::Bath, "go take a bath", nullptr},
    // its hobbies
    {VoiceCommand::Read, "read a book", nullptr},
    {VoiceCommand::Read, "read the book", nullptr},
    {VoiceCommand::Read, "go read a book", nullptr},
    {VoiceCommand::Read, "reading time", nullptr},
    {VoiceCommand::Tea, "drink some tea", nullptr},
    {VoiceCommand::Tea, "drink tea", nullptr},
    {VoiceCommand::Tea, "have some tea", nullptr},
    {VoiceCommand::Tea, "tea time", nullptr},
    {VoiceCommand::Code, "start coding", nullptr},
    {VoiceCommand::Code, "write some code", nullptr},
    {VoiceCommand::Code, "go code", nullptr},
    {VoiceCommand::Code, "coding time", nullptr},
    {VoiceCommand::Draw, "draw something", nullptr},
    {VoiceCommand::Draw, "draw a picture", nullptr},
    {VoiceCommand::Draw, "start drawing", nullptr},
    {VoiceCommand::DrawHouse, "draw a house", nullptr},
    {VoiceCommand::DrawCat, "draw a cat", nullptr},
    {VoiceCommand::DrawFlower, "draw a flower", nullptr},
    {VoiceCommand::DrawSun, "draw the sun", nullptr},
    {VoiceCommand::DrawSun, "draw a sun", nullptr},
    {VoiceCommand::DrawHeart, "draw a heart", nullptr},
    {VoiceCommand::DrawSelf, "draw yourself", nullptr},
    {VoiceCommand::DrawSelf, "draw your face", nullptr},
    {VoiceCommand::DrawCar, "draw a car", nullptr},  // (update 26)
    {VoiceCommand::DrawCar, "draw me a car", nullptr},
    // look at me
    {VoiceCommand::LookAtMe, "look at me", nullptr},
    {VoiceCommand::LookAtMe, "look here", nullptr},
    {VoiceCommand::LookAtMe, "eyes on me", nullptr},
};

const int kVoicePhraseCount = static_cast<int>(sizeof(kVoicePhrases) / sizeof(kVoicePhrases[0]));

}  // namespace robot
