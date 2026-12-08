#include "haptics/HapticPatterns.h"

#include "config/Config.h"

namespace robot {

namespace {
// Strong enough for a 3 V coin motor behind a transistor switch (a few tenths of a volt lost):
// short or weak pulses don't even get it spinning.
const HapticStep kTick[] = {{255, 70}};  // 45 ms was too short to feel
const HapticStep kPurr[] = {{200, 60}, {0, 60}, {200, 60}, {0, 60}, {200, 60}, {0, 60},
                            {200, 60}, {0, 60}, {200, 60}, {0, 60}, {200, 60}, {0, 60}};
const HapticStep kPurrSoft[] = {{170, 70}, {0, 90}, {170, 70}, {0, 90}, {170, 70}, {0, 90}};
const HapticStep kDoubleBuzz[] = {{255, 90}, {0, 70}, {255, 90}};
const HapticStep kWake[] = {{170, 200}, {220, 200}, {180, 200}};
const HapticStep kExcite[] = {{255, 70}, {0, 110}, {255, 70}, {0, 110}, {255, 70}};

struct Pattern { const HapticStep* steps; uint8_t count; };
#define PAT(a) Pattern{a, static_cast<uint8_t>(sizeof(a) / sizeof(a[0]))}
const Pattern kPatterns[static_cast<int>(HapticId::Count)] = {
  {nullptr, 0}, PAT(kTick), PAT(kPurr), PAT(kPurrSoft), PAT(kDoubleBuzz), PAT(kWake), PAT(kExcite),
};
#undef PAT
}  // namespace

const char* hapticName(HapticId id) {
  switch (id) {
    case HapticId::None: return "None";
    case HapticId::Tick: return "Tick";
    case HapticId::Purr: return "Purr";
    case HapticId::PurrSoft: return "PurrSoft";
    case HapticId::DoubleBuzz: return "DoubleBuzz";
    case HapticId::Wake: return "Wake";
    case HapticId::Excite: return "Excite";
    default: return "?";
  }
}

void HapticPlayer::start(HapticId id, uint32_t now) {
  const int i = static_cast<int>(id);
  if (i <= 0 || i >= static_cast<int>(HapticId::Count)) return;
  steps_ = kPatterns[i].steps;
  count_ = kPatterns[i].count;
  index_ = 0;
  stepStart_ = now;
  prevStepDuty_ = duty_;
  active_ = true;
}

uint8_t HapticPlayer::update(uint32_t now) {
  if (!active_) {
    duty_ = 0;
    return 0;
  }
  while (index_ < count_ && now - stepStart_ >= steps_[index_].ms) {
    stepStart_ += steps_[index_].ms;
    prevStepDuty_ = steps_[index_].duty;
    ++index_;
  }
  if (index_ >= count_) {
    active_ = false;
    duty_ = 0;
    lastActiveAt_ = now;
    return 0;
  }
  const HapticStep& s = steps_[index_];
  uint8_t d = s.duty;
  // Kick-start: spinning up from rest with a low duty needs a short strong pulse.
  if (d > 0 && d < cfg::kHapticKickBelowDuty && prevStepDuty_ == 0 &&
      now - stepStart_ < cfg::kHapticKickMs) {
    d = cfg::kHapticKickDuty;
  }
  duty_ = d;
  lastActiveAt_ = now;
  return d;
}

}  // namespace robot
