#include "behavior/Habituation.h"

#include "config/Config.h"

namespace robot {

void Habituation::record(EventType t, uint32_t now) {
  const int i = static_cast<int>(t);
  times_[i][head_[i]] = now;
  head_[i] = static_cast<uint8_t>((head_[i] + 1) % kSlots);
  if (n_[i] < kSlots) ++n_[i];
}

int Habituation::count(EventType t, uint32_t now, uint32_t windowMs) const {
  const int i = static_cast<int>(t);
  int c = 0;
  for (int k = 0; k < n_[i]; ++k) {
    const int idx = (head_[i] - 1 - k + kSlots * 2) % kSlots;
    if (now - times_[i][idx] <= windowMs) ++c;
    else break;
  }
  return c;
}

float Habituation::habituation(EventType t, uint32_t now) const {
  return 1.0f / (1.0f + cfg::kHabituationK * count(t, now, cfg::kHabituationWindowMs));
}

float Habituation::sensitization(EventType t, uint32_t now) const {
  int n = count(EventType::LightHit, now, cfg::kHabituationWindowMs) +
          count(EventType::StrongHit, now, cfg::kHabituationWindowMs);
  (void)t;
  return 1.0f + cfg::kSensitizationK * n;
}

}  // namespace robot
