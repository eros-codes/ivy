// =============================================================================
// VictoryShow.h — جشن «بردیم!» (آپدیت 52.3)
//
// «Hey Ivy, we won» (یا we did it / you won / i won) → یک نمایش ۲۳ ثانیه‌ای:
//   ۱) نفسش بند می‌آید: چشم‌های گرد و دهان «o»            0.0 – 1.2 s
//   ۲) «WE WON?!» می‌لرزد (باورش نمی‌شود)                  1.2 – 2.6 s
//   ۳) دو موشک بالا می‌روند و آتش‌بازی می‌ترکد، چشم‌ها دنبالشان   2.6 – 4.4 s
//   ۴) فن‌فار (آهنگ ساخت خودمان) و «WE WON!» با حروف بالا-پایین‌پر، آتش‌بازی در گوشه‌ها 4.4 – 11.4 s
//   ۵) «IEEE» درشت، حرف‌به‌حرف با چهار زنگ، «CONGRATS!»، کاغذرنگی و ستاره      11.4 – 17.4 s
//   ۶) صورت خیلی خوشحال (^ ^، سرخ، قلب‌ها) می‌پرد، «THANK YOU!» و «I ♥ IEEE»  17.4 – 23.0 s
// آخرش ربات تا مدتی خیلی خوشحال است. نگه داشتن سر وسط نمایش آن را تمام می‌کند.
// صدا یک تکه‌ی ۲۳ ثانیه‌ای است (SoundId::Victory) که با همین زمان‌ها ساخته شده.
// =============================================================================
#pragma once
#include <cstdint>

#include "display/FrameBuffer.h"

namespace robot {

enum class VictoryCue : uint8_t {
  Start,  // play SoundId::Victory now (and a buzz)
  Burst,  // a firework popped (a tick)
  Big,    // a big moment: "WE WON!", "IEEE", "yay" (a strong buzz)
  Calm,   // the purr (a soft buzz)
  Done,   // over: completed() says whether it ran to the end
};

// The moments (ms after the start) — the sound (SoundLibrary kVictory) is built on them.
constexpr uint32_t kVicWonAskMs = 1200;
constexpr uint32_t kVicFireworksMs = 2600;
constexpr uint32_t kVicFanfareMs = 4400;
constexpr uint32_t kVicIeeeMs = 11400;
constexpr uint32_t kVicCongratsMs = 13800;
constexpr uint32_t kVicYayMs = 15600;
constexpr uint32_t kVicHappyMs = 17400;
constexpr uint32_t kVicPurrMs = 18200;
constexpr uint32_t kVicThanksMs = 19600;
constexpr uint32_t kVicLoveMs = 21300;
constexpr uint32_t kVicEndMs = 23000;

class VictoryShow {
 public:
  void start(uint32_t now);
  void skip(uint32_t now);  // ends it now (a Done cue follows)
  bool active() const { return active_; }
  bool completed() const { return completed_; }
  int poll(uint32_t now, VictoryCue* out, int maxOut);
  void render(uint32_t now, FrameBuffer& fb) const;

 private:
  bool active_ = false;
  bool completed_ = false;
  uint32_t start_ = 0;
  uint32_t endAt_ = 0;  // skipped: ends here
  uint32_t lastPoll_ = 0;
  bool polled_ = false;
};

}  // namespace robot
