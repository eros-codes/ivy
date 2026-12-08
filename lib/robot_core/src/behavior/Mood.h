// =============================================================================
// Mood.h — لایه‌ی ۲: حال درونی (خوشی، هیجان، انرژی)
// =============================================================================
#pragma once
#include <cstdint>

#include "display/Expression.h"

namespace robot {

class Mood {
 public:
  void reset(float energy);
  // Valence baseline moves with affection and loneliness (memory layer).
  void setValenceBase(float b) { valenceBase = b; }
  // restoreMul: how much faster sleep restores energy than usual (a nap: more — update 23)
  void update(float dtMs, bool asleep, float energyCap, float restoreMul = 1.0f);
  void add(float dValence, float dArousal, float dEnergy, float energyCap);
  // Face chosen from mood when no short reaction is active (spec §2, layer 2).
  Expression expression() const;

  float valenceBase = 0.2f;
  float valence = 0.2f;  // -1..1
  float arousal = 0.3f;  // 0..1
  float energy = 0.8f;   // 0..1
};

}  // namespace robot
