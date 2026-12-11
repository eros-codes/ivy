// =============================================================================
// FaceDetector.h — پیدا کردن «جای» صورت در تصویر دوربین (نه هویت)
// مدل‌های رسمی Espressif با کتابخانه‌ی esp-dl که داخل Arduino-ESP32 هست:
//   ESPDet-Pico (یک مرحله‌ای، دقیق‌تر؛ پیش‌فرض از آپدیت ۱۸) و MSR + MNP (دو مرحله‌ای، سریع‌تر).
// =============================================================================
#pragma once
#include <cstdint>

namespace drv {

enum class FaceModel : uint8_t { Espdet = 0, MsrMnp = 1 };
const char* faceModelName(FaceModel m);

// What the detector saw on the last try (serial FACETEST / CAL FACESTAT).
// MSR+MNP: candidates = stage 1, faces = stage 2. ESPDet has one stage: both are the same.
struct FaceDiag {
  int candidates = 0;
  float bestCandidate = 0;
  int faces = 0;
  float bestFace = 0;
  uint32_t ms = 0;
};

struct FaceBox {
  float cx = 0.0f;     // -1 (image left) .. 1 (image right)
  float cy = 0.0f;     // -1 (top) .. 1 (bottom)
  float size = 0.0f;   // box width / image width (0..1)
  float score = 0.0f;
  // Update 19: 5 points of the face (eye, mouth corner, nose, eye, mouth corner; image -1..1),
  // from the MNP model looking closer at the face — for copying the head and the smile.
  bool marks = false;
  float mx[5] = {0, 0, 0, 0, 0};
  float my[5] = {0, 0, 0, 0, 0};
  float markScore = 0.0f;
};

class FaceDetector {
 public:
  // Loads ESPDet + MNP (call from the vision task); true if a detector works. Update 52.1: MSR,
  // the other detector, loads only when setModel(MsrMnp) asks for it.
  bool begin();
  bool loadMsr();
  void end();  // gives all the memory back (update 52.1: when too little internal RAM is left)
  bool ok() const { return has(model_) ; }
  bool has(FaceModel m) const { return m == FaceModel::Espdet ? espdetOk_ : msrOk_; }
  // Which model detect() uses. Falls back to the other one if this one didn't load.
  void setModel(FaceModel m);
  FaceModel model() const { return model_; }
  // rgb565 frame from the camera. Returns the most confident face.
  bool detect(const uint8_t* rgb565, int width, int height, FaceBox& out) {
    return detectWith(model_, rgb565, width, height, false, out);
  }
  // Any model, any picture: rgb888 = 3 bytes per pixel R,G,B (FACETEST's reference picture).
  bool detectWith(FaceModel m, const uint8_t* px, int width, int height, bool rgb888, FaceBox& out);
  const FaceDiag& diag() const { return diag_; }
  // Score thresholds (0..1; Espressif's default 0.5 / 0.5). ESPDet uses stage1.
  void setThresholds(float stage1, float stage2);
  // Byte order of the RGB565 pixels (esp32-camera gives big-endian).
  void setLittleEndian(bool le) { littleEndian_ = le; }
  bool littleEndian() const { return littleEndian_; }
  // Update 53.1: internal RAM each model took while loading (KB; -1 = not loaded).
  int espdetInternalKb() const { return espdetKb_; }
  int mnpInternalKb() const { return mnpKb_; }

 private:
  void* impl_ = nullptr;
  bool espdetOk_ = false, msrOk_ = false, mnpOk_ = false;
  int espdetKb_ = -1, mnpKb_ = -1;
  float stage2_ = 0.5f;
  FaceModel model_ = FaceModel::Espdet;
  bool littleEndian_ = false;
  FaceDiag diag_;
};

}  // namespace drv
