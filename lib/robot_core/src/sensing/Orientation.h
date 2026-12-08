// =============================================================================
// Orientation.h — نگاشت محورهای IMU به دستگاه مختصات ربات
// x = سمت راست ربات، y = رو به کاربر، z = بالا  (تنظیم در Config.h)
// =============================================================================
#pragma once
#include "config/Config.h"

namespace robot {

inline void imuToRobotFrame(float ix, float iy, float iz, float& rx, float& ry, float& rz) {
  const float v[3] = {ix, iy, iz};
  rx = v[cfg::kImuRightAxis] * cfg::kImuRightSign;
  ry = v[cfg::kImuForwardAxis] * cfg::kImuForwardSign;
  rz = v[cfg::kImuUpAxis] * cfg::kImuUpSign;
}

}  // namespace robot
