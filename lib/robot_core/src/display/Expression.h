// =============================================================================
// Expression.h — حالت‌های چهره و پارامترهای چشم (رسم پارامتری، نه فریم‌به‌فریم)
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class Expression : uint8_t {
  Neutral,
  Happy,
  Excited,
  Sad,
  Angry,
  Confused,
  Surprised,
  Curious,
  Dizzy,
  Sleepy,
  Calm,
  Sleeping,
  SleepSmile,
  Yawn,
  Whee,     // being tossed: wide round eyes + big open smile
  Scared,   // dropped: tall eyes + wavy mouth
  Content,  // after petting: normal eyes, a smile underneath
  Giggle,   // tickled: squeezed eyes + open laugh
  Focused,  // busy with its own thing (coding, reading...)
  Grumpy,   // still a little cross (calming down after being woken badly)
  Cool,     // update 44: the song — relaxed eyes (under the sunglasses) and a smirk
  Hurt,     // update 54: disappointed ("I didn't expect that from you") — heavy lids, eyes down, flat mouth
  Count
};

enum class Mouth : uint8_t { None, Smile, SmallSmile, OpenSmile, Frown, Flat, O, Wavy, Smirk };

// One eye. Sizes in pixels; lid values are fractions of eye height.
struct EyeShape {
  float w;          // width
  float h;          // height
  float radius;     // corner radius
  float lidTop;     // 0..1 covered from the top
  float slant;      // >0: inner corner lower (angry)  <0: outer corner lower (sad)
  float lidBottom;  // 0..1 arc cut from the bottom (happy "^" eyes)
  float dy;         // vertical offset
};

struct FacePreset {
  EyeShape left;
  EyeShape right;
  Mouth mouth;
};

const FacePreset& facePreset(Expression e);
const char* expressionName(Expression e);
bool isSleepingExpression(Expression e);

}  // namespace robot
