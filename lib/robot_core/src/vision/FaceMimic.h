// =============================================================================
// FaceMimic.h — ربات حالت سر و لبخند آدم را مثل آینه تقلید می‌کند (آپدیت ۱۹)
//
// از ۵ نقطه‌ی صورت (دو چشم، نوک بینی، دو گوشه‌ی لب) که تشخیص صورت می‌دهد:
//   کج کردن سر  — زاویه‌ی خط دو چشم
//   چرخاندن سر  — نوک بینی چقدر از وسط دو چشم کنار رفته (به اندازه‌ی فاصله‌ی چشم‌ها)
//   بالا / پایین — نوک بینی بین خط چشم‌ها و خط دهان کجاست، نسبت به حالت همیشگی همین آدم
//   لبخند       — پهنای دهان / فاصله‌ی چشم‌ها، نسبت به حالت همیشگی همین آدم
// «حالت همیشگی» برای هر آدم از نو یاد گرفته می‌شود (چند ثانیه‌ی اول). آپدیت ۵۳.۲: پهنای دهان همیشگی
// آخرین آدم یادش می‌ماند (حتی بعد از ریستارت) تا لبخندِ همان اول هم دیده شود. همه‌چیز آینه‌ای است:
// همان‌طور که کاربر خودش را در آینه می‌بیند. هیچ تصویری نگه داشته نمی‌شود.
// =============================================================================
#pragma once
#include <cstdint>

#include "events/Event.h"

namespace robot {

struct FaceObs;

struct MimicPose {
  float roll = 0.0f;   // -1..1: + = the right side (as the user sees it) lower
  float yaw = 0.0f;    // -1..1: + = turned to the user's right (as in a mirror)
  float pitch = 0.0f;  // -1..1: + = looking down
};

class FaceMimic {
 public:
  void reset();
  // A face (with its 5 points, else nothing happens). Emits FacePose, and Smile when that changes.
  int onFace(const FaceObs& f, uint32_t now, Event* out, int maxOut);
  // The detector looked and found no face: a smile ends after a while.
  int noFace(uint32_t now, Event* out, int maxOut);

  // Update 53.2: the usual mouth width (mouth / eye distance) remembered from before - used from the
  // first face on (a smile on arrival is seen), then learned as always. 0 = nothing remembered.
  void remember(float smileUsual) { remembered_ = smileUsual > 0.05f && smileUsual < 5.0f ? smileUsual : 0.0f; }
  // What's worth remembering now (0 = nothing learned yet).
  float rememberNow() const { return remembered_; }

  const MimicPose& pose() const { return pose_; }
  bool smiling() const { return smiling_; }
  // for tests and the serial log
  float smileRatio() const { return smileNow_; }
  float smileUsual() const { return smileBase_; }

 private:
  void startPerson(uint32_t now);

  float remembered_ = 0.0f;  // survives reset()
  bool any_ = false;
  uint32_t lastAt_ = 0, firstAt_ = 0, smileSince_ = 0;
  int samples_ = 0;
  float pitchBase_ = 0.0f;
  float smileHist_[3] = {0, 0, 0};
  int smileN_ = 0;
  float smileNow_ = 0.0f, smileBase_ = 0.0f;
  bool smiling_ = false;
  int onCount_ = 0, offCount_ = 0;
  MimicPose pose_;
};

}  // namespace robot
