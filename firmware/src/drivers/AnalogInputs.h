// =============================================================================
// AnalogInputs.h — میکروفون INMP441 (I2S) و ADS1115 (نور، باتری، لمس پشت)
//
//   - میکروفون: I2S با DMA، مستقیم ۱۶ هزار نمونه در ثانیه (همان چیزی که MusicDetector
//     می‌خواهد). خواندن و روشن/خاموش کردنش فقط از تسک «adc» (app/Tasks.cpp) انجام می‌شود.
//     آپدیت ۵۱: پیش از int16 شدن، بالاگذر و بهره‌ی خودکار (audio/MicConditioner.h).
//   - ADS1115 روی همان باس I2C: تسک کوچک «ads» هر ۱۰ میلی‌ثانیه لمس پشت (A2) را می‌خواند،
//     هر ۱۰۰ میلی‌ثانیه نور (A0) و هر نیم ثانیه باتری (A1).
// هر کدام می‌تواند وصل نباشد: پین / کانال -1، یا قطعه‌ای که جواب نمی‌دهد.
// =============================================================================
#pragma once
#include <Wire.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "audio/MicConditioner.h"
#include "config/Config.h"

namespace drv {

class AnalogBus {
 public:
  struct Config {
    int micBclk = -1, micWs = -1, micDin = -1;   // INMP441 SCK / WS / SD
    uint8_t adsAddr = 0x48;
    int adsLdr = -1, adsBattery = -1, adsBack = -1;  // ADS1115 channels 0..3, -1 = not wired
  };

  // Prints what it found. Wire must already be running. Returns true if anything works.
  bool begin(const Config& c, TwoWire& wire);

  // ---- called from the "adc" task only (it owns the microphone) ----
  void setListening(bool listening);
  // Light sleep handshake: pause() stops the microphone and the ADS polling; paused() says
  // when both have stopped. resume() starts them again. Both may be called repeatedly.
  void pause();
  void resume();
  bool paused() const { return !micRunning_ && adsPaused_.load(); }
  // Microphone samples at 16 kHz, int16. Waits up to timeoutMs for data.
  // voiceOut (update 24, may be null): the same samples, scaled for speech recognition (kVoiceShift).
  // Update 51: both go through a high-pass and the automatic gain (audio/MicConditioner.h) before
  // they are clipped to int16. holdMusic: music is being followed (its gain stays put);
  // holdVoice: a command is being heard; ownSound: the robot's own sound plays (ignored by both).
  size_t read(int16_t* out, size_t maxOut, uint32_t timeoutMs, int16_t* voiceOut = nullptr, bool holdMusic = false,
              bool holdVoice = false, bool ownSound = false);
  // Gains: sens = MIC= / VMIC= value, 0 = AUTO (app::kMicSensAuto). Called by the "adc" task.
  void setSensitivity(float musicSens, float voiceSens);
  float musicGainDb() const { return music_.gainDb(); }  // what AUTO took away (dB, <= 0)
  float voiceGainDb() const { return voice_.gainDb(); }
  robot::MicAgc& musicAgc() { return music_.agc(); }
  robot::MicAgc& voiceAgc() { return voice_.agc(); }

  // ---- any task ----
  bool hasMic() const { return micOk_; }
  bool hasAds() const { return adsOk_; }
  bool hasLight() const { return adsOk_ && cfg_.adsLdr >= 0; }
  bool hasBackTouch() const { return adsOk_ && cfg_.adsBack >= 0; }
  bool hasBattery() const { return battery_.load() > 0.0f; }  // a real battery on the divider right now
  float lightLevel() const { return light_.load(); }           // 0 = dark … 1 = bright
  float batteryVolts() const { return battery_.load(); }       // 0 = not measured
  bool backTouched() const { return back_.load(); }
  float adsVolts(int ch) const { return (ch >= 0 && ch < 4) ? volts_[ch].load() : 0.0f; }  // CAL output

  // One battery reading at boot (deep-sleep check), before begin(). 0 = no battery.
  static float readBatteryOnce(TwoWire& wire, uint8_t addr, int channel);

 private:
  bool setupMic();
  bool micHearsSomething();
  void startMic();
  void stopMic();
  static bool adsRead(TwoWire& wire, uint8_t addr, int ch, float& volts);  // takes the I2C lock
  static void adsEntry(void* self);
  void adsLoop();

  Config cfg_;
  TwoWire* wire_ = nullptr;

  // microphone
  i2s_chan_handle_t rx_ = nullptr;
  bool micOk_ = false;
  bool micRunning_ = false;
  bool listening_ = false;
  bool pausedReq_ = false;
  int32_t raw_[256];
  float xm_[256], xv_[256];
  robot::MicConditioner music_{robot::cfg::kMicHighPassHz, static_cast<float>(robot::cfg::kMicSampleRate)};
  // Update 54.1: the voice's automatic gain turns down only for a loudness that lasts (a second and
  // more) - "Hey Ivy" said close by used to turn it down at once, and the command went unheard.
  static robot::MicAgc::Params voiceAgcParams() {
    robot::MicAgc::Params p;
    p.hotWindowMs = 1500.0f;
    p.hotShare = 0.5f;
    p.attackGapMs = 1000;
    return p;
  }
  robot::MicConditioner voice_{robot::cfg::kVoicePreHighPassHz, static_cast<float>(robot::cfg::kMicSampleRate),
                               voiceAgcParams()};

  // ADS1115
  bool adsOk_ = false;
  TaskHandle_t adsTask_ = nullptr;
  std::atomic<bool> adsPauseReq_{false};
  std::atomic<bool> adsPaused_{false};
  std::atomic<float> light_{0.5f};
  std::atomic<float> battery_{0.0f};
  std::atomic<bool> back_{false};
  std::atomic<float> volts_[4] = {};
};

}  // namespace drv
