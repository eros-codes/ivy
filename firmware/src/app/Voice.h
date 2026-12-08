// =============================================================================
// Voice.h — فرمان صوتی روی خود ربات (آپدیت ۲۴): «Hey Ivy» (آپدیت ۳۹؛ قبلاً «Hi ESP») + یک فرمان انگلیسی
//
// همان میکروفونِ تشخیص آهنگ: تسک صدا هر تکه‌ی میکروفون را به هر دو می‌دهد. این‌جا
// ESP-SR (کلمه‌ی بیدارباش WakeNet + فرمان‌ها MultiNet7، بدون اینترنت) گوش می‌دهد و
// رویدادهای VoiceWake / VoiceCommand / VoiceUnheard را برای Robot می‌فرستد.
// فقط وقتی ربات بیدار است (میکروفون خاموش = چیزی نمی‌رسد). وقتی خود ربات صدا
// پخش می‌کند، گوش نمی‌دهد (صدای خودش فرمان نیست).
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

namespace app {
namespace voice {

// Loads the models and starts listening. false (and a message) when the models are missing.
bool begin();
bool ready();
// Listening for a command right now (between its name and the end of the command): the CPU
// stays at full speed meanwhile (update 40).
bool listening();
// From the microphone task: samples for speech (kVoiceShift), 16 kHz. Never blocks.
void push(const int16_t* samples, size_t n);
// Serial: VOICE (what it heard so far), VTHR=0.2 (how sure it must be).
void printStatus();
void setThreshold(float t);

}  // namespace voice
}  // namespace app
