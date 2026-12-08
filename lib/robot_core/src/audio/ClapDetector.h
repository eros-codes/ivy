// =============================================================================
// ClapDetector.h — دو بار دست زدن پشت سر هم (آپدیت ۴۴)
//
// بعد از «Hey Ivy»، به‌جای یک فرمان می‌شود دو بار دست زد: ربات آهنگ را پخش می‌کند.
// یک دست زدن این شکلی است: صدا در ۱۰ میلی‌ثانیه ناگهان خیلی بلند می‌شود (خیلی بلندتر
// از صدای اتاق) و در کمتر از ۸۰ میلی‌ثانیه دوباره می‌خوابد. حرف زدن و آهنگ این‌طور
// نیستند: آرام‌تر بالا می‌روند و بلند می‌مانند. دو دست زدن با فاصله‌ی ۰٫۱۵ تا ۰٫۹ ثانیه
// = «دو بار دست».
//
// آپدیت ۴۶: حرف زدن با دست زدن قاطی می‌شد («dance»، «start coding» = آهنگ). حالا یک دست زدن
// باید (۱) پر از فرکانس بالا باشد (صدای «تق»، نه صدای واکه)، (۲) اوجش همان اول باشد، و
// (۳) بعد از دست دوم ۰٫۴ ثانیه سکوت بیاید (حرف ادامه پیدا می‌کند، سه دست = نه).
// آپدیت ۴۷: دست زدن واقعی دیگر تشخیص داده نمی‌شد. خوابیدن صدا دوباره تا ۸۰ میلی‌ثانیه مجاز است
// (پژواک اتاق)، و حرف زدن را خود این کلاس تشخیص می‌دهد (صدای بلندِ کم‌فرکانس = واکه) به‌جای
// VAD (که بعد از «Hey Ivy» تا یک ثانیه «حرف» می‌ماند و همه‌ی دست‌ها را رد می‌کرد).
//
// 16 kHz mono PCM (the speech samples of the voice task). Frames of 5 ms.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

namespace robot {

class ClapDetector {
 public:
  // Forget everything (the robot's own sound, or not listening): starts over.
  void reset();
  // Feed samples; true once, right when the quiet after the second clap of a pair is heard.
  bool push(const int16_t* s, size_t n);
  bool pushSample(int16_t s);
  uint32_t claps() const { return claps_; }    // single claps heard since reset (for tests / VOICE)
  bool speechHeard() const { return voiced_ >= kMaxVoicedFrames; }  // update 47: talking since reset → no pair

  // Update 47: the last loud onset, for tuning (CAL=1 prints it): why it was / wasn't a clap.
  enum class Verdict : uint8_t { Clap, NotSharp, Swelled, TooLong, Pair, Cancelled, Speech };
  struct Candidate {
    float peakDb = 0, roomDb = 0, hf = 0;
    uint32_t frames = 0;
    Verdict verdict = Verdict::Clap;
  };
  uint32_t candidates() const { return candidates_; }  // grows with every verdict
  const Candidate& last() const { return last_; }
  static const char* verdictName(Verdict v);
  // Update 51: the automatic gain of the voice input (dB, <= 0); kMinDb follows it.
  void setInputGainDb(float db) { gainDb_ = db > 0.0f ? 0.0f : db; }

  static constexpr uint32_t kRate = 16000;
  static constexpr uint32_t kFrame = 80;       // 5 ms
  static constexpr float kMinDb = -48.0f;      // a clap is at least this loud (frame RMS, dBFS)
  static constexpr float kAboveRoomDb = 15.0f; // ...and this much louder than the room
  static constexpr float kJumpDb = 12.0f;      // ...reached within 10 ms (two frames)
  static constexpr float kDecayDb = 10.0f;     // then down by this much from its peak...
  static constexpr uint32_t kMaxFrames = 16;   // ...within 80 ms (the room's echo), or it was no clap
  static constexpr uint32_t kPeakFrames = 3;   // its loudest moment within the first 15 ms (update 46)
  static constexpr float kMinHf = 0.15f;       // high-frequency share at the onset: a crack, not a vowel (≈ above 1 kHz)
  static constexpr float kVoicedHf = 0.08f;    // a loud frame below this share: a vowel (update 47)
  static constexpr uint32_t kMaxVoicedFrames = 24;  // 120 ms of vowels since its name: it's talking, no claps
  static constexpr uint32_t kConfirmMs = 400;  // quiet after the second clap, or it was speech / more claps
  static constexpr uint32_t kMinGapMs = 150;   // between the two claps (onset to onset)
  static constexpr uint32_t kMaxGapMs = 900;

 private:
  bool frame(float db, float hf);
  void verdict(Verdict v, uint32_t frames);

  enum class State : uint8_t { Idle, InBurst, WaitQuiet };
  State state_ = State::Idle;
  double sumSq_ = 0.0;
  double sumDiff_ = 0.0;      // energy of the sample-to-sample change (high frequencies)
  int16_t prevS_ = 0;
  uint32_t inFrame_ = 0;
  uint32_t frames_ = 0;       // frames since reset (time base)
  uint32_t warm_ = 0;         // frames seen: the room's level settles in the first ones
  float room_ = -90.0f;       // the room's level (slow average when nothing happens)
  float prev1_ = -120.0f, prev2_ = -120.0f;
  float peak_ = -120.0f;
  float onsetHf_ = 0.0f;
  uint32_t burstFrames_ = 0;
  uint32_t onsetFrame_ = 0;
  uint32_t firstClap_ = 0;    // onset frame of a lone clap waiting for its partner
  bool haveFirst_ = false;
  float gainDb_ = 0.0f;
  bool pending_ = false;      // a pair heard, waiting for the quiet after it
  uint32_t confirmUntil_ = 0;
  uint32_t pendingVoiced_ = 0;
  uint32_t voiced_ = 0;       // loud vowel-like frames since reset
  uint32_t claps_ = 0;
  uint32_t candidates_ = 0;
  Candidate last_;
};

}  // namespace robot
