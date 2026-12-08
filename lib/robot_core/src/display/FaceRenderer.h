// =============================================================================
// FaceRenderer.h — رندر چهره: چشم‌های پارامتری، interpolation، پلک، نگاه،
// zzz، ساعت، تایمر و جلوگیری از burn-in
// =============================================================================
#pragma once
#include <cstdint>

#include "display/Expression.h"
#include "display/FrameBuffer.h"
#include "util/Random.h"

namespace robot {

// Birthday: the saved birthday (and setting it); BirthdayAsk: "BIRTHDAY?" after starting up (update 38)
enum class UiMode : uint8_t { Face, Clock, TimerSetup, Stopwatch, Dice, CoinFlip, Birthday, BirthdayAsk };

struct UiView {
  UiMode mode = UiMode::Face;
  int clockHour = 0;
  int clockMinute = 0;
  int setupMinutes = 0;
  float timerProgress = -1.0f;  // <0 → no timer bar
  bool timerAlert = false;
  bool timerRunning = false;
  uint32_t timerRemainingMs = 0;
  uint32_t stopwatchElapsedMs = 0;
  bool stopwatchRunning = false;
  uint32_t stopwatchLapMs = 0;
  bool stopwatchLapVisible = false;
  int diceValue = 1;        // left eye
  int diceValue2 = 1;       // right eye: a second, independent die
  bool coinHeads = true;
  uint32_t toolAnimationStart = 0;
  bool toolResultVisible = false;
  bool batteryLow = false;
  int batteryBars = -1;        // update 47: the battery bar top left (0..4; -1 = no battery measured)
  bool batteryCharging = false;
  // update 38: setting the clock / the birthday by touch
  int editStage = 0;        // 0 = not setting; 1 = the left number (hour / month), 2 = the right one
  int editA = 0, editB = 0; // the numbers being set (hour:minute, or month/day in the Persian calendar)
  bool savedFlash = false;  // "SAVED" for a moment after it was saved
  int birthdayMonth = 0;    // the saved birthday (0 = none yet)
  int birthdayDay = 0;
};

struct FaceInput {
  Expression expr = Expression::Neutral;
  float sleepyLids = 0.0f;   // extra top-lid closing 0..1 (energy / drowsy)
  bool gazeOverride = false; // look at something (motion)
  float gazeX = 0.0f;        // -1..1
  float gazeY = 0.0f;        // -1..1
  float bounceBpm = 0.0f;    // >0 → eyes bounce to the beat
  uint32_t bounceBeatAt = 0; // ≠0: a real beat happened at this time (ms) → eyes are lowest on the beats
  float bounceAmp = 0.0f;    // pixels
  bool stir = false;         // wiggle (stirring in sleep)
  uint32_t blinkRequest = 0; // counter; a change triggers an immediate blink
  float tiltX = 0.0f;        // gravity eyes: -1..1, eyes slide towards the low side
  float tiltY = 0.0f;
  float sway = 0.0f;         // slow side-to-side lean (pixels)
  uint8_t purr = 0;          // tremble: 1 small, 2 stronger
  float squish = 0.0f;       // 0..1 eyes pressed a little flatter
  bool blush = false;        // "///" under the eyes
  uint32_t heartAt = 0;      // a heart floats up from this moment (0 = none)
  uint32_t hopAt = 0;        // a little hop starts at this moment (0 = none)
  uint32_t alertAt = 0;      // "!" between the eyes from this moment (heard "Hi ESP"; 0 = none)
  uint32_t questionAt = 0;   // "?" between the eyes from this moment (didn't understand the command)
  uint32_t leanBackAt = 0;   // leans back (someone too close) from this moment (0 = none)
  uint32_t shadesAt = 0;     // update 44: sunglasses drop on from this moment (0 = none)...
  uint32_t shadesUntil = 0;  // ...and lift off just before this one
  float headRoll = 0.0f;     // copying the person's head (update 19): -1..1, + = right side lower
  float headYaw = 0.0f;      // + = turned right (as the user sees it)
  float headPitch = 0.0f;    // + = looking down
  uint8_t solo = 0;          // own activity (Solo enum): 1 coding, 2 reading, 3 tea, 4 drawing
  uint32_t soloStart = 0;
  uint8_t soloVariant = 0;   // drawing: the first picture (0 house, 1 cat, 2 flower, 3 sun, 4 heart, 5 itself, 6 car)
  uint32_t drawPictureMs = 0;  // drawing: how long one picture takes (0 = cfg::kDrawPictureMs)
  // Daily routine (RoutinePhase): 1 eat, 2 yum, 3 burp, 4 brush, 5 bath, 6 shake dry, 7 clean
  uint8_t routine = 0;
  uint32_t routineStart = 0;
  float routineProgress = 0.0f;  // 0..1 through the phase
  uint8_t dish = 0;          // Dish: 1 toast 2 egg 3 cereal 4 kabab 5 noodles 6 burger 7 soup 8 pizza 9 salad
  float foodLeft = 1.0f;     // 0..1
  uint32_t biteAt = 0;       // eyes bob (chewing) from this moment
  UiView ui;
};

class FaceRenderer {
 public:
  void begin(uint32_t seed, uint32_t now);
  void render(uint32_t now, const FaceInput& in, FrameBuffer& fb);
  float bouncePhase() const { return bouncePhase_; }  // tests: sin(phase) = 1 → eyes lowest
  Expression shownExpression() const { return expr_; }

  // Shared drawing helpers (also used by the intro animation).
  static void drawEye(FrameBuffer& fb, float cx, float cy, const EyeShape& s, bool isLeft, float blink,
                      float extraLid);
  static void drawMouth(FrameBuffer& fb, Mouth m, int cx, int cy);
  static void drawHeart(FrameBuffer& fb, int x, int y);          // 7x6
  static void drawStar(FrameBuffer& fb, int x, int y, int arm);  // twinkle "+"

 private:
  void updateBlink(uint32_t now, const FaceInput& in);
  float blinkAmount(uint32_t now) const;
  void updateGaze(uint32_t now, float dtMs, const FaceInput& in);
  void drawFace(FrameBuffer& fb, uint32_t now, const FaceInput& in);
  static void drawZzz(FrameBuffer& fb, uint32_t now, int ox, int oy);
  static void drawClock(FrameBuffer& fb, uint32_t now, const UiView& ui);
  static void drawBirthday(FrameBuffer& fb, uint32_t now, const UiView& ui);
  static void drawBirthdayAsk(FrameBuffer& fb, uint32_t now);
  static void drawTimerSetup(FrameBuffer& fb, const UiView& ui);
  static void drawStopwatch(FrameBuffer& fb, const UiView& ui);
  static void drawDice(FrameBuffer& fb, uint32_t now, const UiView& ui);
  static void drawCoinFlip(FrameBuffer& fb, uint32_t now, const UiView& ui);
  static void drawFixedEyes(FrameBuffer& fb);
  static void drawNumericEyes(FrameBuffer& fb, const char* left, const char* right, bool colon,
                              const char* footer, int textScale = 2, bool rightHasTenths = false);
  static void drawOverlays(FrameBuffer& fb, uint32_t now, const UiView& ui);

  EyeShape curL_{};
  EyeShape curR_{};
  Mouth mouth_ = Mouth::None;
  Expression expr_ = Expression::Neutral;

  float gazeX_ = 0.0f, gazeY_ = 0.0f;
  float roll_ = 0.0f, yaw_ = 0.0f, pitch_ = 0.0f;  // drawn head pose, smoothed (copying)
  uint32_t poseTime_ = 0;
  float tiltX_ = 0.0f, tiltY_ = 0.0f;
  float glanceX_ = 0.0f, glanceY_ = 0.0f;
  uint32_t nextGlanceAt_ = 0, glanceUntil_ = 0;

  uint32_t nextBlinkAt_ = 0;
  uint32_t blinkStart_ = 0;
  bool blinking_ = false;
  bool doubleBlinkPending_ = false;
  float blinkSlow_ = 1.0f;
  uint32_t lastBlinkRequest_ = 0;

  void drawNotes(FrameBuffer& fb, uint32_t now, const FaceInput& in);
  void drawQuestion(FrameBuffer& fb, uint32_t now, uint32_t at, int ox, int oy);
  void drawAlert(FrameBuffer& fb, uint32_t now, uint32_t at, int ox, int oy);
  static void drawShades(FrameBuffer& fb, uint32_t now, const FaceInput& in, float lx, float ly, float rx, float ry);
  void drawSoloProps(FrameBuffer& fb, uint32_t now, const FaceInput& in, int ox, int oy) const;
  void soloGaze(uint32_t now, const FaceInput& in, float& tx, float& ty) const;
  void drawRoutineProps(FrameBuffer& fb, uint32_t now, const FaceInput& in, int ox, int oy) const;
  static void drawDrawing(FrameBuffer& fb, uint32_t now, const FaceInput& in);
  // drawing hobby: notebook page origin, which picture, how far, and the pencil tip
  static constexpr int kPageX = 38, kPageY = 46;
  static void drawingState(uint32_t now, const FaceInput& in, int& pic, float& progress, bool& proud);
  static void pictureTip(int pic, float progress, int& x, int& y);
  static void drawBlush(FrameBuffer& fb, int cx, int cy);

  // music notes floating up while it dances
  struct Note {
    uint32_t start = 0;
    int x = 0;
    uint8_t kind = 0;
    bool live = false;
  };
  Note notes_[3];
  uint32_t nextNoteAt_ = 0;
  bool wasBouncing_ = false;
  // eye shine, now and then

  float bouncePhase_ = 0.0f;
  float bounceBpm_ = 0.0f;       // the speed the eyes bounce at right now
  uint32_t bounceWaitFrom_ = 0;  // a ×2 / ÷2 change is waiting for a shared beat since then
  uint32_t lastNow_ = 0;
  bool started_ = false;
  Random rng_;
};

}  // namespace robot
