#include "drivers/CameraInput.h"

#include <Arduino.h>
#include <esp_camera.h>

#include "config/Pins.h"

namespace drv {

bool CameraInput::start() {
  if (running_) return true;
  camera_config_t c = {};
  c.pin_pwdn = CAM_PIN_PWDN;
  c.pin_reset = CAM_PIN_RESET;
  c.pin_xclk = CAM_PIN_XCLK;
  c.pin_sccb_sda = CAM_PIN_SIOD;
  c.pin_sccb_scl = CAM_PIN_SIOC;
  c.pin_d7 = CAM_PIN_D7;
  c.pin_d6 = CAM_PIN_D6;
  c.pin_d5 = CAM_PIN_D5;
  c.pin_d4 = CAM_PIN_D4;
  c.pin_d3 = CAM_PIN_D3;
  c.pin_d2 = CAM_PIN_D2;
  c.pin_d1 = CAM_PIN_D1;
  c.pin_d0 = CAM_PIN_D0;
  c.pin_vsync = CAM_PIN_VSYNC;
  c.pin_href = CAM_PIN_HREF;
  c.pin_pclk = CAM_PIN_PCLK;
  c.xclk_freq_hz = xclkMhz_ * 1000000;  // update 48: CAMCLK=10/20
  c.ledc_timer = LEDC_TIMER_3;      // keep clear of the motor PWM (timer 0)
  c.ledc_channel = LEDC_CHANNEL_7;
  c.pixel_format = PIXFORMAT_RGB565;  // colour for the face detector
  c.frame_size = FRAMESIZE_QVGA;      // 320x240; motion uses a 160x120 grey copy
  c.jpeg_quality = 12;
  c.fb_count = 2;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;
  c.sccb_i2c_port = 1;              // Wire (sensors) uses port 0
  const esp_err_t err = esp_camera_init(&c);
  lastErr_ = static_cast<int>(err);
  if (err != ESP_OK) return false;  // (esp_camera_init cleans up after itself)
  running_ = true;
  sensor_t* s = esp_camera_sensor_get();
  pid_ = s ? static_cast<int>(s->id.PID) : 0;
  setOrientation(vflip_, hmirror_);
  setAeLevel(aeLevel_);
  return true;
}

const char* CameraInput::sensorName() const {
  switch (pid_) {
    case OV2640_PID: return "OV2640";
    case OV3660_PID: return "OV3660";
    case OV5640_PID: return "OV5640";
    case OV7725_PID: return "OV7725";
    case OV7670_PID: return "OV7670";
    case GC2145_PID: return "GC2145";
    case GC032A_PID: return "GC032A";
    case GC0308_PID: return "GC0308";
    case BF3005_PID: return "BF3005";
    default: return pid_ ? "unknown" : "none";
  }
}

void CameraInput::setOrientation(bool vflip, bool hmirror) {
  vflip_ = vflip;
  hmirror_ = hmirror;
  if (!running_) return;
  sensor_t* s = esp_camera_sensor_get();
  if (!s) return;
  if (s->set_vflip) s->set_vflip(s, vflip ? 1 : 0);
  if (s->set_hmirror) s->set_hmirror(s, hmirror ? 1 : 0);
}

void CameraInput::setAeLevel(int level) {
  aeLevel_ = level < -2 ? -2 : (level > 2 ? 2 : level);
  if (!running_) return;
  sensor_t* s = esp_camera_sensor_get();
  if (s && s->set_ae_level) s->set_ae_level(s, aeLevel_);
}

void CameraInput::stop() {
  if (!running_) return;
  // No standby before stopping: some OV2640 modules never come back from it (their id can't be
  // read until the power is switched off), and HW-679 has no reset pin for the sensor.
  esp_camera_deinit();
  running_ = false;
}

const uint8_t* CameraInput::grab() {
  if (!running_) return nullptr;
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) return nullptr;
  if (fb->width != 320 || fb->height != 240 || fb->len < 320 * 240 * 2) {
    esp_camera_fb_return(fb);
    return nullptr;
  }
  fb_ = fb;
  w_ = fb->width;
  h_ = fb->height;
  return fb->buf;
}

void CameraInput::toGray160(const uint8_t* px, int width, int height, uint8_t* out, bool le, int rotate) {
  if (width != 320 || height != 240) return;
  auto luma = [&](int x, int y) {
    const uint8_t* p = px + (y * width + x) * 2;
    const uint16_t v = le ? static_cast<uint16_t>((p[1] << 8) | p[0]) : static_cast<uint16_t>((p[0] << 8) | p[1]);
    const int r = (v >> 11) & 0x1F, g = (v >> 5) & 0x3F, b = v & 0x1F;
    return (r * 8 * 77 + g * 4 * 150 + b * 8 * 29) >> 8;  // ≈ 0.30R + 0.59G + 0.11B
  };
  if (rotate == 90 || rotate == -90) {
    // Turned, the picture is 240x320; its middle 240x180 becomes the 160x120 one.
    constexpr int kTop = (320 - 180) / 2;
    auto turned = [&](int u, int v) { return rotate == 90 ? luma(v, 239 - u) : luma(319 - v, u); };
    for (int y = 0; y < 120; ++y)
      for (int x = 0; x < 160; ++x) {
        const int u = x * 3 / 2, v = kTop + y * 3 / 2;
        const int sum = turned(u, v) + turned(u + 1, v) + turned(u, v + 1) + turned(u + 1, v + 1);
        out[y * 160 + x] = static_cast<uint8_t>(sum >> 2);
      }
    return;
  }
  for (int y = 0; y < 120; ++y)
    for (int x = 0; x < 160; ++x) {
      const int sum = luma(2 * x, 2 * y) + luma(2 * x + 1, 2 * y) + luma(2 * x, 2 * y + 1) + luma(2 * x + 1, 2 * y + 1);
      out[y * 160 + x] = static_cast<uint8_t>(sum >> 2);
    }
}

void CameraInput::turnRgb565(const uint8_t* px, int width, int height, uint8_t* out, int rotate) {
  if (width != 320 || height != 240) return;
  constexpr int kTop = (320 - 180) / 2;
  for (int y = 0; y < 180; ++y) {
    const int v = kTop + y;
    for (int u = 0; u < 240; ++u) {
      const int sx = rotate == 90 ? v : 319 - v;
      const int sy = rotate == 90 ? 239 - u : u;
      const uint8_t* p = px + (sy * width + sx) * 2;
      uint8_t* q = out + (y * 240 + u) * 2;
      q[0] = p[0];
      q[1] = p[1];
    }
  }
}

void CameraInput::toGray320(const uint8_t* px, int width, int height, uint8_t* out, bool le, int rotate) {
  if (width != 320 || height != 240) return;
  auto luma = [&](int x, int y) {
    const uint8_t* p = px + (y * width + x) * 2;
    const uint16_t v = le ? static_cast<uint16_t>((p[1] << 8) | p[0]) : static_cast<uint16_t>((p[0] << 8) | p[1]);
    const int r = (v >> 11) & 0x1F, g = (v >> 5) & 0x3F, b = v & 0x1F;
    return (r * 8 * 77 + g * 4 * 150 + b * 8 * 29) >> 8;
  };
  if (rotate == 90 || rotate == -90) {  // the same middle 240x180 of the turned picture as toGray160
    constexpr int kTop = (320 - 180) / 2;
    for (int y = 0; y < 240; ++y)
      for (int x = 0; x < 320; ++x) {
        const int u = x * 3 / 4, v = kTop + y * 3 / 4;
        out[y * 320 + x] = static_cast<uint8_t>(rotate == 90 ? luma(v, 239 - u) : luma(319 - v, u));
      }
    return;
  }
  for (int y = 0; y < 240; ++y)
    for (int x = 0; x < 320; ++x) out[y * 320 + x] = static_cast<uint8_t>(luma(x, y));
}

void CameraInput::release() {
  if (fb_) esp_camera_fb_return(static_cast<camera_fb_t*>(fb_));
  fb_ = nullptr;
}

}  // namespace drv
