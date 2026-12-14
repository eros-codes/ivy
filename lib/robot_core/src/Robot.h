// =============================================================================
// Robot.h — هسته‌ی کامل ربات، کاملاً مستقل از سخت‌افزار
//
// ورودی‌ها:  setTouch / setLight / setBatteryVoltage / postEvent (IMU، موسیقی، دوربین)
// خروجی‌ها: frame() / hapticDuty() / popSound() / powerHints() / micMuteUntil()
//
// همه‌ی متدها باید از یک thread صدا زده شوند (روی ESP32: تسک اصلی).
// =============================================================================
#pragma once
#include <cstdint>

#include "audio/SoundLibrary.h"
#include "behavior/BehaviorEngine.h"
#include "behavior/Memory.h"
#include "display/FaceRenderer.h"
#include "display/BirthdayParty.h"
#include "display/VictoryShow.h"
#include "display/FrameBuffer.h"
#include "display/IntroAnimation.h"
#include "display/MessageCard.h"
#include "events/Event.h"
#include "haptics/HapticPatterns.h"
#include "power/PowerHints.h"
#include "sensing/BatteryMonitor.h"
#include "sensing/LightSensor.h"
#include "ui/GestureRecognizer.h"
#include "ui/UiController.h"

namespace robot {

struct RobotStatus {
  Activity activity = Activity::Idle;
  Expression expression = Expression::Neutral;
  ReactionKind reaction = ReactionKind::None;
  float valence = 0, arousal = 0, energy = 0;
  UiMode uiMode = UiMode::Face;
  bool musicOn = false;
  bool personPresent = false;
  bool lightAvailable = false;
  float lightLevel = 0;
  bool dark = false;
  BatteryState battery = BatteryState::Unknown;
  float batteryVolts = 0;
  int batteryBars = -1;       // update 47: the bar on the screen (0..4)
  bool batteryCharging = false;
  bool night = false;
  bool clockKnown = true;   // (update 27) the clock was set; false = it lost its power since
  int birthdayMonth = 0, birthdayDay = 0;  // (update 38) Persian calendar; 0 = not known
  bool birthdayToday = false;
  bool partyActive = false;
  bool victoryActive = false;  // update 52.3: "we won!"
  bool sleepTime = false;
  uint16_t whyAwake = 0;    // WhyAwake bits: what keeps it from dozing off right now
  uint32_t idleMs = 0;      // since it was last touched / spoken to / a tool was used
  int hour = 0, minute = 0, second = 0;
  bool headTouched = false, backTouched = false;
  uint8_t hapticDuty = 0;
  float affection = 0;
  bool lonely = false;
  bool upsideDown = false;
  float tiltX = 0, tiltY = 0;
  uint32_t dayIndex = 0;
  bool gazing = false;        // looking at something specific (a person) right now
  float gazeX = 0, gazeY = 0; // where: -1..1 (x > 0 = towards the right of the screen)
};

class Robot {
 public:
  static constexpr int kLogLines = 10;
  static constexpr int kLogLen = 64;

  void begin(uint32_t now, uint32_t seed);

  // ---- inputs
  void postEvent(const Event& e);       // from IMU / music / vision detectors
  void setTouch(bool head, bool back);  // raw pad state, every tick
  void setLight(float level01, bool available);
  void setBatteryVoltage(float volts);  // <= 0 → not measured
  // The clock can be trusted (update 27; the platform knows: the RTC didn't lose its power, or
  // it was set since). Unknown → no night rules until it is set.
  void setClockKnown(bool known) { clockKnown_ = known; }
  // Today's date as days since 2000-01-01 (update 28; 0 = not known). With it a new day is
  // noticed even across a night it was switched off; without it only midnight passing counts.
  void setCalendarDay(uint16_t day) { calendarDay_ = day; }
  // Gravity direction in the robot frame (x = robot's right, y = towards the user,
  // z = up), unit vector. Use imuToRobotFrame() + ImuClassifier::gravity().
  void setGravity(float x, float y, float z);

  // ---- memory persistence (the platform stores the blob in NVS / a file)
  void restoreState(const PersistentState& s);
  PersistentState persistentState() const;
  bool stateDirty() const { return behavior_.stateDirty() || birthdayDirty_; }
  // Update 43: something that must not wait for the 10-minute save (the birthday changed): the
  // platform saves within seconds.
  bool saveSoon() const { return birthdayDirty_; }
  void markStateSaved() {
    behavior_.clearDirty();
    birthdayDirty_ = false;
  }

  // ---- update 38: the birthday (Persian calendar). Update 52: set with BDAY= only (no question
  // at start-up, no setting it by touch).
  void setBirthday(int month, int day);   // serial / simulator; false values are ignored
  void clearBirthday();
  int birthdayMonth() const { return bMonth_; }
  int birthdayDay() const { return bDay_; }
  bool birthdayToday() const;
  void startParty(uint32_t now);          // the party right now (serial PARTY, simulator)
  bool partyActive() const { return party_.active(); }
  const BirthdayParty& party() const { return party_; }
  // The platform runs its blow detector only while this is true (the candles wait).
  // Update 52.3: "we won!" — a 23 s show (voice "we won", serial WIN, simulator).
  void startVictory(uint32_t now);
  bool victoryActive() const { return victory_.active(); }
  bool partyWantsBlow(uint32_t now) const { return party_.waitingForBlow(now) && static_cast<int32_t>(now - micMuteUntil_) >= 0; }

  // ---- "birth" animation (first boot, or on demand): ~11 s, with sounds and vibration
  void playIntro(uint32_t now);
  void skipIntro() { intro_.stop(); }
  // Update 48: SAY: text on the screen for a few seconds (empty text ends it); a touch ends it early.
  void showMessage(const char* text, uint32_t now) { message_.show(text, now); }
  bool messageActive(uint32_t now) const { return message_.active(now); }
  bool introActive() const { return intro_.active(); }

  // ---- run
  void tick(uint32_t now, uint32_t secondsOfDay);  // every ~10 ms
  void render(uint32_t now);                      // every ~33 ms

  // ---- outputs
  const FrameBuffer& frame() const { return fb_; }
  uint8_t hapticDuty() const { return hapticDuty_; }
  bool imuMasked(uint32_t now) const;
  bool popSound(SoundRequest& out);
  uint32_t micMuteUntil() const { return micMuteUntil_; }
  PowerHints powerHints() const;
  RobotStatus status() const;

  // Debug log (newest first).
  int logCount() const { return logCount_; }
  const char* logLine(int i) const;

  BehaviorEngine& behavior() { return behavior_; }
  Activity activity() const { return behavior_.activity(); }
  UiController& ui() { return ui_; }
  // Plays one of the robot's sounds right now (tests / demo); mutes the microphone meanwhile.
  void playSound(SoundId id, float volume = 1.0f) { queueSound(id, volume); }

 private:
  BehaviorContext context() const;
  void dispatch(Event e);
  void log(const char* fmt, ...);
  void queueSound(SoundId id, float volume, float pitch = 1.0f);

  BehaviorEngine behavior_;
  GestureRecognizer gestures_;
  UiController ui_;
  FaceRenderer renderer_;
  IntroAnimation intro_;
  BirthdayParty party_;
  VictoryShow victory_;  // update 52.3
  MessageCard message_;  // update 48
  FrameBuffer fb_;
  HapticPlayer haptic_;
  LightSensor light_;
  BatteryMonitor battery_;

  static constexpr int kQueue = 32;
  Event queue_[kQueue];
  int qHead_ = 0, qCount_ = 0;

  static constexpr int kSoundOut = 4;
  SoundRequest soundOut_[kSoundOut];
  int soundCount_ = 0;

  bool head_ = false, back_ = false;
  // update 55.1/55.2: a light hit or a loud sound waits a moment - a touch starting (or ending)
  // with it = the hand, not a knock or a bang. [0] = the light hit, [1] = the loud sound.
  bool wasTouched_ = false;
  uint32_t touchChangeAt_ = 0;
  struct Held {
    bool on = false;
    Event e{};
  };
  Held held_[2];
  void holdEvent(Held& h, const Event& e, uint32_t now);
  void releaseHeld(Held& h, bool touchedNow, uint32_t now, uint32_t beforeMs, uint32_t afterMs, const char* what);
  float lightLevel_ = 0.5f;
  bool lightAvail_ = false;
  bool clockKnown_ = true;
  uint16_t calendarDay_ = 0;
  // update 38
  int bMonth_ = 0, bDay_ = 0;
  uint8_t bFlags_ = 0;
  uint16_t partyDay_ = 0;
  bool birthdayDirty_ = false;
  uint32_t lastNoticedAt_ = 0;  // a touch or a word (0 = none yet)
  void partyStep(uint32_t now);
  void victoryStep(uint32_t now);
  // A show (the party or "we won") owns the screen, the speaker, the buzzer and the pads.
  bool showActive() const { return party_.active() || victory_.active(); }
  float volts_ = 0.0f;

  uint32_t now_ = 0;
  uint32_t begunAt_ = 0;
  uint32_t secOfDay_ = 12 * 3600;
  uint8_t hapticDuty_ = 0;
  uint32_t micMuteUntil_ = 0;
  bool present_ = false;
  bool everPresent_ = false;
  uint32_t lastPresenceAt_ = 0;

  float gx_ = 0.0f, gy_ = 0.0f, gz_ = 1.0f;
  bool upside_ = false;
  uint32_t orientSince_ = 0;
  bool orientCandidate_ = false;
  bool onBack_ = false;          // update 46: lying on its back (the nap)
  // Update 48: lying on its back (or about to nap there) the back pad touches the table: ignored.
  bool backPad() const { return back_ && !onBack_ && backSince_ == 0; }
  uint32_t backSince_ = 0, standSince_ = 0;
  bool haveSec_ = false;
  uint32_t prevSec_ = 0;

  char log_[kLogLines][kLogLen] = {};
  int logHead_ = 0, logCount_ = 0;
};

}  // namespace robot
