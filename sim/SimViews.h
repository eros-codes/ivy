// =============================================================================
// SimViews.h — نمای OLED و نمای دوربین مصنوعی در شبیه‌ساز
// =============================================================================
#pragma once
#include <QWidget>
#include <cstdint>

class SimDisplay;

class OledView : public QWidget {
  Q_OBJECT
 public:
  explicit OledView(const SimDisplay& display, QWidget* parent = nullptr);
  void setVibration(uint8_t duty) { vib_ = duty; }
  void toggleColor() { blue_ = !blue_; update(); }
  QSize sizeHint() const override { return {128 * 5 + 24, 64 * 5 + 24}; }

 protected:
  void paintEvent(QPaintEvent*) override;

 private:
  const SimDisplay& display_;
  uint8_t vib_ = 0;
  bool blue_ = false;
};

// Shows the synthetic 160x120 camera image + the motion detector's changed cells.
// Drag with the mouse to move the "person".
class CameraView : public QWidget {
  Q_OBJECT
 public:
  explicit CameraView(QWidget* parent = nullptr);
  void setImage(const uint8_t* gray160x120, const uint8_t* changedMask40x30, bool cameraOn);
  void setFaceBox(bool show, float cx, float cy, float half) { face_ = show; fx_ = cx; fy_ = cy; fh_ = half; }
  QSize sizeHint() const override { return {160 * 2, 120 * 2}; }

 signals:
  void personDragged(float x, float y);

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;

 private:
  uint8_t img_[160 * 120] = {};
  uint8_t mask_[40 * 30] = {};
  bool on_ = true;
  bool face_ = false;
  float fx_ = 0, fy_ = 0, fh_ = 0;  // face box in 160x120 image pixels
};
