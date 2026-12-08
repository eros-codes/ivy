#include "behavior/Mood.h"

#include "config/Config.h"
#include "util/MathUtil.h"

namespace robot {

void Mood::reset(float e) {
  valenceBase = cfg::kValenceBase;
  valence = cfg::kValenceBase;
  arousal = cfg::kArousalBase;
  energy = e;
}

void Mood::update(float dtMs, bool asleep, float energyCap, float restoreMul) {
  if (dtMs <= 0.0f) return;
  valence = valenceBase + (valence - valenceBase) * halfLifeFactor(dtMs, cfg::kValenceHalfLifeS);
  arousal = cfg::kArousalBase + (arousal - cfg::kArousalBase) * halfLifeFactor(dtMs, cfg::kArousalHalfLifeS);
  const float hours = dtMs / 3600000.0f;
  energy += asleep ? cfg::kEnergyRestorePerHour * restoreMul * hours : -cfg::kEnergyDrainPerHour * hours;
  energy = clampf(energy, 0.0f, energyCap);
}

void Mood::add(float dv, float da, float de, float energyCap) {
  valence = clampf(valence + dv, -1.0f, 1.0f);
  arousal = clampf(arousal + da, 0.0f, 1.0f);
  energy = clampf(energy + de, 0.0f, energyCap);
}

Expression Mood::expression() const {
  if (energy < 0.25f) return Expression::Sleepy;
  if (valence < -0.4f && arousal > 0.5f) return Expression::Angry;
  if (valence < -0.3f) return Expression::Sad;
  if (valence > 0.4f && arousal > 0.6f) return Expression::Excited;
  if (valence > 0.3f) return Expression::Happy;
  if (arousal < 0.3f) return Expression::Calm;
  return Expression::Neutral;
}

}  // namespace robot
