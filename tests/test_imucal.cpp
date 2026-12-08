// Update 51: the three-pose accelerometer calibration (sensing/ImuCalibration).
#include <cmath>

#include "TestHarness.h"
#include "sensing/ImuCalibration.h"

using namespace robot;

namespace {
// a reading of the sensor: gravity (unit, robot = IMU axes when mounted straight) turned by the
// mounting tilt (rotation about `axis` by `deg`), plus the zero error
void reading(const float g[3], const float axis[3], float deg, const float bias[3], float out[3]) {
  const float a = deg * 3.14159265f / 180.0f, c = std::cos(a), s = std::sin(a);
  const float n = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
  const float k[3] = {axis[0] / n, axis[1] / n, axis[2] / n};
  const float kd = k[0] * g[0] + k[1] * g[1] + k[2] * g[2];
  const float kx[3] = {k[1] * g[2] - k[2] * g[1], k[2] * g[0] - k[0] * g[2], k[0] * g[1] - k[1] * g[0]};
  for (int i = 0; i < 3; ++i) out[i] = g[i] * c + kx[i] * s + k[i] * kd * (1 - c) + bias[i];
}
void unit(float x, float y, float z, float o[3]) {
  const float n = std::sqrt(x * x + y * y + z * z);
  o[0] = x / n;
  o[1] = y / n;
  o[2] = z / n;
}
}  // namespace

TEST(ImuCalFromThisRobotsOwnReadings) {
  // update 49's log: standing, on its back, on its right side
  const float a[3] = {1.018f, -0.089f, -0.149f}, b[3] = {0.361f, 0.159f, 0.894f}, c[3] = {0.048f, -0.977f, 0.266f};
  ImuCal cal;
  CHECK(solveThreePose(a, b, c, 0, 1.0f, cal) == ImuCalError::Ok);
  CHECK_NEAR(cal.b[0], 0.027f, 0.003f);
  CHECK_NEAR(cal.b[1], -0.022f, 0.003f);
  CHECK_NEAR(cal.b[2], -0.031f, 0.003f);
  CHECK_NEAR(cal.tiltDeg(), 7.8f, 0.3f);
  float x, y, z;
  cal.apply(a[0], a[1], a[2], x, y, z);  // standing now reads straight up
  CHECK_NEAR(x, 1.0f, 0.002f);
  CHECK_NEAR(y, 0.0f, 0.002f);
  CHECK_NEAR(z, 0.0f, 0.002f);
  cal.apply(b[0], b[1], b[2], x, y, z);  // and every pose reads exactly 1 g
  CHECK_NEAR(std::sqrt(x * x + y * y + z * z), 1.0f, 0.002f);
  CHECK(z > 0.9f);  // on its back: "towards the user" points up, clearer than before (0.894)
}

TEST(ImuCalSeparatesZeroErrorFromMountingTilt) {
  // any lying angles (it rests on its round head), any tilt and zero error
  const float bias[3] = {0.04f, -0.05f, 0.02f};
  const float axis[3] = {0.3f, 1.0f, -0.6f};
  float g1[3], g2[3], g3[3], m1[3], m2[3], m3[3];
  unit(1.0f, 0.0f, 0.0f, g1);               // standing
  unit(0.2f, 0.1f, 0.97f, g2);              // on its back, ~78 degrees
  unit(0.05f, -0.95f, 0.3f, g3);            // on its side, leaning
  reading(g1, axis, 11.0f, bias, m1);
  reading(g2, axis, 11.0f, bias, m2);
  reading(g3, axis, 11.0f, bias, m3);
  ImuCal cal;
  CHECK(solveThreePose(m1, m2, m3, 0, 1.0f, cal) == ImuCalError::Ok);
  for (int i = 0; i < 3; ++i) CHECK_NEAR(cal.b[i], bias[i], 0.001f);
  // only the part of the tilt that moves "up" can be seen (a turn about the up axis can't, and
  // doesn't matter): the correction is exactly that angle
  const float u[3] = {m1[0] - bias[0], m1[1] - bias[1], m1[2] - bias[2]}, e[3] = {1.0f, 0.0f, 0.0f};
  CHECK_NEAR(cal.tiltDeg(), angleDeg(u, e), 0.1f);
  CHECK(cal.tiltDeg() > 5.0f);
  float x, y, z;
  cal.apply(m1[0], m1[1], m1[2], x, y, z);
  CHECK_NEAR(x, 1.0f, 0.001f);
  // the old one-pose IMUCAL took the tilt for zero error: lying on its side it was this far off
  float old[3];
  for (int i = 0; i < 3; ++i) old[i] = m3[i] - (m1[i] - g1[i]);
  const float oldErr = std::fabs(std::sqrt(old[0] * old[0] + old[1] * old[1] + old[2] * old[2]) - 1.0f);
  cal.apply(m3[0], m3[1], m3[2], x, y, z);
  const float newErr = std::fabs(std::sqrt(x * x + y * y + z * z) - 1.0f);
  CHECK(newErr < 0.002f);
  CHECK(oldErr > 10.0f * newErr);
}

TEST(ImuCalRefusesBadPoses) {
  const float up[3] = {1.0f, 0.0f, 0.0f}, up2[3] = {0.98f, 0.1f, 0.0f}, side[3] = {0.0f, -1.0f, 0.0f};
  ImuCal cal;
  CHECK(solveThreePose(up, up2, side, 0, 1.0f, cal) == ImuCalError::PosesTooAlike);
  // lying first instead of standing
  const float back[3] = {0.0f, 0.0f, 1.0f}, other[3] = {0.0f, 0.7f, -0.7f};
  CHECK(solveThreePose(back, side, other, 0, 1.0f, cal) == ImuCalError::TiltTooBig ||
        solveThreePose(back, side, other, 0, 1.0f, cal) == ImuCalError::BiasTooBig);
  // moved while measuring: readings far off a 1 g sphere
  const float a[3] = {1.4f, 0.0f, 0.0f}, b[3] = {0.0f, 0.0f, 1.4f}, c[3] = {0.0f, -1.4f, 0.0f};
  CHECK(solveThreePose(a, b, c, 0, 1.0f, cal) != ImuCalError::Ok);
}

TEST(ImuTiltOnlyCalibrationKeepsMagnitudes) {
  const float b[3] = {0.027f, -0.023f, -0.031f}, up[3] = {1.018f, -0.089f, -0.149f};
  const ImuCal cal = tiltCal(b, up, 0, 1.0f);
  float x, y, z;
  cal.apply(0.3f, 0.5f, -0.4f, x, y, z);
  const float d0 = std::sqrt((0.3f - b[0]) * (0.3f - b[0]) + (0.5f - b[1]) * (0.5f - b[1]) + (-0.4f - b[2]) * (-0.4f - b[2]));
  CHECK_NEAR(std::sqrt(x * x + y * y + z * z), d0, 1e-4f);
}
