#include "sensing/BatteryMonitor.h"

#include "config/Config.h"
#include "util/MathUtil.h"

namespace robot {

bool BatteryMonitor::update(float volts, uint32_t now, Event& ev) {
  if (volts <= 0.0f) return false;
  if (!init_) {
    init_ = true;
    volts_ = fast_ = slow_ = volts;
  } else {
    const float dt = static_cast<float>(now - last_);
    volts_ = approach(volts_, volts, dt, cfg::kBatteryTauS * 1000.0f);
    fast_ = approach(fast_, volts, dt, cfg::kBatteryFastTauS * 1000.0f);
    slow_ = approach(slow_, volts, dt, cfg::kBatterySlowTauS * 1000.0f);
  }
  last_ = now;

  // Update 47: charging? A jump of the voltage (fast vs slow average) that lasts a few seconds -
  // a loud sound's dip is shorter. Up = the charger was plugged in, down = taken out.
  const float jump = fast_ - slow_;
  const bool towards = charging_ ? jump < -cfg::kBatteryChargeJumpV : jump > cfg::kBatteryChargeJumpV;
  if (!towards) {
    jumpSince_ = 0;
  } else if (jumpSince_ == 0) {
    jumpSince_ = now | 1;
  } else if (now - jumpSince_ >= cfg::kBatteryChargeConfirmMs) {
    charging_ = !charging_;
    jumpSince_ = 0;
    slow_ = fast_;  // the new level is the reference from here
  }
  // The bar: 4 steps with a little hysteresis (no flicker on the border).
  int level = 0;
  for (int i = 0; i < 4; ++i)
    if (volts_ >= cfg::kBatteryBarV[i]) level = i + 1;
  if (bars_ < 0)
    bars_ = level;
  else if (level > bars_ && volts_ >= cfg::kBatteryBarV[level - 1] + cfg::kBatteryBarHystV)
    bars_ = level;
  else if (level < bars_ && volts_ < cfg::kBatteryBarV[bars_ - 1] - cfg::kBatteryBarHystV)
    bars_ = level;

  BatteryState next = state_;
  switch (state_) {
    case BatteryState::Unknown:
      next = volts_ < cfg::kBatteryCriticalV ? BatteryState::Critical
             : volts_ < cfg::kBatteryLowV    ? BatteryState::Low
                                             : BatteryState::Ok;
      break;
    case BatteryState::Ok:
      if (volts_ < cfg::kBatteryCriticalV) next = BatteryState::Critical;
      else if (volts_ < cfg::kBatteryLowV) next = BatteryState::Low;
      break;
    case BatteryState::Low:
      if (volts_ < cfg::kBatteryCriticalV) next = BatteryState::Critical;
      else if (volts_ > cfg::kBatteryLowRecoverV) next = BatteryState::Ok;
      break;
    case BatteryState::Critical:
      if (volts_ > cfg::kBatteryLowRecoverV) next = BatteryState::Ok;
      else if (volts_ > cfg::kBatteryCriticalRecoverV) next = BatteryState::Low;
      break;
  }
  if (next == state_) return false;
  state_ = next;
  const EventType t = next == BatteryState::Critical ? EventType::BatteryCritical
                      : next == BatteryState::Low    ? EventType::BatteryLow
                                                     : EventType::BatteryOk;
  ev = makeEvent(t, now, volts_);
  return true;
}

const char* batteryStateName(BatteryState s) {
  switch (s) {
    case BatteryState::Ok: return "Ok";
    case BatteryState::Low: return "Low";
    case BatteryState::Critical: return "Critical";
    default: return "Unknown";
  }
}

}  // namespace robot
