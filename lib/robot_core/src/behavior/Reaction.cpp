#include "behavior/Reaction.h"

#include "config/Config.h"

namespace robot {

uint8_t reactionPriority(ReactionKind k) {
  switch (k) {
    case ReactionKind::StrongHit: return 8;
    case ReactionKind::Startled: return 8;
    case ReactionKind::StrongShake: return 7;
    case ReactionKind::Toss: return 7;
    case ReactionKind::Drop: return 7;
    case ReactionKind::Landing: return 6;
    case ReactionKind::UpsideDown: return 5;
    case ReactionKind::Greeting: return 4;
    case ReactionKind::MissedYou: return 4;
    case ReactionKind::Relief: return 4;
    case ReactionKind::Lonely: return 1;
    case ReactionKind::TimerAlert: return 6;
    case ReactionKind::LightHit: return 5;
    case ReactionKind::GentleShake: return 5;
    case ReactionKind::Touch: return 4;
    case ReactionKind::Pet: return 4;
    case ReactionKind::Wake: return 4;
    case ReactionKind::Annoyed: return 4;
    case ReactionKind::SleepSmile: return 4;
    case ReactionKind::Stir: return 3;
    case ReactionKind::PersonSeen: return 3;
    case ReactionKind::Music: return 2;
    case ReactionKind::Yawn: return 1;
    case ReactionKind::Tickle: return 4;
    case ReactionKind::TickleGrumpy: return 4;
    case ReactionKind::SoundJump: return 5;
    case ReactionKind::Hiccup: return 2;
    case ReactionKind::Peekaboo: return 4;
    case ReactionKind::PeekGiveUp: return 3;
    case ReactionKind::Voice: return 4;
    default: return 0;
  }
}

const char* reactionName(ReactionKind k) {
  switch (k) {
    case ReactionKind::None: return "None";
    case ReactionKind::Touch: return "Touch";
    case ReactionKind::Pet: return "Pet";
    case ReactionKind::GentleShake: return "GentleShake";
    case ReactionKind::StrongShake: return "StrongShake";
    case ReactionKind::LightHit: return "LightHit";
    case ReactionKind::StrongHit: return "StrongHit";
    case ReactionKind::PersonSeen: return "PersonSeen";
    case ReactionKind::Music: return "Music";
    case ReactionKind::TimerAlert: return "TimerAlert";
    case ReactionKind::Wake: return "Wake";
    case ReactionKind::Stir: return "Stir";
    case ReactionKind::Startled: return "Startled";
    case ReactionKind::SleepSmile: return "SleepSmile";
    case ReactionKind::Yawn: return "Yawn";
    case ReactionKind::Annoyed: return "Annoyed";
    case ReactionKind::Toss: return "Toss";
    case ReactionKind::Drop: return "Drop";
    case ReactionKind::Landing: return "Landing";
    case ReactionKind::UpsideDown: return "UpsideDown";
    case ReactionKind::Relief: return "Relief";
    case ReactionKind::Greeting: return "Greeting";
    case ReactionKind::MissedYou: return "MissedYou";
    case ReactionKind::Lonely: return "Lonely";
    case ReactionKind::Tickle: return "Tickle";
    case ReactionKind::TickleGrumpy: return "TickleGrumpy";
    case ReactionKind::SoundJump: return "SoundJump";
    case ReactionKind::Hiccup: return "Hiccup";
    case ReactionKind::Peekaboo: return "Peekaboo";
    case ReactionKind::PeekGiveUp: return "PeekGiveUp";
    case ReactionKind::Voice: return "Voice";
    default: return "?";
  }
}

bool ReactionPlayer::tryStart(const Reaction& r, uint32_t now) {
  if (active_ && cur_.priority > r.priority) return false;
  const int k = static_cast<int>(r.kind);
  const bool isHit = r.kind == ReactionKind::LightHit || r.kind == ReactionKind::StrongHit ||
                     r.kind == ReactionKind::Startled || r.kind == ReactionKind::TimerAlert ||
                     r.kind == ReactionKind::Toss || r.kind == ReactionKind::Drop ||
                     r.kind == ReactionKind::Landing || r.kind == ReactionKind::Voice;
  if (!isHit && started_[k] && now - lastStart_[k] < cfg::kReactionCooldownMs) return false;
  cur_ = r;
  endAt_ = now + r.durationMs;
  active_ = true;
  lastStart_[k] = now;
  started_[k] = true;
  return true;
}

void ReactionPlayer::extendUntil(uint32_t until) {
  if (active_ && static_cast<int32_t>(until - endAt_) > 0) endAt_ = until;
}

void ReactionPlayer::update(uint32_t now) {
  if (active_ && static_cast<int32_t>(now - endAt_) >= 0) active_ = false;
}

}  // namespace robot
