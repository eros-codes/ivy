// =============================================================================
// IntroAnimation.h — انیمیشن «تولد» ربات (Hello World)
//
// اولین روشن شدن (حافظه‌ی خالی)، یا با فرمان HELLO / دکمه‌ی شبیه‌ساز:
//   ۱) مکان‌نمای ترمینال چشمک می‌زند و «hello, world» تایپ می‌شود
//   ۲) نوشته در یک نقطه جمع می‌شود → نقطه مثل قلب می‌تپد (لرزش موتور با هر تپش)
//   ۳) انفجار نور: موج دایره‌ای + جرقه‌ها → دو خط (چشم‌های بسته)
//   ۴) خواب‌آلود باز می‌شوند، پلک می‌زند… ناگهان چشم‌ها گرد می‌شوند «!»
//   ۵) کنجکاو به چپ و راست دنیا نگاه می‌کند، بعد به تو، دو پلک
//   ۶) شادی: چشم‌های ^^، بالا و پایین پریدن، قلب‌ها و ستاره‌ها → آرام به حالت عادی
// همه‌اش پارامتری روی همان بافر 128x64 (حدود ۱۱ ثانیه؛ مناسب استوری).
// =============================================================================
#pragma once
#include <cstdint>

#include "display/FrameBuffer.h"

namespace robot {

// Moments where the robot should also make a sound / vibrate.
enum class IntroCue : uint8_t { Heartbeat, HeartbeatStrong, Bang, Stretch, Pop, Joy };

class IntroAnimation {
 public:
  static constexpr uint32_t kDurationMs = 10900;

  void start(uint32_t now);
  void stop() { active_ = false; }
  bool active() const { return active_; }
  // Cues that became due since the last call; ends the animation after kDurationMs.
  int poll(uint32_t now, IntroCue* out, int maxOut);
  void render(uint32_t now, FrameBuffer& fb) const;

 private:
  uint32_t start_ = 0;
  uint32_t lastT_ = 0;
  bool active_ = false;
};

}  // namespace robot
