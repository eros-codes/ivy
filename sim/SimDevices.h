// =============================================================================
// SimDevices.h — پیاده‌سازی رابط‌های سخت‌افزار (Hal.h) روی کامپیوتر
// =============================================================================
#pragma once
#include <QObject>
#include <cstdint>
#include <cstring>

#include "audio/SoundPlayer.h"
#include "hal/Hal.h"

#ifdef SIM_HAS_AUDIO
class QAudioSink;
class QIODevice;
#endif

class SimDisplay : public robot::IDisplay {
 public:
  void drawFrame(const uint8_t* buf, int bytes) override {
    std::memcpy(frame_, buf, bytes < robot::FrameBuffer::kBytes ? bytes : robot::FrameBuffer::kBytes);
  }
  void setContrast(uint8_t c) override { contrast_ = c; }
  const uint8_t* frame() const { return frame_; }
  uint8_t contrast() const { return contrast_; }
  bool pixel(int x, int y) const { return (frame_[(y >> 3) * robot::FrameBuffer::W + x] >> (y & 7)) & 1u; }

 private:
  uint8_t frame_[robot::FrameBuffer::kBytes] = {};
  uint8_t contrast_ = 0xCF;
};

class SimHaptics : public robot::IHaptics {
 public:
  void setDuty(uint8_t d) override { duty_ = d; }
  uint8_t duty() const { return duty_; }

 private:
  uint8_t duty_ = 0;
};

// Plays robot sounds through the PC speakers when Qt Multimedia is available.
class SimAudio : public QObject, public robot::IAudioOut {
  Q_OBJECT
 public:
  explicit SimAudio(QObject* parent = nullptr);
  void play(const robot::SoundRequest& req) override;
  void pump();  // call every ~10 ms
  bool available() const { return available_; }
  const char* lastSound() const { return last_; }

 private:
  robot::SoundPlayer player_{16000};
  bool available_ = false;
  const char* last_ = "-";
#ifdef SIM_HAS_AUDIO
  QAudioSink* sink_ = nullptr;
  QIODevice* io_ = nullptr;
#endif
};
