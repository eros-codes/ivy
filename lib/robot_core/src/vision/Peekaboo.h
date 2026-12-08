// =============================================================================
// Peekaboo.h — قایم‌باشک (آپدیت ۱۹)
//
// قایم شدن: آدم این‌جا بود (و تصویر آرام بود: یک «عکس» کوچک ۴۰×۳۰ از همان لحظه نگه داشته
// می‌شود) و بعد دست‌کم ۰٫۸ ثانیه هیچ صورتی دیده نشد و:
//   - دور صورت با آن عکس خیلی فرق کرد (دست جلوی صورت) — فقط وقتی تشخیص صورت همین آدم را
//     می‌دید، چون فقط آن می‌تواند «قایم شد» را از «جابه‌جا نشست» جدا کند؛ یا
//   - تصویر خیلی تاریک‌تر شد (دست روی دوربین) در حالی که نور اتاق (LDR) عوض نشده — همیشه.
// پیدا شدن: تصویر دوباره شبیه همان عکس شد (بدون نیاز به تشخیص صورت)، یا صورتی تقریباً
// به همان اندازه همان‌جا دیده شد. ۱۰ ثانیه برنگردد: دست می‌کشد.
// ربات خودش تکان بخورد یا چراغ اتاق خاموش شود: بازی بی‌صدا لغو می‌شود.
// «عکس» فقط شکل کلی روشنی است (بدون رنگ، ۴۰×۳۰)، فقط در حافظه، و مدام عوض می‌شود.
// =============================================================================
#pragma once
#include <cstdint>

#include "config/Config.h"
#include "events/Event.h"

namespace robot {

struct FaceObs;

class Peekaboo {
 public:
  static constexpr int kCells = (cfg::kCamW / cfg::kCamBlock) * (cfg::kCamH / cfg::kCamBlock);

  enum class State : uint8_t { Watching, Covered, Hidden };

  void reset();
  // Room light from the LDR, 0..1 (<0 = no LDR).
  void setRoomLight(float level) { room_ = level; }
  // Every camera frame: cells = the 40x30 picture, normalised (mean 0); mean = raw brightness.
  // present = someone is around; px/py = where (image -1..1). Emits PeekHide / PeekReveal /
  // PeekGiveUp (intensity 1 = gave up waiting, 0 = called off quietly). dirX/dirY = image position.
  // still = nothing in the picture is moving right now.
  int frame(const float* cells, float mean, bool still, bool selfMoving, bool present, float px, float py,
            uint32_t now, Event* out, int maxOut);
  // The face detector found a face / looked and found none.
  int onFace(const FaceObs& f, uint32_t now, Event* out, int maxOut);
  void noFace();

  State state() const { return st_; }
  bool haveRef() const { return haveRef_; }
  float changedShare() const { return diff_; }  // vs. the picture from before (debug)

 private:
  int end(EventType type, float intensity, uint32_t now, Event* out, int maxOut);

  State st_ = State::Watching;
  float ref_[kCells];
  bool haveRef_ = false;
  int rx0_ = 0, rx1_ = 40, ry0_ = 0, ry1_ = 30;  // compared part of the picture (cells)
  float refMean_ = 0.0f, refRoom_ = -1.0f, refX_ = 0.0f, refY_ = 0.0f, refFace_ = 0.0f;
  uint32_t refAt_ = 0, calmSince_ = 0;
  bool calm_ = false;
  bool accept_ = false;
  bool refFaceMode_ = false;
  bool hiddenDark_ = false;  // hiding = a hand on the camera (dark), not over the face  // the reference was taken while the face detector saw the face  // the next calm view becomes the reference even if it looks "covered"
  uint32_t coveredSince_ = 0, hiddenSince_ = 0, lastFaceAt_ = 0, gaveUpAt_ = 0;
  bool anyFace_ = false, gaveUp_ = false;
  int revealFrames_ = 0;
  float room_ = -1.0f;
  float diff_ = 0.0f;
  bool faceLast_ = false;  // the detector's last look found a face
};

}  // namespace robot
