#include "drivers/AnalogInputs.h"

#include <Arduino.h>

#include "app/Console.h"
#include "app/Shared.h"
#include "config/Config.h"
#include "config/FirmwareConfig.h"

namespace drv {

namespace {
constexpr int kAdsCore = 0;
constexpr UBaseType_t kAdsPriority = 3;  // same as the "adc" task, below the IMU (4) and speaker (5)

// ADS1115: config register 0x01, conversion register 0x00.
// OS=1 (start) | MUX=AINx vs GND | PGA ±4.096 V | single-shot | 860 SPS | comparator off
uint16_t adsConfig(int ch) {
  return static_cast<uint16_t>(0x8000u | ((4u + static_cast<unsigned>(ch)) << 12) | (1u << 9) | (1u << 8) |
                               (7u << 5) | 3u);
}
constexpr float kAdsVoltsPerLsb = 4.096f / 32768.0f;

float batteryFromDivider(float v) {
  const float volts = v * fw::kBatteryDividerRatio;
  return (volts < fw::kBatteryMinPlausibleV || volts > fw::kBatteryMaxPlausibleV) ? 0.0f : volts;
}
}  // namespace

// ------------------------------------------------------------- ADS1115 ----
bool AnalogBus::adsRead(TwoWire& wire, uint8_t addr, int ch, float& volts) {
  const uint16_t c = adsConfig(ch);
  bool ok;
  {
    app::I2cLock lock;
    wire.beginTransmission(addr);
    wire.write(0x01);
    wire.write(static_cast<uint8_t>(c >> 8));
    wire.write(static_cast<uint8_t>(c & 0xFF));
    ok = wire.endTransmission() == 0;
  }
  if (!ok) {
    app::noteI2c(false);
    return false;
  }
  // One conversion at 860 SPS takes ~1.2 ms (up to ~1.3 ms: the chip's clock is ±10 %). A 2-tick
  // delay is anything between 1 and 2 ms, so a read right after it could still get the LAST
  // channel's result (update 37: the light or battery value showing up as a back-pad touch).
  // Wait, then ask the chip whether it is done (config bit 15 = 1: idle, the result is ready).
  vTaskDelay(pdMS_TO_TICKS(2));
  bool done = false;
  for (int tries = 0; tries < 4 && !done; ++tries) {
    if (tries > 0) vTaskDelay(1);
    app::I2cLock lock;
    wire.beginTransmission(addr);
    wire.write(0x01);
    if (wire.endTransmission(false) == 0 && wire.requestFrom(addr, static_cast<uint8_t>(2)) == 2) {
      const uint8_t hi = static_cast<uint8_t>(wire.read());
      wire.read();
      done = (hi & 0x80) != 0;
    }
  }
  if (!done) {
    app::noteI2c(false);
    return false;
  }
  int16_t raw = 0;
  {
    app::I2cLock lock;
    wire.beginTransmission(addr);
    wire.write(0x00);
    ok = wire.endTransmission(false) == 0 && wire.requestFrom(addr, static_cast<uint8_t>(2)) == 2;
    if (ok) {
      const uint8_t hi = static_cast<uint8_t>(wire.read());
      const uint8_t lo = static_cast<uint8_t>(wire.read());
      raw = static_cast<int16_t>((hi << 8) | lo);
    }
  }
  app::noteI2c(ok);
  if (!ok) return false;
  volts = raw < 0 ? 0.0f : raw * kAdsVoltsPerLsb;
  return true;
}

float AnalogBus::readBatteryOnce(TwoWire& wire, uint8_t addr, int channel) {
  if (channel < 0) return 0.0f;
  float v = 0.0f;
  if (!adsRead(wire, addr, channel, v)) return 0.0f;
  return batteryFromDivider(v);
}

void AnalogBus::adsEntry(void* self) { static_cast<AnalogBus*>(self)->adsLoop(); }

void AnalogBus::adsLoop() {
  TickType_t last = xTaskGetTickCount();
  uint32_t n = 0;
  bool back = false;
  for (;;) {
    if (adsPauseReq_.load()) {
      adsPaused_ = true;
      vTaskDelay(pdMS_TO_TICKS(2));
      last = xTaskGetTickCount();
      continue;
    }
    adsPaused_ = false;
    vTaskDelayUntil(&last, pdMS_TO_TICKS(fw::kAdsPollMs));
    ++n;
    float v;
    if (cfg_.adsBack >= 0 && adsRead(*wire_, cfg_.adsAddr, cfg_.adsBack, v)) {
      volts_[cfg_.adsBack] = v;
      if (!back && v > fw::kBackTouchOnV) back = true;
      else if (back && v < fw::kBackTouchOffV) back = false;
      back_ = back;
    }
    if (cfg_.adsLdr >= 0 && n % fw::kAdsLightEvery == 0 && adsRead(*wire_, cfg_.adsAddr, cfg_.adsLdr, v)) {
      volts_[cfg_.adsLdr] = v;
      float level = v / fw::kAdsVdd;
      light_ = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    }
    if (cfg_.adsBattery >= 0 && n % fw::kAdsBatteryEvery == 1 &&
        adsRead(*wire_, cfg_.adsAddr, cfg_.adsBattery, v)) {
      volts_[cfg_.adsBattery] = v;
      battery_ = batteryFromDivider(v);
    }
  }
}

// ----------------------------------------------------------- microphone ----
bool AnalogBus::setupMic() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6;
  cc.dma_frame_num = 256;  // 6 × 16 ms of audio in DMA
  if (i2s_new_channel(&cc, nullptr, &rx_) != ESP_OK) {
    rx_ = nullptr;
    return false;
  }
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(fw::kMicRate);
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
  sc.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;  // INMP441 L/R → GND = left channel
  sc.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  sc.gpio_cfg.bclk = static_cast<gpio_num_t>(cfg_.micBclk);
  sc.gpio_cfg.ws = static_cast<gpio_num_t>(cfg_.micWs);
  sc.gpio_cfg.dout = I2S_GPIO_UNUSED;
  sc.gpio_cfg.din = static_cast<gpio_num_t>(cfg_.micDin);
  sc.gpio_cfg.invert_flags.mclk_inv = false;
  sc.gpio_cfg.invert_flags.bclk_inv = false;
  sc.gpio_cfg.invert_flags.ws_inv = false;
  if (i2s_channel_init_std_mode(rx_, &sc) != ESP_OK) {
    i2s_del_channel(rx_);
    rx_ = nullptr;
    return false;
  }
  return true;
}

// A missing INMP441 gives nothing but zeros (or one constant value); a real one never does.
bool AnalogBus::micHearsSomething() {
  if (i2s_channel_enable(rx_) != ESP_OK) return false;
  const uint32_t t0 = millis();
  int32_t first = 0;
  bool haveFirst = false, varies = false;
  while (millis() - t0 < fw::kMicStartupMs + 150) {
    size_t bytes = 0;
    if (i2s_channel_read(rx_, raw_, sizeof(raw_), &bytes, 50) != ESP_OK) continue;
    if (millis() - t0 < fw::kMicStartupMs) continue;  // still starting up
    for (size_t i = 0; i < bytes / sizeof(int32_t); ++i) {
      if (!haveFirst) {
        first = raw_[i];
        haveFirst = true;
      } else if (raw_[i] != first) {
        varies = true;
      }
    }
  }
  i2s_channel_disable(rx_);
  return varies;
}

void AnalogBus::startMic() {
  if (!micOk_ || micRunning_) return;
  music_.reset();  // the filters start fresh (the gain AUTO found stays)
  voice_.reset();
  micRunning_ = i2s_channel_enable(rx_) == ESP_OK;
}

void AnalogBus::setSensitivity(float musicSens, float voiceSens) {
  const bool musicAuto = musicSens <= app::kMicSensAuto, voiceAuto = voiceSens <= app::kMicSensAuto;
  music_.configure(fw::kMicGain * (musicAuto ? 1.0f : musicSens), musicAuto);
  voice_.configure(fw::kVoiceGain * (voiceAuto ? 1.0f : voiceSens), voiceAuto);
}

void AnalogBus::stopMic() {
  if (!micRunning_) return;
  i2s_channel_disable(rx_);
  micRunning_ = false;
}

void AnalogBus::setListening(bool listening) {
  listening_ = listening;
  if (listening_ && !pausedReq_) startMic();
  else stopMic();
}

void AnalogBus::pause() {
  pausedReq_ = true;
  adsPauseReq_ = true;
  stopMic();
}

void AnalogBus::resume() {
  if (!pausedReq_) return;
  pausedReq_ = false;
  adsPauseReq_ = false;
  if (listening_) startMic();
}

size_t AnalogBus::read(int16_t* out, size_t maxOut, uint32_t timeoutMs, int16_t* voiceOut, bool holdMusic,
                       bool holdVoice, bool ownSound) {
  if (!micRunning_) {
    vTaskDelay(pdMS_TO_TICKS(timeoutMs));
    return 0;
  }
  size_t want = maxOut < 256 ? maxOut : 256;
  size_t bytes = 0;
  if (i2s_channel_read(rx_, raw_, want * sizeof(int32_t), &bytes, timeoutMs) != ESP_OK && bytes == 0) return 0;
  const size_t n = bytes / sizeof(int32_t);
  // 24-bit samples, left-aligned in 32 bits. Update 51: high-pass and gain BEFORE clipping to int16
  // (the old order let a car's rumble clip the input solid, and then nothing could be heard).
  for (size_t i = 0; i < n; ++i) {
    xm_[i] = static_cast<float>(raw_[i] >> fw::kMicShift);
    xv_[i] = static_cast<float>(raw_[i] >> fw::kVoiceShift);
  }
  const uint32_t now = millis();
  music_.process(xm_, out, n, now, holdMusic, ownSound);
  // speech: less gain (a voice close by must not clip); its own 150 Hz filter follows in the voice task
  if (voiceOut) voice_.process(xv_, voiceOut, n, now, holdVoice, ownSound);
  return n;
}

// --------------------------------------------------------------- begin -----
bool AnalogBus::begin(const Config& c, TwoWire& wire) {
  cfg_ = c;
  wire_ = &wire;
  setSensitivity(app::gMicSens.load(), app::gVoiceSens.load());

  // ADS1115
  {
    app::I2cLock lock;
    wire.beginTransmission(cfg_.adsAddr);
    adsOk_ = wire.endTransmission() == 0;
  }
  if (adsOk_) {
    float v;
    app::Console.printf("    ADS1115 (0x%02X) OK\n", cfg_.adsAddr);
    if (cfg_.adsLdr >= 0 && adsRead(wire, cfg_.adsAddr, cfg_.adsLdr, v)) {
      volts_[cfg_.adsLdr] = v;
      light_ = v / fw::kAdsVdd > 1.0f ? 1.0f : v / fw::kAdsVdd;
      app::Console.printf("    light    A%d  %.2f V\n", cfg_.adsLdr, v);
    }
    if (cfg_.adsBattery >= 0 && adsRead(wire, cfg_.adsAddr, cfg_.adsBattery, v)) {
      volts_[cfg_.adsBattery] = v;
      battery_ = batteryFromDivider(v);
      if (battery_.load() > 0.0f)
        app::Console.printf("    battery  A%d  %.2f V\n", cfg_.adsBattery, battery_.load());
      else
        app::Console.printf("    battery  A%d  none (%.2f V on the divider)\n", cfg_.adsBattery, v);
    }
    if (cfg_.adsBack >= 0 && adsRead(wire, cfg_.adsAddr, cfg_.adsBack, v)) {
      volts_[cfg_.adsBack] = v;
      app::Console.printf("    back pad A%d  %.2f V %s\n", cfg_.adsBack, v,
                          v > fw::kBackTouchOnV ? "(reads TOUCHED — don't touch it while starting)" : "");
    }
    xTaskCreatePinnedToCore(&AnalogBus::adsEntry, "ads", fw::kStackAds, this, kAdsPriority, &adsTask_, kAdsCore);
  } else {
    app::Console.printf("    ADS1115 (0x%02X) NOT FOUND — no light, battery or back pad\n", cfg_.adsAddr);
  }

  // INMP441
  if (cfg_.micBclk >= 0 && cfg_.micWs >= 0 && cfg_.micDin >= 0) {
    if (!setupMic()) {
      app::Console.println("    mic      I2S driver failed — microphone disabled");
    } else if (!micHearsSomething()) {
      app::Console.printf("    mic      INMP441 NOT FOUND (only zeros on SD = GPIO%d) — check its 6 wires\n",
                          cfg_.micDin);
    } else {
      micOk_ = true;
      app::Console.printf("    mic      INMP441 OK (SCK %d, WS %d, SD %d)\n", cfg_.micBclk, cfg_.micWs, cfg_.micDin);
    }
  } else {
    app::Console.println("    mic      not configured (-1)");
  }
  return micOk_ || adsOk_;
}

}  // namespace drv
