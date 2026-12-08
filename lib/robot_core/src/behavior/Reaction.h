// =============================================================================
// Reaction.h — لایه‌ی ۳: واکنش‌های کوتاه با اولویت و cooldown
// =============================================================================
#pragma once
#include <cstdint>

#include "audio/SoundLibrary.h"
#include "display/Expression.h"
#include "haptics/HapticPatterns.h"

namespace robot {

enum class ReactionKind : uint8_t {
  None,
  Touch,
  Pet,
  GentleShake,
  StrongShake,
  LightHit,
  StrongHit,
  PersonSeen,
  Music,
  TimerAlert,
  Wake,
  Stir,
  Startled,
  SleepSmile,
  Yawn,
  Annoyed,
  Toss,
  Drop,
  Landing,
  UpsideDown,
  Relief,
  Greeting,
  MissedYou,
  Lonely,
  Tickle,
  TickleGrumpy,  // repeated tickling: playful annoyance before anger
  SoundJump,  // jumped at a sudden loud sound
  Hiccup,
  Peekaboo,     // found you! (update 19)
  PeekGiveUp,   // you didn't come back
  Voice,        // answering a voice command (update 24): never held back by the cooldown
  Count
};

struct Reaction {
  ReactionKind kind = ReactionKind::None;
  Expression expr = Expression::Neutral;
  uint32_t durationMs = 0;
  uint8_t priority = 0;
  SoundId sound = SoundId::None;
  HapticId haptic = HapticId::None;
  bool stir = false;
};

// Spec §2 layer 3: strong hit > strong shake > timer alert > light hit / gentle shake
// > touch / pet > person > music > idle.
uint8_t reactionPriority(ReactionKind k);
const char* reactionName(ReactionKind k);

class ReactionPlayer {
 public:
  // Starts r unless a higher-priority reaction is running or the same kind is in cooldown.
  bool tryStart(const Reaction& r, uint32_t now);
  void extendUntil(uint32_t until);
  void update(uint32_t now);
  void clear() { active_ = false; }
  bool active() const { return active_; }
  const Reaction& current() const { return cur_; }

 private:
  Reaction cur_;
  uint32_t endAt_ = 0;
  bool active_ = false;
  uint32_t lastStart_[static_cast<int>(ReactionKind::Count)] = {};
  bool started_[static_cast<int>(ReactionKind::Count)] = {};
};

}  // namespace robot
