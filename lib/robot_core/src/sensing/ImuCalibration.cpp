#include "sensing/ImuCalibration.h"

#include <cmath>

namespace robot {

namespace {
constexpr float kRadToDeg = 57.2957795f;

inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void cross(const float* a, const float* b, float* o) {
  o[0] = a[1] * b[2] - a[2] * b[1];
  o[1] = a[2] * b[0] - a[0] * b[2];
  o[2] = a[0] * b[1] - a[1] * b[0];
}
inline float norm(const float* a) { return std::sqrt(dot(a, a)); }
}  // namespace

float ImuCal::tiltDeg() const {
  const float tr = r[0] + r[4] + r[8];
  float c = (tr - 1.0f) / 2.0f;
  c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
  return std::acos(c) * kRadToDeg;
}

const char* imuCalErrorText(ImuCalError e) {
  switch (e) {
    case ImuCalError::Ok: return "ok";
    case ImuCalError::PosesTooAlike: return "two of the poses were the same - turn it further each time";
    case ImuCalError::NoSphere: return "the readings don't add up - it probably moved while measuring";
    case ImuCalError::BiasTooBig: return "the zero error came out far too big - it probably moved";
    case ImuCalError::TiltTooBig: return "the first pose wasn't standing upright";
  }
  return "?";
}

float angleDeg(const float a[3], const float b[3]) {
  const float na = norm(a), nb = norm(b);
  if (na <= 0.0f || nb <= 0.0f) return 0.0f;
  float c = dot(a, b) / (na * nb);
  c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
  return std::acos(c) * kRadToDeg;
}

ImuCal tiltCal(const float b[3], const float up[3], int upAxis, float upSign) {
  ImuCal cal;
  for (int i = 0; i < 3; ++i) cal.b[i] = b[i];
  float u[3] = {up[0] - b[0], up[1] - b[1], up[2] - b[2]};
  const float nu = norm(u);
  if (nu <= 0.0f) return cal;
  for (float& v : u) v /= nu;
  float e[3] = {0.0f, 0.0f, 0.0f};
  e[upAxis] = upSign;
  // the smallest rotation that takes u onto e (Rodrigues): R = I + K + K²·(1 − c)/s²
  float v[3];
  cross(u, e, v);
  const float s2 = dot(v, v), c = dot(u, e);
  if (s2 < 1e-12f) return cal;  // already up (or exactly upside down: not a tilt)
  const float k = (1.0f - c) / s2;
  const float K[9] = {0.0f, -v[2], v[1], v[2], 0.0f, -v[0], -v[1], v[0], 0.0f};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) {
      float kk = 0.0f;
      for (int m = 0; m < 3; ++m) kk += K[i * 3 + m] * K[m * 3 + j];
      cal.r[i * 3 + j] = (i == j ? 1.0f : 0.0f) + K[i * 3 + j] + kk * k;
    }
  return cal;
}

ImuCalError solveThreePose(const float p1[3], const float p2[3], const float p3[3], int upAxis, float upSign,
                           ImuCal& out) {
  if (angleDeg(p1, p2) < kMinPoseAngleDeg || angleDeg(p1, p3) < kMinPoseAngleDeg ||
      angleDeg(p2, p3) < kMinPoseAngleDeg)
    return ImuCalError::PosesTooAlike;
  // circumcentre of the triangle p1 p2 p3, and the normal of its plane
  const float ab[3] = {p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2]};
  const float ac[3] = {p3[0] - p1[0], p3[1] - p1[1], p3[2] - p1[2]};
  float n[3];
  cross(ab, ac, n);
  const float nn = dot(n, n);
  if (nn < 1e-8f) return ImuCalError::PosesTooAlike;
  float t1[3], t2[3];
  cross(n, ab, t1);
  cross(ac, n, t2);
  const float sab = dot(ab, ab), sac = dot(ac, ac);
  float cc[3];
  for (int i = 0; i < 3; ++i) cc[i] = p1[i] + (sac * t1[i] + sab * t2[i]) / (2.0f * nn);
  const float d1[3] = {p1[0] - cc[0], p1[1] - cc[1], p1[2] - cc[2]};
  const float r2 = dot(d1, d1);
  // centre of the 1 g sphere: on the normal through the circumcentre, sqrt(1 - r²) away
  float h2 = 1.0f - r2;
  if (h2 < -0.08f) return ImuCalError::NoSphere;  // the points are spread wider than 1 g
  if (h2 < 0.0f) h2 = 0.0f;                         // (a slightly-off scale: centre in the plane)
  const float h = std::sqrt(h2), ln = std::sqrt(nn);
  float bA[3], bB[3];
  for (int i = 0; i < 3; ++i) {
    bA[i] = cc[i] + h * n[i] / ln;
    bB[i] = cc[i] - h * n[i] / ln;
  }
  const float* b = norm(bA) <= norm(bB) ? bA : bB;
  if (norm(b) > kMaxBiasG) return ImuCalError::BiasTooBig;
  ImuCal cal = tiltCal(b, p1, upAxis, upSign);
  if (cal.tiltDeg() > kMaxTiltDeg) return ImuCalError::TiltTooBig;
  out = cal;
  return ImuCalError::Ok;
}

}  // namespace robot
