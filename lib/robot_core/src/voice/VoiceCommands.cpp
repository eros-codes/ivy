#include "voice/VoiceCommands.h"

namespace robot {

const char* voiceCommandName(VoiceCommand c) {
  switch (c) {
    case VoiceCommand::Time: return "what time is it";
    case VoiceCommand::Dice: return "roll the dice";
    case VoiceCommand::Coin: return "flip a coin";
    case VoiceCommand::Dance: return "dance";
    case VoiceCommand::Sleep: return "go to sleep";
    case VoiceCommand::Love: return "i love you";
    case VoiceCommand::Hello: return "hello";
    case VoiceCommand::HowAreYou: return "how are you";
    case VoiceCommand::Eat: return "time to eat";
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
    case VoiceCommand::Insult: return "(an insult)";
    case VoiceCommand::Sorry: return "i am sorry";
    case VoiceCommand::Praise: return "well done";
    case VoiceCommand::Kiss: return "give me a kiss";
    case VoiceCommand::AskLove: return "do you love me";
    case VoiceCommand::Bye: return "bye ivy";
    case VoiceCommand::Thanks: return "thank you";
    case VoiceCommand::ImSad: return "i am sad";
    case VoiceCommand::WeWon: return "we won";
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
    {VoiceCommand::Time, "what is the time", nullptr},  // 55.4
    {VoiceCommand::Time, "what time is it now", nullptr},  // 55.4
    // stop the timer
    // roll the dice
    {VoiceCommand::Dice, "roll the dice", nullptr},
    {VoiceCommand::Dice, "roll a dice", nullptr},
    {VoiceCommand::Dice, "roll dice", nullptr},
    {VoiceCommand::Dice, "throw the dice", nullptr},
    {VoiceCommand::Dice, "roll the dice please", nullptr},  // 55.4
    // flip a coin
    {VoiceCommand::Coin, "flip a coin", nullptr},
    {VoiceCommand::Coin, "toss a coin", nullptr},
    {VoiceCommand::Coin, "heads or tails", nullptr},
    {VoiceCommand::Coin, "flip the coin", nullptr},  // 55.4
    {VoiceCommand::Coin, "toss the coin", nullptr},  // 55.4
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
    {VoiceCommand::Dance, "show me your moves", nullptr},  // 55.4
    {VoiceCommand::Dance, "can you dance", nullptr},  // 55.4
    {VoiceCommand::Dance, "time to dance", nullptr},  // 55.4
    // go to sleep
    {VoiceCommand::Sleep, "go to sleep", nullptr},
    {VoiceCommand::Sleep, "time to sleep", nullptr},
    {VoiceCommand::Sleep, "good night", nullptr},
    {VoiceCommand::Sleep, "go to bed", nullptr},
    {VoiceCommand::Sleep, "sleep now", nullptr},  // 55.4
    {VoiceCommand::Sleep, "sweet dreams", nullptr},  // 55.4
    {VoiceCommand::Sleep, "night night", nullptr},  // 55.4
    // ("take a nap" went in update 25: one word away from "take a bath")
    // i love you
    {VoiceCommand::Love, "i love you", nullptr},
    {VoiceCommand::Love, "i like you", nullptr},
    {VoiceCommand::Love, "you are cute", nullptr},
    {VoiceCommand::Love, "good robot", nullptr},
    {VoiceCommand::Love, "good job", nullptr},
    {VoiceCommand::Love, "i love you so much", nullptr},  // 55.4
    {VoiceCommand::Love, "love you", nullptr},  // 55.4
    {VoiceCommand::Love, "you are my friend", nullptr},  // 55.4
    {VoiceCommand::Love, "you are my best friend", nullptr},  // 55.4
    {VoiceCommand::Love, "i missed you", nullptr},  // 55.4
    {VoiceCommand::Love, "you are so cute", nullptr},  // 55.4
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
    {VoiceCommand::Hello, "good afternoon", nullptr},  // 55.4
    {VoiceCommand::Hello, "good evening", nullptr},  // 55.4
    {VoiceCommand::Hello, "hello my friend", nullptr},  // 55.4
    // how are you
    {VoiceCommand::HowAreYou, "how are you", nullptr},
    {VoiceCommand::HowAreYou, "how are you doing", nullptr},
    {VoiceCommand::HowAreYou, "how do you feel", nullptr},
    {VoiceCommand::HowAreYou, "are you okay", nullptr},
    {VoiceCommand::HowAreYou, "whats up", nullptr},
    {VoiceCommand::HowAreYou, "how is it going", nullptr},  // 55.4
    {VoiceCommand::HowAreYou, "how are you feeling", nullptr},  // 55.4
    {VoiceCommand::HowAreYou, "are you happy", nullptr},  // 55.4
    {VoiceCommand::HowAreYou, "how was your day", nullptr},  // 55.4
    // ---- update 25 ----
    // eating: the meal it's time for ("eat" alone is too short to be heard reliably)
    {VoiceCommand::Eat, "time to eat", nullptr},
    {VoiceCommand::Eat, "lets eat", nullptr},
    {VoiceCommand::Eat, "are you hungry", nullptr},
    {VoiceCommand::Eat, "eat something", nullptr},
    {VoiceCommand::Eat, "eat your food", nullptr},
    {VoiceCommand::Eat, "breakfast time", nullptr},  // 55.4
    {VoiceCommand::Eat, "lunch time", nullptr},  // 55.4
    {VoiceCommand::Eat, "dinner time", nullptr},  // 55.4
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
    {VoiceCommand::Bath, "take a shower", nullptr},  // 55.4
    {VoiceCommand::Bath, "wash yourself", nullptr},  // 55.4
    // its hobbies
    {VoiceCommand::Read, "read a book", nullptr},
    {VoiceCommand::Read, "read the book", nullptr},
    {VoiceCommand::Read, "go read a book", nullptr},
    {VoiceCommand::Read, "reading time", nullptr},
    {VoiceCommand::Read, "read a story", nullptr},  // 55.4
    {VoiceCommand::Tea, "drink some tea", nullptr},
    {VoiceCommand::Tea, "drink tea", nullptr},
    {VoiceCommand::Tea, "have some tea", nullptr},
    {VoiceCommand::Tea, "tea time", nullptr},
    {VoiceCommand::Tea, "have a cup of tea", nullptr},  // 55.4
    {VoiceCommand::Tea, "drink your tea", nullptr},  // 55.4
    {VoiceCommand::Code, "start coding", nullptr},
    {VoiceCommand::Code, "write some code", nullptr},
    {VoiceCommand::Code, "go code", nullptr},
    {VoiceCommand::Code, "coding time", nullptr},
    {VoiceCommand::Code, "lets code", nullptr},  // 55.4
    {VoiceCommand::Code, "do some coding", nullptr},  // 55.4
    {VoiceCommand::Draw, "draw something", nullptr},
    {VoiceCommand::Draw, "draw a picture", nullptr},
    {VoiceCommand::Draw, "start drawing", nullptr},
    {VoiceCommand::Draw, "draw for me", nullptr},  // 55.4
    {VoiceCommand::Draw, "lets draw", nullptr},  // 55.4
    {VoiceCommand::Draw, "draw me a picture", nullptr},  // 55.4
    {VoiceCommand::DrawHouse, "draw a house", nullptr},
    {VoiceCommand::DrawHouse, "draw a home", nullptr},  // 55.4
    {VoiceCommand::DrawCat, "draw a cat", nullptr},
    {VoiceCommand::DrawCat, "draw a kitty", nullptr},  // 55.4
    {VoiceCommand::DrawFlower, "draw a flower", nullptr},
    {VoiceCommand::DrawFlower, "draw a rose", nullptr},  // 55.4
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
    {VoiceCommand::LookAtMe, "look this way", nullptr},  // 55.4
    {VoiceCommand::LookAtMe, "over here", nullptr},  // 55.4
    // ---- update 52.3: talking to it. Two words at least: one short word is too easily heard
    // in anything ("fuck" alone, "no", "stop" are not here on purpose; "sorry" alone came in 52.4). "ivy" only
    // in "bye ivy": its name at the end of a phrase may wake it up again.
    // insults and swearing → hurt (it never swears back)
    {VoiceCommand::Insult, "fuck you", nullptr},
    {VoiceCommand::Insult, "fak you", "FaK Yo"},   // 52.3c: "fak yu" as it's said here (the model's
    {VoiceCommand::Insult, "fahk you", "FnK Yo"},  //  /FcK Yo/ lost to "thank you" /valK Yo/)
    {VoiceCommand::Insult, "fuck off", nullptr},
    {VoiceCommand::Insult, "shut up", nullptr},
    {VoiceCommand::Insult, "i hate you", nullptr},
    {VoiceCommand::Insult, "i hate you so much", nullptr},  // (52.3b: a longer one is harder to mistake
    {VoiceCommand::Insult, "i really hate you", nullptr},   //  for "thank you")
    {VoiceCommand::Insult, "i dont like you", nullptr},
    {VoiceCommand::Insult, "you are stupid", nullptr},
    {VoiceCommand::Insult, "stupid robot", nullptr},
    {VoiceCommand::Insult, "bad robot", nullptr},
    {VoiceCommand::Insult, "you are ugly", nullptr},
    {VoiceCommand::Insult, "you are dumb", nullptr},
    {VoiceCommand::Insult, "you are useless", nullptr},
    {VoiceCommand::Insult, "you suck", nullptr},
    {VoiceCommand::Insult, "go away", nullptr},
    {VoiceCommand::Insult, "you are annoying", nullptr},  // 55.4
    {VoiceCommand::Insult, "you are an idiot", nullptr},  // 55.4
    {VoiceCommand::Insult, "you idiot", nullptr},  // 55.4
    {VoiceCommand::Insult, "leave me alone", nullptr},  // 55.4
    {VoiceCommand::Insult, "you are boring", nullptr},  // 55.4
    {VoiceCommand::Insult, "i dont love you", nullptr},  // 55.4
    {VoiceCommand::Insult, "go to hell", nullptr},  // 55.4
    // sorry
    {VoiceCommand::Sorry, "i am sorry", nullptr},
    {VoiceCommand::Sorry, "im sorry", nullptr},
    {VoiceCommand::Sorry, "sorry about that", nullptr},
    {VoiceCommand::Sorry, "forgive me", nullptr},
    {VoiceCommand::Sorry, "please forgive me", nullptr},  // 52.4: "forgive me" alone wasn't caught;
    {VoiceCommand::Sorry, "forgive me please", nullptr},  //  a longer one stands out more
    {VoiceCommand::Sorry, "i apologize", nullptr},
    // 52.3b: "sorry" the way it's said here — "sori" /SeRm/, not the model's American "sari" /SnRm/
    {VoiceCommand::Sorry, "i am sori", "i aM SeRm"},
    {VoiceCommand::Sorry, "im sori", "iM SeRm"},
    {VoiceCommand::Sorry, "sori about that", "SeRm cBtT jaT"},
    {VoiceCommand::Sorry, "i am so sorry", nullptr},
    {VoiceCommand::Sorry, "i am so sori", "i aM Sb SeRm"},
    // 52.3c: /SeRm/ wasn't it either — the Persian short "o" may be heard as /b/ (OW) or /w/ (UH)
    {VoiceCommand::Sorry, "i am sowri", "i aM SbRm"},
    {VoiceCommand::Sorry, "im sowri", "iM SbRm"},
    {VoiceCommand::Sorry, "i am suri", "i aM SwRm"},
    {VoiceCommand::Sorry, "im suri", "iM SwRm"},
    // 52.4: "sorry" on its own too (asked for, an exception to the two-words rule above). It was
    // heard as "i am sad": both are "I'm" + a short word with an s. Alone it shares nothing with
    // it. Heard by mistake while nothing is wrong, it only costs a "huh?".
    {VoiceCommand::Sorry, "sorry", nullptr},
    {VoiceCommand::Sorry, "sori", "SeRm"},
    {VoiceCommand::Sorry, "sowri", "SbRm"},
    {VoiceCommand::Sorry, "suri", "SwRm"},
    // 54.1: the Persian "saari" was heard as "i fMM SnRm" ("I em sorry") - exactly that, and without the "I"
    {VoiceCommand::Sorry, "i em sorry", "i fM SnRm"},
    {VoiceCommand::Sorry, "em sorry", "fM SnRm"},
    {VoiceCommand::Sorry, "sari", "SaRm"},  // 53: "sari" with the a of "sad" wasn't caught (only alone: "i am sari" ~ "i am sad")
    {VoiceCommand::Sorry, "so sorry", nullptr},
    {VoiceCommand::Sorry, "my bad", nullptr},  // 55.4
    {VoiceCommand::Sorry, "i am really sorry", nullptr},  // 55.4
    {VoiceCommand::Sorry, "i didnt mean it", nullptr},  // 55.4
    // praise (more of it is under "i love you": you are cute, good robot, good job)
    {VoiceCommand::Praise, "well done", nullptr},
    {VoiceCommand::Praise, "nice job", nullptr},
    {VoiceCommand::Praise, "great job", nullptr},
    {VoiceCommand::Praise, "you are smart", nullptr},
    {VoiceCommand::Praise, "you are the best", nullptr},
    {VoiceCommand::Praise, "you are beautiful", nullptr},
    // 52.3b: "well done" as it's said here: "vel dan", "wel dan" (the model only knows /WfL DcN/)
    {VoiceCommand::Praise, "vel dan", "VfL DnN"},
    {VoiceCommand::Praise, "wel dan", "WfL DnN"},
    {VoiceCommand::Praise, "vel done", "VfL DcN"},
    {VoiceCommand::Praise, "very good", nullptr},
    {VoiceCommand::Praise, "veri good", "VfRm GwD"},
    {VoiceCommand::Praise, "you are amazing", nullptr},  // 55.4
    {VoiceCommand::Praise, "you are awesome", nullptr},  // 55.4
    {VoiceCommand::Praise, "thats amazing", nullptr},  // 55.4
    {VoiceCommand::Praise, "thats awesome", nullptr},  // 55.4
    {VoiceCommand::Praise, "you are a genius", nullptr},  // 55.4
    {VoiceCommand::Praise, "you are so smart", nullptr},  // 55.4
    {VoiceCommand::Praise, "i am proud of you", nullptr},  // 55.4
    {VoiceCommand::Praise, "good work", nullptr},  // 55.4
    {VoiceCommand::Praise, "nice work", nullptr},  // 55.4
    {VoiceCommand::Praise, "excellent work", nullptr},  // 55.4
    {VoiceCommand::Praise, "you did great", nullptr},  // 55.4
    // a kiss
    {VoiceCommand::Kiss, "give me a kiss", nullptr},
    {VoiceCommand::Kiss, "kiss me", nullptr},
    {VoiceCommand::Kiss, "send me a kiss", nullptr},
    {VoiceCommand::Kiss, "blow me a kiss", nullptr},  // 55.4
    {VoiceCommand::Kiss, "give me a kiss please", nullptr},  // 55.4
    {VoiceCommand::Kiss, "can i have a kiss", nullptr},  // 55.4
    // do you love me
    {VoiceCommand::AskLove, "do you love me", nullptr},
    {VoiceCommand::AskLove, "do you like me", nullptr},
    {VoiceCommand::AskLove, "do you miss me", nullptr},  // 55.4
    {VoiceCommand::AskLove, "are we friends", nullptr},  // 55.4
    {VoiceCommand::AskLove, "am i your friend", nullptr},  // 55.4
    {VoiceCommand::AskLove, "do you care about me", nullptr},  // 55.4
    // bye
    {VoiceCommand::Bye, "bye ivy", nullptr},
    {VoiceCommand::Bye, "goodbye", nullptr},
    {VoiceCommand::Bye, "bye bye", nullptr},
    {VoiceCommand::Bye, "see you later", nullptr},
    {VoiceCommand::Bye, "see you", nullptr},  // 55.4
    {VoiceCommand::Bye, "see you tomorrow", nullptr},  // 55.4
    {VoiceCommand::Bye, "i have to go", nullptr},  // 55.4
    {VoiceCommand::Bye, "i am leaving", nullptr},  // 55.4
    // thank you
    {VoiceCommand::Thanks, "thank you", nullptr},
    {VoiceCommand::Thanks, "thanks a lot", nullptr},
    {VoiceCommand::Thanks, "thanks", nullptr},  // 55.4
    {VoiceCommand::Thanks, "thank you so much", nullptr},  // 55.4
    {VoiceCommand::Thanks, "thank you very much", nullptr},  // 55.4
    {VoiceCommand::Thanks, "merci", "MfRSm"},  // 55.4: "mersi", as it is said here
    // I am sad
    {VoiceCommand::ImSad, "i am sad", nullptr},
    {VoiceCommand::ImSad, "im sad", nullptr},
    {VoiceCommand::ImSad, "i feel sad", nullptr},
    {VoiceCommand::ImSad, "i feel bad", nullptr},  // 55.4
    {VoiceCommand::ImSad, "i am upset", nullptr},  // 55.4
    {VoiceCommand::ImSad, "i had a bad day", nullptr},  // 55.4
    {VoiceCommand::ImSad, "i am not okay", nullptr},  // 55.4
    {VoiceCommand::ImSad, "i am lonely", nullptr},  // 55.4
    // update 52.3: the victory show
    {VoiceCommand::WeWon, "we won", nullptr},
    {VoiceCommand::WeWon, "we did it", nullptr},
    {VoiceCommand::WeWon, "you won", nullptr},
    {VoiceCommand::WeWon, "i won", nullptr},
    {VoiceCommand::WeWon, "we are the winners", nullptr},
    {VoiceCommand::WeWon, "we are the champions", nullptr},  // 55.4
    {VoiceCommand::WeWon, "yes we won", nullptr},  // 55.4
};

const int kVoicePhraseCount = static_cast<int>(sizeof(kVoicePhrases) / sizeof(kVoicePhrases[0]));

}  // namespace robot
