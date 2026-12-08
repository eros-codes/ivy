// =============================================================================
// Habituation.h — عادت کردن به محرک تکراری (و حساس شدن به ضربه)
// =============================================================================
#pragma once
#include <cstdint>

#include "events/Event.h"

namespace robot {

class Habituation {
 public:
  void record(EventType t, uint32_t now);
  int count(EventType t, uint32_t now, uint32_t windowMs) const;
  // factor = 1 / (1 + k * n) — call BEFORE record() so n counts previous events.
  float habituation(EventType t, uint32_t now) const;
  // factor = 1 + k * n (hits get more annoying)
  float sensitization(EventType t, uint32_t now) const;

 private:
  static constexpr int kTypes = static_cast<int>(EventType::Count);
  static constexpr int kSlots = 16;
  uint32_t times_[kTypes][kSlots] = {};
  uint8_t head_[kTypes] = {};
  uint8_t n_[kTypes] = {};
};

}  // namespace robot
