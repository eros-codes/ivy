#include "display/Expression.h"

namespace robot {

namespace {
//                    w     h    r   lidT  slant lidB  dy
constexpr EyeShape kNormal{34, 36, 9, 0.00f, 0.0f, 0.00f, 0};

const FacePreset kPresets[static_cast<int>(Expression::Count)] = {
  /* Neutral    */ {kNormal, kNormal, Mouth::None},
  /* Happy      */ {{34, 32, 10, 0.00f, 0.00f, 0.45f, 0}, {34, 32, 10, 0.00f, 0.00f, 0.45f, 0}, Mouth::Smile},
  /* Excited    */ {{38, 38, 11, 0.00f, 0.00f, 0.35f, -1}, {38, 38, 11, 0.00f, 0.00f, 0.35f, -1}, Mouth::OpenSmile},
  /* Sad        */ {{32, 32, 9, 0.30f, -0.35f, 0.00f, 3}, {32, 32, 9, 0.30f, -0.35f, 0.00f, 3}, Mouth::Frown},
  /* Angry      */ {{34, 32, 7, 0.35f, 0.50f, 0.00f, 1}, {34, 32, 7, 0.35f, 0.50f, 0.00f, 1}, Mouth::Flat},
  /* Confused   */ {{34, 36, 9, 0.05f, -0.10f, 0.00f, -2}, {28, 24, 8, 0.20f, 0.20f, 0.00f, 3}, Mouth::Wavy},
  /* Surprised  */ {{30, 42, 15, 0.00f, 0.00f, 0.00f, -2}, {30, 42, 15, 0.00f, 0.00f, 0.00f, -2}, Mouth::O},
  /* Curious    */ {{37, 39, 10, 0.00f, 0.00f, 0.00f, -2}, {37, 39, 10, 0.00f, 0.00f, 0.00f, -2}, Mouth::None},  // both wide open (no squint)
  /* Dizzy      */ {{28, 28, 14, 0.00f, 0.00f, 0.00f, 0}, {28, 28, 14, 0.00f, 0.00f, 0.00f, 0}, Mouth::Wavy},
  /* Sleepy     */ {{34, 34, 9, 0.55f, 0.00f, 0.00f, 2}, {34, 34, 9, 0.55f, 0.00f, 0.00f, 2}, Mouth::None},
  /* Calm       */ {{34, 34, 9, 0.25f, 0.00f, 0.15f, 1}, {34, 34, 9, 0.25f, 0.00f, 0.15f, 1}, Mouth::SmallSmile},
  /* Sleeping   */ {{34, 3, 1, 0.00f, 0.00f, 0.00f, 6}, {34, 3, 1, 0.00f, 0.00f, 0.00f, 6}, Mouth::None},
  /* SleepSmile */ {{34, 6, 3, 0.00f, 0.00f, 0.80f, 6}, {34, 6, 3, 0.00f, 0.00f, 0.80f, 6}, Mouth::SmallSmile},
  /* Yawn       */ {{34, 20, 7, 0.40f, -0.15f, 0.30f, 2}, {34, 20, 7, 0.40f, -0.15f, 0.30f, 2}, Mouth::O},
  /* Whee       */ {{34, 34, 17, 0.00f, 0.00f, 0.00f, -3}, {34, 34, 17, 0.00f, 0.00f, 0.00f, -3}, Mouth::OpenSmile},
  /* Scared     */ {{26, 40, 12, 0.00f, -0.20f, 0.00f, -2}, {26, 40, 12, 0.00f, -0.20f, 0.00f, -2}, Mouth::Wavy},
  /* Content    */ {kNormal, kNormal, Mouth::Smile},
  /* Giggle     */ {{36, 22, 10, 0.00f, 0.00f, 0.60f, 0}, {36, 22, 10, 0.00f, 0.00f, 0.60f, 0}, Mouth::OpenSmile},
  /* Focused    */ {{34, 30, 9, 0.20f, 0.00f, 0.00f, 0}, {34, 30, 9, 0.20f, 0.00f, 0.00f, 0}, Mouth::None},
  /* Grumpy     */ {{34, 32, 8, 0.22f, 0.22f, 0.00f, 1}, {34, 32, 8, 0.22f, 0.22f, 0.00f, 1}, Mouth::Flat},
  /* Cool       */ {{34, 24, 8, 0.15f, 0.00f, 0.00f, 0}, {34, 24, 8, 0.15f, 0.00f, 0.00f, 0}, Mouth::Smirk},
  /* Hurt       */ {{32, 30, 9, 0.42f, -0.15f, 0.00f, 4}, {32, 30, 9, 0.42f, -0.15f, 0.00f, 4}, Mouth::Flat},
};
}  // namespace

const FacePreset& facePreset(Expression e) {
  const int i = static_cast<int>(e);
  return kPresets[(i >= 0 && i < static_cast<int>(Expression::Count)) ? i : 0];
}

const char* expressionName(Expression e) {
  switch (e) {
    case Expression::Neutral: return "Neutral";
    case Expression::Happy: return "Happy";
    case Expression::Excited: return "Excited";
    case Expression::Sad: return "Sad";
    case Expression::Angry: return "Angry";
    case Expression::Confused: return "Confused";
    case Expression::Surprised: return "Surprised";
    case Expression::Curious: return "Curious";
    case Expression::Dizzy: return "Dizzy";
    case Expression::Sleepy: return "Sleepy";
    case Expression::Calm: return "Calm";
    case Expression::Sleeping: return "Sleeping";
    case Expression::SleepSmile: return "SleepSmile";
    case Expression::Yawn: return "Yawn";
    case Expression::Whee: return "Whee";
    case Expression::Scared: return "Scared";
    case Expression::Content: return "Content";
    case Expression::Giggle: return "Giggle";
    case Expression::Focused: return "Focused";
    case Expression::Grumpy: return "Grumpy";
    case Expression::Cool: return "Cool";
    case Expression::Hurt: return "Hurt";
    default: return "?";
  }
}

bool isSleepingExpression(Expression e) {
  return e == Expression::Sleeping || e == Expression::SleepSmile;
}

}  // namespace robot
