#include "vision/FaceMimic.h"

#include <cmath>

#include "config/Config.h"
#include "vision/VisionPipeline.h"

namespace robot {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kAspect = static_cast<float>(cfg::kCamH) / cfg::kCamW;  // y in width units

// |v| up to dead → 0, from dead to max → 0..1, with the sign of v.
float shaped(float v, float dead, float max) {
  const float a = std::fabs(v);
  if (a <= dead) return 0.0f;
  float n = (a - dead) / (max - dead);
  if (n > 1.0f) n = 1.0f;
  return v < 0.0f ? -n : n;
}

float median3(const float* h, int n) {
  if (n <= 1) return h[0];
  if (n == 2) return 0.5f * (h[0] + h[1]);
  const float a = h[0], b = h[1], c = h[2];
  return std::fmax(std::fmin(a, b), std::fmin(std::fmax(a, b), c));
}
}  // namespace

void FaceMimic::reset() {
  const float keep = remembered_;
  *this = FaceMimic();
  remembered_ = keep;
}

void FaceMimic::startPerson(uint32_t now) {
  reset();
  firstAt_ = now;
  if (remembered_ > 0.0f) smileBase_ = remembered_;  // 53.2: a smile on arrival is seen too
}

int FaceMimic::onFace(const FaceObs& f, uint32_t now, Event* out, int maxOut) {
  if (!f.marks) return 0;
  int count = 0;
  if (!any_ || now - lastAt_ > cfg::kMimicNewPersonMs) {  // someone (new): learn their usual face again
    if (smiling_ && count < maxOut) out[count++] = makeEvent(EventType::Smile, now, 0.0f);
    startPerson(now);
  }
  any_ = true;
  lastAt_ = now;

  // As the user sees it in a mirror: the camera faces them, so its left is their right.
  float x[5], y[5];
  for (int i = 0; i < 5; ++i) {
    x[i] = cfg::kCameraMirror ? -f.mx[i] : f.mx[i];
    y[i] = f.my[i] * kAspect;
  }
  int a = kMarkEyeA, b = kMarkEyeB;
  if (x[a] > x[b]) {
    a = kMarkEyeB;
    b = kMarkEyeA;
  }
  const float dx = x[b] - x[a], dy = y[b] - y[a];
  const float eyeDist = std::sqrt(dx * dx + dy * dy);
  if (eyeDist < 1e-3f) return count;
  const float rollDeg = std::atan2(dy, dx) * 180.0f / kPi;
  // Into the face's own frame (tilt undone): u along the eyes, v down the face.
  const float c = dx / eyeDist, s = dy / eyeDist;
  const float mx0 = 0.5f * (x[a] + x[b]), my0 = 0.5f * (y[a] + y[b]);
  auto u = [&](int i) { return (x[i] - mx0) * c + (y[i] - my0) * s; };
  auto v = [&](int i) { return -(x[i] - mx0) * s + (y[i] - my0) * c; };
  const float yawRaw = u(kMarkNose) / eyeDist;
  const float mouthV = 0.5f * (v(kMarkMouthA) + v(kMarkMouthB));
  const float mdx = x[kMarkMouthA] - x[kMarkMouthB], mdy = y[kMarkMouthA] - y[kMarkMouthB];
  const float smileRaw = std::sqrt(mdx * mdx + mdy * mdy) / eyeDist;
  const bool frontal = std::fabs(yawRaw) < cfg::kMimicFrontalYaw && std::fabs(rollDeg) < cfg::kMimicFrontalRollDeg;
  ++samples_;
  // 53.2: warmed up by time (the detector's pace varies: ~1 face a second with face detection squeezed)
  const bool warm = samples_ >= 2 && now - firstAt_ >= cfg::kMimicWarmupMs;

  // up / down, against this person's usual (learned while facing the robot)
  float pitchOff = 0.0f;
  if (mouthV > 1e-3f) {
    const float pitchRaw = v(kMarkNose) / mouthV;
    if (samples_ == 1) pitchBase_ = pitchRaw;
    else if (frontal) pitchBase_ += cfg::kMimicPitchLearn * (pitchRaw - pitchBase_);
    pitchOff = pitchRaw - pitchBase_;
  }

  pose_.roll = shaped(rollDeg, cfg::kMimicRollDeadDeg, cfg::kMimicRollMaxDeg);
  pose_.yaw = shaped(yawRaw, cfg::kMimicYawDead, cfg::kMimicYawMax);
  pose_.pitch = warm ? shaped(pitchOff, cfg::kMimicPitchDead, cfg::kMimicPitchMax) : 0.0f;

  // smile: the median of the last three (one bad point doesn't make a smile)
  if (frontal) {
    smileHist_[smileN_ % 3] = smileRaw;
    ++smileN_;
    const float m = median3(smileHist_, smileN_ < 3 ? smileN_ : 3);
    smileNow_ = m;
    const bool known = remembered_ > 0.0f;
    if (smileN_ == 1 && !known) smileBase_ = m;
    else if (m < smileBase_) smileBase_ += cfg::kSmileLearnDown * (m - smileBase_);
    else if (!smiling_) smileBase_ += cfg::kSmileLearnUp * (m - smileBase_);
    // Judged once the usual mouth is known: remembered (53.2), or learned for a moment. Two faces at
    // least - the median of two is already proof against one bad point.
    if ((known || warm) && smileN_ >= 2 && smileBase_ > 1e-3f) {
      if (!smiling_) {
        if (m > smileBase_ * cfg::kSmileOn) {  // 53.2: one (median) face is enough, was two in a row
          smiling_ = true;
          smileSince_ = now;
          offCount_ = 0;
          if (count < maxOut) out[count++] = makeEvent(EventType::Smile, now, 1.0f);
        }
      } else {
        offCount_ = m < smileBase_ * cfg::kSmileOff ? offCount_ + 1 : 0;
        // A "smile" that never ends is their usual face (or a wrong memory): learn it instead.
        const bool stuck = now - smileSince_ >= cfg::kSmileMaxMs;
        if (stuck) smileBase_ = m;
        if (offCount_ >= 2 || stuck) {
          smiling_ = false;
          onCount_ = 0;
          if (count < maxOut) out[count++] = makeEvent(EventType::Smile, now, 0.0f);
        }
      }
    }
    if (warm && !smiling_) remembered_ = smileBase_;  // what the next face starts from
  }
  if (count < maxOut) out[count++] = makeEvent(EventType::FacePose, now, pose_.roll, pose_.yaw, pose_.pitch);
  return count;
}

int FaceMimic::noFace(uint32_t now, Event* out, int maxOut) {
  if (smiling_ && now - lastAt_ > cfg::kSmileLostMs && maxOut > 0) {
    smiling_ = false;
    onCount_ = offCount_ = 0;
    out[0] = makeEvent(EventType::Smile, now, 0.0f);
    return 1;
  }
  return 0;
}

}  // namespace robot
