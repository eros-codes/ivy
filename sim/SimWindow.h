// =============================================================================
// SimWindow.h — پنجره‌ی شبیه‌ساز: همان هسته‌ی ربات، با دکمه/کیبورد به‌جای سنسورها
// =============================================================================
#pragma once
#include <QElapsedTimer>
#include <QWidget>
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "SignalSynth.h"
#include "SimDevices.h"
#include "robot_core.h"

class QLabel;
class QPlainTextEdit;
class QTimer;
class OledView;
class CameraView;

class SimWindow : public QWidget {
  Q_OBJECT
 public:
  explicit SimWindow(QWidget* parent = nullptr);
  void setTimeOfDay(int hour, int minute);
  void setSpeedIndex(int i);
  void scheduleScreenshot(const QString& path, int afterMs);
  void setRoomLight(bool on) { roomLight_ = on; }
  // Runs every feature through the real simulator path and prints ✓/✗ per check.
  void startSelfTest(bool quitWhenDone);

 protected:
  void keyPressEvent(QKeyEvent* e) override;
  void keyReleaseEvent(QKeyEvent* e) override;
  void closeEvent(QCloseEvent* e) override;

 private slots:
  void onTick();

 private:
  enum class ImuGesture { None, GentleShake, StrongShake, LightHit, StrongHit, Toss, Drop };
  struct Expect {
    QString what;                       // what must happen (Persian)
    std::function<bool()> ok;           // true once it has happened
    int timeoutMs;
    std::function<void()> enter;        // optional: runs when this check starts
  };
  struct Scenario {
    QString name;
    std::function<void()> setup;
    std::vector<Expect> expects;
    std::function<bool()> forbid;       // optional: must never become true
    QString forbidWhat;
  };

  bool doAction(int qtKey);             // same code path for keys and buttons
  void releaseAction(int qtKey);
  // A touch "script" for the self-test: {at ms, head down, back down}, run on the real clock.
  void touchScript(const std::vector<std::array<int, 3>>& steps);
  std::vector<std::array<uint32_t, 3>> script_;  // {sim time, head, back}, applied on the robot's own clock
  // Voice commands (update 24): what the robot's recogniser would send. cmd < 0 = its name ("Hey Ivy") only.
  void voice(int cmd, bool unheard = false);
  QString hintFor(int qtKey) const;
  void buildUi();
  void loadMemory();
  void saveMemory();
  void feedImu(int samples);
  void feedMic(int samples);
  void feedCamera();
  void refreshPanel();
  QString bar(float v, float lo, float hi) const;
  QString persianEvent(const QString& logText) const;
  float eyeCentroidX() const;

  // self test
  void buildScenarios();
  void tickSelfTest();
  void resetWorld();
  void finishSelfTest();
  void testLine(const QString& text);
  qint64 phaseElapsed() const { return clock_.elapsed() - phaseStart_; }

  // --- robot core + simulated hardware
  robot::Robot robot_;
  SimDisplay display_;
  SimHaptics haptics_;
  SimAudio* audio_ = nullptr;
  robot::RobotHost* host_ = nullptr;
  robot::ImuClassifier imu_;
  robot::MusicDetector music_;
  robot::VisionPipeline vision_;

  // --- synthetic world
  synth::MusicSynth musicSrc_{118.0f, 0.4f};
  synth::SpeechSynth speechSrc_{0.4f};
  synth::NoiseSynth roomNoise_{0.0005f};
  synth::SceneSynth scene_;
  synth::Rng rng_{77};
  uint8_t camImg_[160 * 120] = {};
  bool personVisible_ = false;
  bool facing_ = true;            // the person faces the camera (a face is detectable)
  bool close_ = false;            // the person is very close: the face fills the picture (update 18)
  bool hiding_ = false;           // peekaboo: a hand on the camera (update 23)
  bool facesOn_ = false;          // face detection — off, like the robot since update 23 (key 6)
  bool smiling_ = false;          // the person smiles
  int headTilt_ = 0;              // the person's head: 0 straight, +1 / -1 tilted
  bool nextSpawnOnViewRight_ = true;
  float personX_ = 80.0f, personY_ = 70.0f;   // camera-image coordinates
  static constexpr float kNotWalking = -1000.0f;
  float personTargetX_ = kNotWalking;         // the person is walking there (people don't teleport)
  bool walking() const { return personTargetX_ > kNotWalking; }
  bool walkingOut_ = false;                    // walking out of the picture: gone once there (update 23)
  bool roomLight_ = true;
  bool ldrAvailable_ = true;
  bool musicPlaying_ = false;
  bool speechPlaying_ = false;
  float batteryV_ = 3.95f;
  bool headKey_ = false, backKey_ = false;

  ImuGesture gesture_ = ImuGesture::None;
  int gestureSample_ = 0;
  float rollDeg_ = 0.0f;       // + = the screen's right side is lowered
  float rollTarget_ = 0.0f;    // keys set the target; the robot turns there smoothly like a hand would
  bool upsideDown_ = false;
  double saveAccumMs_ = 0;

  // --- time
  mutable QElapsedTimer clock_;
  qint64 lastReal_ = 0;
  uint32_t simNow_ = 1000;
  double secOfDay_ = 12 * 3600.0;
  uint32_t simDay_ = 0;           // the date, days since 2000-01-01 (update 38: the birthday needs it)
  robot::BlowDetector blow_;      // the birthday candles (update 38)
  int blowLeftMs_ = 0;            // blowing on the microphone right now (key 2)
  int speedIdx_ = 0;
  double camAccumMs_ = 0;
  double panelAccumMs_ = 0;

  // --- widgets
  QTimer* timer_ = nullptr;
  OledView* oled_ = nullptr;
  CameraView* camView_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* lastEvent_ = nullptr;
  QLabel* hint_ = nullptr;
  QPlainTextEdit* log_ = nullptr;
  QPlainTextEdit* testLog_ = nullptr;
  QString lastLogTop_;

  // --- self test state
  QTimer* testTimer_ = nullptr;
  std::vector<Scenario> scenarios_;
  enum class TestPhase { Off, Settle, Run } testPhase_ = TestPhase::Off;
  int scIdx_ = -1;
  size_t exIdx_ = 0;
  qint64 phaseStart_ = 0;
  float baselineX_ = 64.0f;
  int passed_ = 0, failed_ = 0;
  bool quitWhenDone_ = false;
  robot::PersistentState savedMemory_;
  bool selfTesting() const { return testPhase_ != TestPhase::Off; }
};
