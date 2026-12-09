// OV2640 on the ESP32-S3 DVP interface: 320x240 RGB565 frames; the robot works on a 160x120 grey copy.
#pragma once
#include <cstdint>

namespace drv {

class CameraInput {
 public:
  bool start();
  void stop();
  // Update 48: why the last start() failed (esp_err_t, 0 = it didn't), which sensor answered
  // (product id, 0 = none yet), and the clock to use from the next start (10 or 20 MHz).
  int lastError() const { return lastErr_; }
  int sensorPid() const { return pid_; }
  const char* sensorName() const;
  void setXclkMhz(int mhz) { xclkMhz_ = mhz; }
  int xclkMhz() const { return xclkMhz_; }
  // Orientation of the picture (OV2640 does it in hardware). Applied now if running, else at start().
  void setOrientation(bool vflip, bool hmirror);
  // Auto-exposure target, -2 (darker) .. 2 (brighter); 0 = the sensor's default. Kept across restarts.
  void setAeLevel(int level);
  bool running() const { return running_; }
  // Grabs a colour frame and calls fn(rgb565be, width, height). Returns false on failure.
  template <typename Fn>
  bool withFrame(Fn fn);
  // 320x240 RGB565 → 160x120 grey (2x2 average) for the motion detector.
  static void toGray160(const uint8_t* rgb565, int width, int height, uint8_t* gray160x120, bool littleEndian = false,
                        int rotate = 0);  // 90 = clockwise, -90 = counter-clockwise (middle cut to 4:3)
  // Update 51: the same picture at full size, 320x240 grey (the page's camera view).
  // Update 52.1: the middle 240x180 of the turned picture (ROTATE 90 / -90), every pixel, RGB565 —
  // the same part of the picture toGray160 shows the motion detector, for the face detector.
  static void turnRgb565(const uint8_t* rgb565, int width, int height, uint8_t* out240x180, int rotate);
  static void toGray320(const uint8_t* rgb565, int width, int height, uint8_t* gray320x240, bool littleEndian = false,
                        int rotate = 0);

 private:
  const uint8_t* grab();
  int w_ = 0, h_ = 0;
  void release();
  bool running_ = false;
  bool vflip_ = false, hmirror_ = false;
  int aeLevel_ = 0;
  int lastErr_ = 0;
  int pid_ = 0;
  int xclkMhz_ = 20;
  void* fb_ = nullptr;
};

template <typename Fn>
bool CameraInput::withFrame(Fn fn) {
  const uint8_t* img = grab();
  if (!img) return false;
  fn(img, w_, h_);
  release();
  return true;
}

}  // namespace drv
