#include "SimViews.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QRandomGenerator>
#include <cstring>

#include "SimDevices.h"

OledView::OledView(const SimDisplay& display, QWidget* parent) : QWidget(parent), display_(display) {
  setMinimumSize(128 * 3 + 24, 64 * 3 + 24);
  setFocusPolicy(Qt::NoFocus);
}

void OledView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.fillRect(rect(), QColor(18, 18, 22));
  const int scale = qMax(1, qMin((width() - 24) / 128, (height() - 24) / 64));
  int ox = (width() - 128 * scale) / 2, oy = (height() - 64 * scale) / 2;
  if (vib_ > 0) {  // the whole robot shakes a little while the motor runs
    const int a = 1 + vib_ / 100;
    ox += QRandomGenerator::global()->bounded(-a, a + 1);
    oy += QRandomGenerator::global()->bounded(-a, a + 1);
  }
  p.fillRect(ox - 6, oy - 6, 128 * scale + 12, 64 * scale + 12, QColor(5, 5, 8));
  const float bright = 0.35f + 0.65f * display_.contrast() / 255.0f;
  const QColor on = blue_ ? QColor(int(90 * bright), int(180 * bright), int(255 * bright))
                          : QColor(int(235 * bright), int(245 * bright), int(255 * bright));
  for (int y = 0; y < 64; ++y)
    for (int x = 0; x < 128; ++x)
      if (display_.pixel(x, y)) p.fillRect(ox + x * scale, oy + y * scale, scale - (scale > 3 ? 1 : 0), scale - (scale > 3 ? 1 : 0), on);
  if (vib_ > 0) {
    p.setPen(QColor(255, 180, 60));
    p.drawText(8, 18, QStringLiteral("VIBRATION %1").arg(vib_));
  }
}

CameraView::CameraView(QWidget* parent) : QWidget(parent) {
  setMinimumSize(160 * 2, 120 * 2);
  setFocusPolicy(Qt::NoFocus);
  setCursor(Qt::OpenHandCursor);
}

void CameraView::setImage(const uint8_t* gray, const uint8_t* mask, bool cameraOn) {
  std::memcpy(img_, gray, sizeof(img_));
  std::memcpy(mask_, mask, sizeof(mask_));
  on_ = cameraOn;
  update();
}

void CameraView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  // The preview is shown MIRRORED, like a mirror: stand on the right of the picture and the
  // robot looks to the right. (The raw camera image is left/right swapped relative to the
  // robot's own face; the firmware compensates with kCameraMirror.)
  p.save();
  p.translate(width(), 0);
  p.scale(-1, 1);
  QImage im(img_, 160, 120, 160, QImage::Format_Grayscale8);
  p.drawImage(rect(), im);
  if (on_) {
    const float sx = width() / 40.0f, sy = height() / 30.0f;
    for (int i = 0; i < 40 * 30; ++i)
      if (mask_[i]) p.fillRect(QRectF((i % 40) * sx, (i / 40) * sy, sx, sy), QColor(255, 60, 60, 110));
    if (face_) {  // what the face detector would report on the real robot
      p.setPen(QPen(QColor(60, 220, 120), 2));
      p.setBrush(Qt::NoBrush);
      p.drawRect(QRectF((fx_ - fh_) * width() / 160.0, (fy_ - fh_) * height() / 120.0, 2 * fh_ * width() / 160.0,
                        2 * fh_ * height() / 120.0));
    }
  }
  p.restore();
  if (!on_) {
    p.fillRect(rect(), QColor(0, 0, 0, 190));
    p.setPen(Qt::white);
    p.drawText(rect(), Qt::AlignCenter, QString::fromUtf8("دوربین خاموش است (صرفه‌جویی انرژی)"));
    return;
  }
  p.setPen(QColor(255, 255, 255, 230));
  p.drawText(6, 16, QString::fromUtf8("پیش‌نمایش دوربین (مثل آینه)"));
  p.drawText(6, 32, QString::fromUtf8("آدم را با ماوس بکش"));
}

void CameraView::mousePressEvent(QMouseEvent* e) { mouseMoveEvent(e); }

void CameraView::mouseMoveEvent(QMouseEvent* e) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  const QPointF pos = e->position();
#else
  const QPointF pos = e->localPos();
#endif
  emit personDragged(static_cast<float>((1.0 - pos.x() / width()) * 160.0), static_cast<float>(pos.y() / height() * 120.0));
}
