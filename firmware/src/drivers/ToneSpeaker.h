// =============================================================================
// ToneSpeaker.h — صدای ربات: PWM روی GPIO38 → ماسفت IRLZ44N → بلندگو (بدون آمپلی)
//
// حالت «نرم» (پیش‌فرض):
//   • PWM با فرکانس ثابت و فراصوت (~۳۹ kHz) که هیچ‌وقت عوض نمی‌شود (پس «تق» ندارد)
//   • یک تایمر سخت‌افزاری ۱۶ هزار بار در ثانیه پهنای پالس را از روی نمونه‌های صدا
//     تنظیم می‌کند؛ نمونه‌ها را همان SoundPlayer هسته می‌سازد (همان صدای شبیه‌ساز)
//   • خود بلندگو فرکانس فراصوت را صاف می‌کند و فقط صدای اصلی شنیده می‌شود
//   • شروع و پایان هر صدا آرام (۱۰ میلی‌ثانیه) تا «پاپ» نکند
// (سیم‌کشی قدیمی با آمپلی PAM8403، fw::kSpeakerAmp = true): خروجی بین صداها روی وسط (۵۰٪) می‌ماند و فقط صبح و شب
// در ۳۰۰ میلی‌ثانیه آرام به آن‌جا می‌رود و برمی‌گردد — آن‌قدر آرام که شنیده نمی‌شود.
// آپدیت ۱۲: اگر پایه‌ی SHDN آمپلی وصل است (PIN_AMP_SHDN)، آمپلی بین صداها کاملاً خاموش
// است: ۴۰ میلی‌ثانیه قبل از هر صدا روشن و ۰٫۶ ثانیه بعد از آخرین صدا خاموش می‌شود.
// حالت «کلاسیک» همان موج مربعی قدیمی است (SOUND=CLASSIC).
// =============================================================================
#pragma once
#include <driver/gptimer.h>

#include <atomic>
#include <cstdint>

#include "audio/SoundLibrary.h"
#include "audio/SoundPlayer.h"

namespace drv {

class ToneSpeaker {
 public:
  bool begin(int pin, int shdnPin = -1);
  // Plays a whole sound; returns early when shouldStop() says a newer sound is waiting.
  void play(const robot::SoundRequest& req, bool (*shouldStop)());
  void silence();
  bool ok() const { return pin_ >= 0; }
  // Amplifier only: true = glide down to 0 (night, before light sleep), false = glide up to
  // the resting middle level. Blocks for ~300 ms when it moves; nothing happens otherwise.
  void rest(bool down);
  bool resting() const { return !atMid_; }

  // Amplifier power (SHDN). ampOff() is called by the audio task after kAmpOffAfterMs of silence
  // and before the night; harmless when SHDN isn't wired.
  void ampOn();
  void ampOff();
  bool ampIsOn() const { return ampOn_; }
  bool hasShutdown() const { return shdn_ >= 0; }
  uint32_t lastSoundEndMs() const { return lastEnd_; }

  // Loudest sound as a share of the full swing (serial LOUD=, until reset).
  void setSwing(float s) { swing_ = s < 0.02f ? 0.02f : (s > 1.0f ? 1.0f : s); }
  float swing() const { return swing_; }

  void setClassic(bool on) { classic_ = on && !amp_; }  // the square wave would pop through an amplifier
  bool classic() const { return classic_; }
  uint32_t underruns() const { return underruns_; }

 private:
  static constexpr uint32_t kRingSize = 1024;  // 64 ms of samples (power of two)
  static constexpr uint32_t kMask = kRingSize - 1;

  void playSmooth(const robot::SoundRequest& req, bool (*shouldStop)());
  void playClassic(const robot::SoundRequest& req, bool (*shouldStop)());
  void playAmp(robot::SoundPlayer& player, bool (*shouldStop)());
  void push(uint16_t duty);
  void waitDrained();
  void writeDuty(uint32_t duty);  // from a task, when the timer is stopped
  static bool onAlarm(gptimer_handle_t, const gptimer_alarm_event_data_t*, void* ctx);

  int pin_ = -1;
  int shdn_ = -1;
  bool ampOn_ = true;
  uint32_t lastEnd_ = 0;
  int channel_ = -1;
  uint32_t maxDuty_ = 0;
  uint8_t bits_ = 0;
  gptimer_handle_t timer_ = nullptr;
  bool classic_ = false;
  bool amp_ = false;
  bool atMid_ = false;  // amplifier: output resting at 50 % duty
  float swing_ = 0.95f;

  uint16_t ring_[kRingSize];
  volatile uint32_t rd_ = 0;
  volatile uint32_t wr_ = 0;
  volatile uint32_t underruns_ = 0;
};

}  // namespace drv
