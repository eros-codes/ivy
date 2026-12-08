#include "drivers/ToneSpeaker.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <hal/ledc_ll.h>

#include <cmath>

#include "audio/SoundPlayer.h"
#include "config/FirmwareConfig.h"

namespace drv {

namespace {
constexpr uint8_t kChannel = 2;  // its own LEDC channel (motor: 0, camera clock: timer 3 / channel 7)

// Duty register write that is safe inside the interrupt (only plain register stores).
inline void IRAM_ATTR setDutyRegs(int channel, uint32_t duty) {
  ledc_dev_t* hw = LEDC_LL_GET_HW();
  const ledc_channel_t ch = static_cast<ledc_channel_t>(channel);
  ledc_ll_set_duty_int_part(hw, LEDC_LOW_SPEED_MODE, ch, duty);
  ledc_ll_set_duty_direction(hw, LEDC_LOW_SPEED_MODE, ch, LEDC_DUTY_DIR_INCREASE);
  ledc_ll_set_duty_num(hw, LEDC_LOW_SPEED_MODE, ch, 1);
  ledc_ll_set_duty_cycle(hw, LEDC_LOW_SPEED_MODE, ch, 1);
  ledc_ll_set_duty_scale(hw, LEDC_LOW_SPEED_MODE, ch, 0);
  ledc_ll_set_sig_out_en(hw, LEDC_LOW_SPEED_MODE, ch, true);
  ledc_ll_set_duty_start(hw, LEDC_LOW_SPEED_MODE, ch);
  ledc_ll_ls_channel_update(hw, LEDC_LOW_SPEED_MODE, ch);
}
}  // namespace

bool ToneSpeaker::begin(int pin, int shdnPin) {
  shdn_ = shdnPin;
  if (shdn_ >= 0) {  // amplifier off right away (it was on, with a hiss, while the chip booted)
    pinMode(shdn_, OUTPUT);
    digitalWrite(shdn_, LOW);
    gpio_hold_en(static_cast<gpio_num_t>(shdn_));  // stays off through light sleep too
    ampOn_ = false;
  }
  pin_ = pin;
  amp_ = fw::kSpeakerAmp;
  swing_ = fw::kSpeakerSwing;
  atMid_ = false;
  if (pin_ < 0) return false;
  // Carrier ~39 kHz: above hearing, slow enough for the transistor. If the LEDC clock can't
  // give that resolution, take a little less resolution rather than no sound at all.
  bits_ = 0;
  for (uint8_t b = fw::kSpeakerPwmBits; b >= 7 && bits_ == 0; --b)
    if (ledcAttachChannel(static_cast<uint8_t>(pin_), fw::kSpeakerCarrierHz, b, kChannel)) bits_ = b;
  if (bits_ == 0) {
    pin_ = -1;
    return false;
  }
  channel_ = kChannel;
  maxDuty_ = (1u << bits_) - 1;
  ledcWrite(static_cast<uint8_t>(pin_), 0);
  gpio_hold_dis(static_cast<gpio_num_t>(pin_));  // held LOW through a battery deep sleep (update 36)

  gptimer_config_t tc = {};
  tc.clk_src = GPTIMER_CLK_SRC_DEFAULT;
  tc.direction = GPTIMER_COUNT_UP;
  tc.resolution_hz = 4000000;  // 0.25 µs → 16 kHz = exactly 250 ticks
  gptimer_event_callbacks_t cbs = {};
  cbs.on_alarm = &ToneSpeaker::onAlarm;
  gptimer_alarm_config_t ac = {};
  ac.alarm_count = tc.resolution_hz / fw::kSpeakerSampleRate;
  ac.reload_count = 0;
  ac.flags.auto_reload_on_alarm = true;
  if (gptimer_new_timer(&tc, &timer_) != ESP_OK || gptimer_register_event_callbacks(timer_, &cbs, this) != ESP_OK ||
      gptimer_set_alarm_action(timer_, &ac) != ESP_OK || gptimer_enable(timer_) != ESP_OK) {
    timer_ = nullptr;
    if (amp_) {  // the amplifier needs the smooth mode
      pin_ = -1;
      return false;
    }
    classic_ = true;  // no free hardware timer: the old square-wave sound still works
  }
  return true;
}

void ToneSpeaker::ampOn() {
  if (shdn_ < 0 || ampOn_) return;
  gpio_hold_dis(static_cast<gpio_num_t>(shdn_));
  digitalWrite(shdn_, HIGH);
  ampOn_ = true;
  vTaskDelay(pdMS_TO_TICKS(fw::kAmpWakeMs));
}

void ToneSpeaker::ampOff() {
  if (shdn_ < 0 || !ampOn_) return;
  digitalWrite(shdn_, LOW);
  gpio_hold_en(static_cast<gpio_num_t>(shdn_));
  ampOn_ = false;
}

void ToneSpeaker::silence() {
  if (pin_ < 0) return;
  if (amp_) rest(true);
  else ledcWrite(static_cast<uint8_t>(pin_), 0);
}

// Amplifier: the filter's output follows the average duty. Changing it slowly (a raised
// cosine over 300 ms, nothing above a few Hz) moves the amplifier's input without a click.
void ToneSpeaker::rest(bool down) {
  if (pin_ < 0 || !amp_ || down == !atMid_) return;
  const float mid = maxDuty_ * 0.5f;
  if (shdn_ >= 0 && !ampOn_) {  // the amplifier is off: nobody hears the step
    writeDuty(down ? 0 : static_cast<uint32_t>(mid + 0.5f));
    atMid_ = !down;
    return;
  }
  const uint32_t steps = fw::kSpeakerIdleRampMs / 2;
  for (uint32_t i = 1; i <= steps; ++i) {
    const float u = 0.5f * (1.0f - std::cos(3.14159265f * i / steps));  // 0 → 1
    const float d = down ? mid * (1.0f - u) : mid * u;
    writeDuty(static_cast<uint32_t>(d + 0.5f));
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  atMid_ = !down;
}

void ToneSpeaker::writeDuty(uint32_t duty) {
  if (pin_ >= 0) ledcWrite(static_cast<uint8_t>(pin_), duty);
}

void ToneSpeaker::play(const robot::SoundRequest& req, bool (*shouldStop)()) {
  if (pin_ < 0) return;
  if (classic_ || !timer_) playClassic(req, shouldStop);
  else playSmooth(req, shouldStop);
}

// ------------------------------------------------------------------ smooth --
bool IRAM_ATTR ToneSpeaker::onAlarm(gptimer_handle_t, const gptimer_alarm_event_data_t*, void* ctx) {
  ToneSpeaker* s = static_cast<ToneSpeaker*>(ctx);
  const uint32_t r = s->rd_;
  if (r != s->wr_) {
    setDutyRegs(s->channel_, s->ring_[r & kMask]);
    s->rd_ = r + 1;
  } else {
    s->underruns_ = s->underruns_ + 1;  // nothing ready: keep the last value (no click)
  }
  return false;
}

void ToneSpeaker::push(uint16_t duty) {
  while (wr_ - rd_ >= kRingSize) vTaskDelay(1);  // ring full: let the timer play some
  ring_[wr_ & kMask] = duty;
  wr_ = wr_ + 1;
}

void ToneSpeaker::waitDrained() {
  for (int i = 0; i < 200 && rd_ != wr_; ++i) vTaskDelay(1);
}

void ToneSpeaker::playSmooth(const robot::SoundRequest& req, bool (*shouldStop)()) {
  robot::SoundPlayer player(fw::kSpeakerSampleRate);
  player.start(req.id, req.pitch, req.volume);
  if (!player.playing()) return;
  if (amp_) {
    playAmp(player, shouldStop);
    return;
  }

  // The speaker hangs between +5 V and the transistor: the middle of the swing is 50 % duty.
  // Fading that middle in and out keeps the start and end of every sound soft (no pop).
  const float mid = maxDuty_ * 0.5f;
  // SoundPlayer peaks at ±0.6 of full scale: map that to (almost) the whole duty range.
  const float scale = mid * swing_ / (0.6f * 32768.0f);
  const uint32_t ramp = fw::kSpeakerSampleRate * fw::kSpeakerMidRampMs / 1000u;

  rd_ = 0;
  wr_ = 0;
  underruns_ = 0;
  writeDuty(0);
  gptimer_set_raw_count(timer_, 0);
  gptimer_start(timer_);

  auto toDuty = [&](float v) -> uint16_t {
    if (v < 0.0f) v = 0.0f;
    if (v > static_cast<float>(maxDuty_)) v = static_cast<float>(maxDuty_);
    return static_cast<uint16_t>(v + 0.5f);
  };
  for (uint32_t i = 0; i < ramp; ++i)  // fade the middle in
    push(toDuty(mid * 0.5f * (1.0f - std::cos(3.14159265f * i / ramp))));

  int16_t chunk[64];
  bool stopped = false;
  while (player.playing()) {
    if (shouldStop && shouldStop()) {
      stopped = true;
      break;
    }
    player.render(chunk, 64);
    for (int16_t s : chunk) push(toDuty(mid + s * scale));
  }
  // fade the middle out (from wherever the wave is — quicker if a newer sound waits)
  const uint32_t out = stopped ? ramp / 2 : ramp;
  for (uint32_t i = 0; i < out; ++i) push(toDuty(mid * 0.5f * (1.0f + std::cos(3.14159265f * i / out))));
  push(0);
  waitDrained();
  gptimer_stop(timer_);
  writeDuty(0);
}

// ------------------------------------------------------- amplifier (PAM8403) --
// The output rests at the middle; only the sound itself fades in and out (10 ms), so the
// amplifier's input never jumps. It stays at the middle afterwards.
void ToneSpeaker::playAmp(robot::SoundPlayer& player, bool (*shouldStop)()) {
  rest(false);  // after the night: up to the middle first (instant while the amplifier is off)
  ampOn();      // then wake the amplifier (its input is already steady: no pop)
  const float mid = maxDuty_ * 0.5f;
  const float scale = mid * swing_ / (0.6f * 32768.0f);
  const uint32_t ramp = fw::kSpeakerSampleRate * fw::kSpeakerRampMs / 1000u;
  const uint16_t midDuty = static_cast<uint16_t>(mid + 0.5f);

  rd_ = 0;
  wr_ = 0;
  underruns_ = 0;
  writeDuty(midDuty);
  gptimer_set_raw_count(timer_, 0);
  gptimer_start(timer_);

  auto toDuty = [&](float v) -> uint16_t {
    if (v < 0.0f) v = 0.0f;
    if (v > static_cast<float>(maxDuty_)) v = static_cast<float>(maxDuty_);
    return static_cast<uint16_t>(v + 0.5f);
  };
  int16_t chunk[64];
  uint32_t i = 0;
  bool stopped = false;
  float last = 0.0f;  // the last sample (scaled), for the fade-out
  while (player.playing()) {
    if (shouldStop && shouldStop()) {
      stopped = true;
      break;
    }
    player.render(chunk, 64);
    for (int16_t s : chunk) {
      const float in = i < ramp ? 0.5f * (1.0f - std::cos(3.14159265f * i / ramp)) : 1.0f;  // fade in
      ++i;
      last = s * scale * in;
      push(toDuty(mid + last));
    }
  }
  // Fade the wave out from wherever it is (quicker if a newer sound waits).
  const uint32_t out = stopped ? ramp / 2 : ramp;
  for (uint32_t k = 1; k <= out; ++k) push(toDuty(mid + last * 0.5f * (1.0f + std::cos(3.14159265f * k / out))));
  push(midDuty);
  waitDrained();
  gptimer_stop(timer_);
  writeDuty(midDuty);
  lastEnd_ = millis();
}

// ----------------------------------------------------------------- classic --
// The old square-wave sound (frequency re-set every 2 ms) — kept to compare.
void ToneSpeaker::playClassic(const robot::SoundRequest& req, bool (*shouldStop)()) {
  const robot::SoundSpec& spec = robot::soundSpec(req.id);
  const uint8_t pin = static_cast<uint8_t>(pin_);
  const uint32_t half = 1u << (bits_ - 1);  // 50 % duty = loudest square wave
  uint32_t lastFreq = 0;
  float tSec = 0.0f;
  bool done = false;
  for (uint8_t s = 0; s < spec.count && !done; ++s) {
    const robot::ToneSeg& seg = spec.segs[s];
    const uint32_t steps = seg.ms / fw::kSpeakerStepMs > 0 ? seg.ms / fw::kSpeakerStepMs : 1;
    for (uint32_t k = 0; k < steps; ++k) {
      if (shouldStop && shouldStop()) {
        done = true;
        break;
      }
      const float u = static_cast<float>(k) / steps;
      tSec += fw::kSpeakerStepMs / 1000.0f;
      float f = (seg.f0 + (seg.f1 - seg.f0) * u) * req.pitch;
      if (seg.vibDepth > 0.0f) f += std::sin(6.2831853f * seg.vibHz * tSec) * seg.vibDepth * req.pitch;
      float env = 1.0f;
      if (k < 3) env = (k + 1) / 4.0f;
      if (steps - k <= 3) env = env < (steps - k) / 4.0f ? env : (steps - k) / 4.0f;
      const float level = seg.amp * req.volume * env;
      if (seg.wave == robot::Wave::Silence || f < 40.0f || level <= 0.01f) {
        ledcWrite(pin, 0);
      } else {
        const uint32_t freq = static_cast<uint32_t>(f);
        if (freq != lastFreq) {
          ledcChangeFrequency(pin, freq, bits_);
          lastFreq = freq;
        }
        ledcWrite(pin, static_cast<uint32_t>(half * level));
      }
      vTaskDelay(pdMS_TO_TICKS(fw::kSpeakerStepMs));
    }
  }
  ledcWrite(pin, 0);
  ledcChangeFrequency(pin, fw::kSpeakerCarrierHz, bits_);  // back to the carrier
  ledcWrite(pin, 0);
}

}  // namespace drv
