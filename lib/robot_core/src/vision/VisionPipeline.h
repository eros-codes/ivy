// =============================================================================
// VisionPipeline.h — «کسی آنجاست؟ کجاست؟» از روی دوربین — آپدیت ۱۵
//
// مثل چشم جاندار، سه چیز را از هم جدا می‌کند:
//
// ۱) حرکت خود ربات (ego-motion): اگر کل تصویر با هم جابه‌جا شد، دوربین تکان خورده نه آدم.
//    جابه‌جایی کل تصویر بین دو فریم اندازه گرفته می‌شود (جست‌وجوی درشت روی 40x30، بعد
//    Lucas–Kanade زیرپیکسلی روی 80x60 با وزن مقاوم، تا آدمِ در حال حرکت نتیجه را نکشد).
//    فقط اگر بیشتر تکه‌های تصویر (۹ تکه) با هم موافق باشند «دوربین تکان خورده». سنسور حرکت (IMU) و
//    موتور ویبره هم مستقیم خبر می‌دهند. حرکت کوچک: جبران می‌شود. حرکت بزرگ: آن لحظه‌ها
//    برای حرکت نادیده گرفته می‌شوند (مثل چشم ما موقع چرخیدن سر).
// ۲) تغییر نور: هر خانه‌ی 4x4 با همان خانه در فریم قبل (جابه‌جایی جبران‌شده) مقایسه می‌شود،
//    بعد از برازش «روشنی و کنتراست محلی». نور، الگوی خانه را عوض نمی‌کند؛ حرکت می‌کند.
//    آستانه از نویز همان خانه (که یاد گرفته می‌شود) و خطای جاافتادن روی لبه‌ها می‌آید.
// ۳) آدم: خانه‌های تغییرکرده به لکه‌ها (blob) تقسیم می‌شوند. یک «هدف» دنبال می‌شود که
//    صورت (دقیق، ~۳ بار در ثانیه) و حرکت (هر فریم) را با هم ترکیب می‌کند. حرکت دور از
//    هدف (دست کسی دیگر، رهگذر) هدف را نمی‌دزدد، مگر هدف مدتی دیده نشده باشد. وقتی ربات
//    خودش جابه‌جا می‌شود، جای هدف در تصویر هم به همان اندازه جابه‌جا می‌شود.
//
// آپدیت ۲۳ (بدون تشخیص صورت): تکه‌های حرکتِ یک آدم (دو لبه‌ی پیراهن ساده، دست) با هم یک آدم‌اند؛
// وقتی ایستاد، هدف تا آخرین جای دیده‌شده می‌رود؛ از لبه‌ی تصویر بیرون رفت = رفت (PersonLeft، همان لحظه).
//
// همه‌چیز در مختصات تصویر (-1..1) و یک نگاشت واحد به جهت نگاه چشم‌ها.
// هیچ تصویری ذخیره نمی‌شود و هویت هیچ‌کس تشخیص داده نمی‌شود.
// =============================================================================
#pragma once
#include <cstdint>

#include "config/Config.h"
#include "events/Event.h"
#include "vision/FaceMimic.h"
#include "vision/Peekaboo.h"

namespace robot {

// A face found by the detector (where only): image coordinates -1..1, not mirrored.
struct FaceObs {
  float cx = 0.0f, cy = 0.0f;
  float size = 0.0f;   // box width / image width
  float score = 0.0f;
  // Update 19: five points of the face, if the detector gave them (image coordinates -1..1,
  // not mirrored; x by width, y by height). Index: FaceMark.
  bool marks = false;
  float mx[5] = {0, 0, 0, 0, 0};
  float my[5] = {0, 0, 0, 0, 0};
};
// The detector's order (esp-dl): eye, mouth corner, nose, the other eye, the other mouth corner.
enum FaceMark : int { kMarkEyeA = 0, kMarkMouthA = 1, kMarkNose = 2, kMarkEyeB = 3, kMarkMouthB = 4 };

struct VisionTarget {
  bool valid = false;
  float x = 0.0f, y = 0.0f;  // image coordinates -1..1 (not mirrored)
  bool fromFace = false;     // a face was seen there recently
  float size = 0.0f;         // face width / image width (0 = no face)
};

struct VisionDebug {
  float shiftX = 0.0f, shiftY = 0.0f;  // camera movement since the last frame (pixels of 160x120)
  int agree = 0;                       // ninths of the image that moved together (<0: too few to tell)
  bool ego = false;                    // the camera moved (compensated)
  bool suppressed = false;             // moved too much / scrambled: no motion this frame
  bool lighting = false;               // light changed, not things
  float changedRatio = 0.0f;           // share of cells that changed
  int blobs = 0;
  float biggest = 0.0f;                // share of the image in the biggest blob
  float grain = 0.0f;                  // how grainy the picture is: the cells' learned noise, averaged
};

class VisionPipeline {
 public:
  static constexpr int kW = cfg::kCamW, kH = cfg::kCamH;          // 160x120
  static constexpr int kW2 = kW / 2, kH2 = kH / 2;                // 80x60
  static constexpr int kCW = kW / cfg::kCamBlock, kCH = kH / cfg::kCamBlock;  // 40x30 cells
  static constexpr int kCells = kCW * kCH;
  static constexpr int kMaxBlobs = 8;

  VisionPipeline();
  void reset();  // camera restarted / re-oriented: forget the last frame

  // Can the picture alone say "the camera moved"? Yes by default (no motion sensor). With an
  // IMU, no (update 17): a person close to the camera, filling most of the picture, moves like
  // the whole picture moving — on the real robot that was taken for camera shake in ~80 % of
  // the frames with someone in front, and their movement was thrown away. The IMU knows.
  void setImageEgo(bool on) { imageEgo_ = on; }
  // Room light from the LDR, 0..1 (<0 = none): peekaboo tells a hand on the camera from the
  // lights going off (update 19).
  void setRoomLight(float level) { peek_.setRoomLight(level); }

  // A grey 160x120 frame. selfMoving: the robot knows it moves itself (IMU, vibration motor).
  // Emits PersonAppeared / PersonMoved, and PeekHide / PeekReveal / PeekGiveUp (update 19).
  int processFrame(const uint8_t* gray, uint32_t now, bool selfMoving, Event* out, int maxOut);
  // The face detector ran on this frame (n may be 0: it looked and saw no face). Emits FaceSeen,
  // and with the face's 5 points FacePose / Smile (update 19).
  int onFaces(const FaceObs* faces, int n, uint32_t now, Event* out, int maxOut);
  // Every so often: PersonLeft after the presence timeout (intensity 0). Someone seen walking
  // out of the picture leaves at once: PersonLeft with intensity 1, towards where they went.
  int update(uint32_t now, Event* out, int maxOut);

  const VisionTarget& target() const { return target_; }
  const VisionDebug& debug() const { return dbg_; }
  bool present() const { return present_; }
  const uint8_t* changedMask() const { return mask_; }  // 40x30, 1 = moving thing
  const FaceMimic& mimic() const { return mimic_; }
  FaceMimic& mimic() { return mimic_; }  // 53.2: to give it the usual face remembered in the flash
  const Peekaboo& peekaboo() const { return peek_; }

  // Image position → where the eyes look (mirrored: the camera faces the user).
  static float gazeX(float imgX);
  static float gazeY(float imgY);

 private:
  struct Blob {
    int area = 0;
    int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    float cx = 0.0f, cy = 0.0f;
  };

  void prepare(const uint8_t* gray);
  bool registerFrames(float& tx, float& ty, int& agree, bool selfMoving);
  void detectChanges(float tx, float ty, bool compensated);
  int findBlobs();
  void blobHead(const Blob& b, float& x, float& y) const;
  void groupHead(int seed, float& x, float& y) const;
  int track(uint32_t now, bool suppressed, Event* out, int maxOut);
  int emitMoved(uint32_t now, bool big, Event* out, int maxOut, int count);

  // frames (normalised for brightness and contrast: auto-exposure is not a change)
  uint8_t prev_[kW * kH];
  float prevMean_ = 0.0f, prevSd_ = 1.0f;
  const uint8_t* cur_ = nullptr;
  float curMean_ = 0.0f, curSd_ = 1.0f;
  float half_[kW2 * kH2], prevHalf_[kW2 * kH2];  // 80x60, normalised
  float cell_[kCells], prevCell_[kCells];        // 40x30, normalised
  bool havePrev_ = false;

  // change detection
  float noise_[kCells];   // learned residual energy of each cell when nothing moves
  uint8_t mask_[kCells];  // 1 = changed (moving thing)
  uint8_t flat_[kCells];  // brightness changed but not the pattern
  uint8_t label_[kCells];
  int16_t stack_[kCells];
  Blob blobs_[kMaxBlobs];
  int nBlobs_ = 0;
  int calmFrames_ = 0;    // frames since the camera last moved a lot (motion waits a moment after)
  // Update 33: how grainy the picture is gets learned from every cell for a few frames after the
  // camera starts or the light jumps — before, only from cells that looked calm, so a grainy
  // dark picture (every cell above the first guess) never got learned: someone "moved" all the time.
  int warmup_ = 0;
  bool imageEgo_ = true;

  // the person
  VisionTarget target_;
  bool present_ = false;
  uint32_t lastFaceAt_ = 0, lastMotionAt_ = 0, lastSeenAt_ = 0;
  uint32_t lastMovedEventAt_ = 0, lastFaceEventAt_ = 0;
  bool anyMovedEvent_ = false, anyFaceEvent_ = false;
  float measX_ = 0.0f, measY_ = 0.0f;   // where the moving person was last measured (update 23)
  uint32_t lastMeasAt_ = 0;
  bool haveMeas_ = false;
  float vx_ = 0.0f;                     // its sideways speed (image units per second)
  float movedX_ = 0.0f, movedY_ = 0.0f; // the position the last PersonMoved told
  float shiftAccX_ = 0.0f, shiftAccY_ = 0.0f;  // camera movement since the last face (for the face's position)

  VisionDebug dbg_;
  FaceMimic mimic_;
  Peekaboo peek_;
};

}  // namespace robot
