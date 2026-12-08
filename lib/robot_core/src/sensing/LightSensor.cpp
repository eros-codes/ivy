#include "sensing/LightSensor.h"

#include "config/Config.h"
#include "util/MathUtil.h"

namespace robot {

void LightSensor::update(float level, bool available, uint32_t now) {
  available_ = available;
  if (!available) return;
  if (!init_) {
    init_ = true;
    level_ = level;
    dark_ = level < cfg::kLightDarkBelow;
    since_ = now;
    last_ = now;
    return;
  }
  level_ = approach(level_, level, static_cast<float>(now - last_), cfg::kLightTauS * 1000.0f);
  last_ = now;
  if (!dark_ && level_ < cfg::kLightDarkBelow) {
    dark_ = true;
    since_ = now;
  } else if (dark_ && level_ > cfg::kLightBrightAbove) {
    dark_ = false;
    since_ = now;
  }
}

}  // namespace robot
