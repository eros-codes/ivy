// =============================================================================
// BirthdayParty.h — جشن تولد (آپدیت ۳۸)
//
// روز تولد (تقویم شمسی)، اولین باری که کسی پیشش است:
//   ۱) یک کیک با ۵ شمع روشن از پایین صفحه بالا می‌آید
//   ۲) آهنگ «Happy Birthday» (حدود ۱۰ ثانیه) — بالای صفحه HAPPY BIRTHDAY، شعله‌ها می‌لرزند
//   ۳) «BLOW!»: منتظر فوت روی میکروفون؛ شمع‌ها یکی‌یکی خاموش می‌شوند و دود بلند می‌شود
//      (اگر ۴۰ ثانیه کسی فوت نکرد، خودش فوت می‌کند: «PFFF»)
//   ۴) «YAY!» با قلب و ستاره، و ربات تا آخر روز خوشحال‌تر است
// نگه داشتن سر وسط جشن آن را تمام می‌کند. هر روز تولد فقط یک بار.
// =============================================================================
#pragma once
#include <cstdint>

#include "display/FrameBuffer.h"

namespace robot {

enum class PartyCue : uint8_t {
  Appear,     // the cake comes up (a little trill and a buzz)
  Song,       // start the song now
  CandleOut,  // one candle went out (a tick)
  Cheer,      // all out: hooray
  Done,       // finished (or skipped)
};

class BirthdayParty {
 public:
  void start(uint32_t now, uint32_t songMs);
  void skip(uint32_t now);  // ends it now (a Done cue follows)
  bool active() const { return active_; }
  // Waiting for someone to blow (the song is over, the candles still burn).
  bool waitingForBlow(uint32_t now) const;
  void blow(uint32_t now);  // somebody blew: the candles go out
  bool blownBySomeone() const { return blownBySomeone_; }
  int candlesLit(uint32_t now) const;
  int poll(uint32_t now, PartyCue* out, int maxOut);
  void render(uint32_t now, FrameBuffer& fb) const;

  // The cake on its own (also the small one on the "BIRTHDAY?" question): centre x, bottom y,
  // lit candles (from the left), scale 1 = 48 px wide, 2 = small (24 px).
  static void drawCake(FrameBuffer& fb, int cx, int baseY, int lit, uint32_t now, bool small);

 private:
  uint32_t songAt() const { return start_ + kAppearMs(); }
  static uint32_t kAppearMs();
  uint32_t outAt() const;  // when the candles start going out (0 = not yet)
  uint32_t cheerAt() const;

  bool active_ = false;
  uint32_t start_ = 0;
  uint32_t songMs_ = 0;
  uint32_t blowAt_ = 0;  // someone blew (0 = no)
  bool blownBySomeone_ = false;
  uint32_t endAt_ = 0;   // skipped: ends here
  uint32_t lastPoll_ = 0;
  bool polled_ = false;
};

}  // namespace robot
