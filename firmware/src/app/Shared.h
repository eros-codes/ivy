// =============================================================================
// Shared.h — وضعیت مشترک بین تسک‌های FreeRTOS
// تسک‌های حسی رویداد را در gEventQueue می‌گذارند؛ فقط تسک اصلی Robot را صدا می‌زند.
// =============================================================================
#pragma once
#include <new>
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include <atomic>

#include "audio/SoundLibrary.h"
#include "events/Event.h"
#include "power/PowerHints.h"
#include "sensing/ImuCalibration.h"

namespace app {

extern QueueHandle_t gEventQueue;   // robot::Event      tasks → main
extern QueueHandle_t gSoundQueue;   // robot::SoundRequest main → audio out
extern SemaphoreHandle_t gI2cMutex; // OLED + IMU + RTC share one bus

extern std::atomic<bool> gMotorActive;
extern std::atomic<bool> gSelfMoving;    // IMU: the robot itself moved just now (the camera moved with it)
extern std::atomic<uint32_t> gMicMuteUntil;
extern std::atomic<bool> gBlowArmed;        // update 38: the birthday candles wait for a blow
extern std::atomic<bool> gCalibration;   // stream raw sensor values over serial

// Published by the sensor tasks, read by the main loop.
extern std::atomic<float> gGravityX, gGravityY, gGravityZ;  // robot frame, unit vector
extern std::atomic<float> gLightLevel;
extern std::atomic<bool> gLightAvailable;
extern std::atomic<float> gBatteryVolts;

// Light sleep handshake: main asks, the analog task stops its DMA and confirms.
extern std::atomic<bool> gAnalogPauseRequest;
extern std::atomic<bool> gAnalogPaused;
extern std::atomic<bool> gSpeakerBusy;
extern std::atomic<bool> gSpeakerResting;  // amplifier output glided down to 0: safe to light-sleep

// I2C health: drivers count consecutive failed reads; the main loop resets a stuck bus.
extern std::atomic<uint32_t> gI2cFailStreak;
inline void noteI2c(bool ok) {
  if (ok) gI2cFailStreak = 0;
  else ++gI2cFailStreak;
}

// Camera diagnostics (serial command CAM) and live orientation (CAMFLIP / CAMMIRROR).
constexpr int kSnapW = 40, kSnapH = 30;
extern uint8_t gSnap[kSnapW * kSnapH];
extern std::atomic<bool> gSnapRequest;
extern std::atomic<bool> gSnapReady;
extern std::atomic<bool> gCamVFlip;
extern std::atomic<bool> gCamHMirror;
extern std::atomic<int> gCamFps;      // FPS=n: frame rate while awake (0 = Config.h; until reset)
extern std::atomic<int> gCamRotate;  // ROTATE: 0, 90 or -90 (kept in flash)
// Update 51: the accelerometer's calibration - its zero error AND the board's mounting tilt
// (sensing/ImuCalibration.h). Only the IMU task changes gImuCal once it runs (IMUCAL is measured
// there); the console saves it after gImuCalResult says so.
extern robot::ImuCal gImuCal;
extern std::atomic<bool> gImuCalRequest;       // IMUCAL: start (the IMU task guides through 3 poses)
extern std::atomic<bool> gImuCalCancel;        // IMUCAL=STOP
extern std::atomic<bool> gImuCalResetRequest;  // IMUCAL=0: back to the FirmwareConfig.h values
extern std::atomic<int> gImuCalStep;           // 0 idle, 1..3 waiting for / measuring pose 1..3
extern std::atomic<int> gImuCalResult;         // 0 nothing, 1 ok, 2 timed out, 3 reset done, 10+ImuCalError
extern std::atomic<float> gShakeThr;
// Update 50: microphone sensitivity for music / claps / blowing (MIC=…) and for voice commands
// (VMIC=…), 1.0 = the FirmwareConfig.h gains; kept in flash. Update 51: 0 = AUTO (the default):
// the normal gain, turned down automatically only while it is too loud (audio/MicConditioner.h).
constexpr float kMicSensMin = 0.5f, kMicSensMax = 4.0f, kMicSensAuto = 0.0f;
extern std::atomic<float> gMicSens, gVoiceSens;
extern std::atomic<float> gMicAgcDb, gVoiceAgcDb;  // what AUTO has taken away right now (dB, <= 0)
void loadMicSens();   // from the flash (a task with its stack in internal RAM)
bool saveMicSens();
robot::ImuCal defaultImuCal();  // FirmwareConfig.h: this robot's zero error and standing direction
void loadImuCal();   // from the flash (call from a task with its stack in internal RAM)
bool saveImuCal();   // to the flash (or erased: back to the FirmwareConfig.h values)
extern std::atomic<uint32_t> gFaceTries;
extern std::atomic<uint32_t> gFaceHits;
// Update 52: face detection on or off at any time (FACE=1 / FACE=0), kept in the flash (default:
// kFaceDetection). The models load the first time it is switched on. FACE / PERF show its cost:
extern std::atomic<bool> gFaceOn;
void loadFaceOn();   // from the flash (a task with its stack in internal RAM)
bool saveFaceOn();
// Update 52.4: the camera's hello for whoever shows up (GREET=1/0) - on unless switched off (remembered).
extern std::atomic<bool> gGreetOn;
// Update 55: reacting to being picked up / set down (LIFT=1/0, remembered with GREET).
extern std::atomic<bool> gLiftOn;
void loadCamGreet();
// Update 53.2: the usual mouth width (copying the face) - remembered across restarts. Loaded and
// saved from internal-stack tasks only (the camera task's stack is in PSRAM).
extern std::atomic<float> gSmileUsual;     // as loaded / last saved
extern std::atomic<float> gSmileUsualNow;  // what the camera task has learned
void loadSmileUsual();
void saveSmileUsualIfChanged();  // main loop, every 10 min: only a change of 3 %+ is written
bool saveCamGreet();
enum class FaceLoad : int { NotLoaded = 0, Loading = 1, Ready = 2, Failed = -1, NoRoom = -2 };
extern std::atomic<bool> gStartupDone;               // voice and Wi-Fi have started (update 52.1)
extern std::atomic<int> gFaceMinKb;                  // FACEMIN=: internal RAM MSR must find free (update 52.2)
// Update 53.3: the face models load at the start only - main asks (gFaceBootLoad) before the voice
// and Wi-Fi start, the camera task loads them (or not) and says it's done (gFaceBootDone).
extern std::atomic<bool> gFaceBootLoad;
// Update 54: the seven feelings, 0..100 (joy, love, hurt, sad, lonely, fear, excited) and the
// grudge's scar - copied by the main loop for the web page's bars.
extern std::atomic<uint8_t> gEmo[7];
extern std::atomic<uint8_t> gEmoScar;
extern std::atomic<bool> gFaceBootDone;
extern std::atomic<int> gFaceLoad;                   // FaceLoad
extern std::atomic<int> gFaceLoadInternalKb;         // what loading the models took: internal RAM
extern std::atomic<int> gFaceLoadPsramKb;            // ... and PSRAM
extern std::atomic<uint32_t> gFaceAvgUs, gFaceMaxUs; // one detection, over the last 10 s
extern std::atomic<float> gFaceTriesPerS, gFaceHitShare;
extern std::atomic<float> gDisplayFps;               // frames to the screen per second, the last second
extern std::atomic<int> gFaceModel;         // the face detector in use: 0 ESPDet, 1 MSR+MNP, -1 none
extern std::atomic<int> gFaceModelRequest;  // FACEMODEL=… (-1 = nothing asked)
// Camera diagnostics (update 17): raw frame dump, face detector test, exposure, thresholds.
extern std::atomic<bool> gRawSnapRequest;   // SNAP
extern std::atomic<bool> gFaceTestRequest;  // FACETEST
extern std::atomic<int> gAeLevel;           // AE=-2..2 (applied by the camera task)
extern std::atomic<bool> gAeChanged;
extern std::atomic<float> gFaceThr1, gFaceThr2;  // FACETHR=a,b
extern std::atomic<bool> gFaceThrChanged;
// Performance (CAL=1 → PERF line): frames sent to the display, time of the last vision steps.
extern std::atomic<uint32_t> gDisplayFrames;
extern std::atomic<uint32_t> gVisionUs;
extern std::atomic<uint32_t> gFaceUs;  // 0 = still searching (big-endian), 1 = big-endian, 2 = little-endian

// Update 48: the camera's state for the page and STATUS, its clock (CAMCLK=10/20), and the live
// picture for the page's camera view (ivy.local/cam).
enum class CamState : int { Off = 0, Running = 1, Failing = 2 };
extern std::atomic<int> gCamState;        // CamState
extern std::atomic<int> gCamLastErr;      // esp_err_t of the last failed start (0 = none)
extern std::atomic<int> gCamPid;          // the sensor's product id once it started (0 = not yet)
extern std::atomic<int> gCamClkMhz;       // XCLK in MHz (default fw::kCamXclkMhz)
extern std::atomic<bool> gCamClkChanged;
// Live frame (update 51): 16-byte header, the 40x30 "moving" mask, then a 320x240 grey JPEG
// (kLiveJpegMax at most). Made by the camera task only while the page asks for it (gLiveWantedAt
// within the last 2 s), at most every kLiveEveryMs. gLiveSeq is odd while it is being written;
// gLiveSeq / 2 is the frame's number, which the page sends back to wait for the next one.
constexpr int kLiveW = 320, kLiveH = 240, kLiveMaskW = 40, kLiveMaskH = 30;
constexpr size_t kLiveHeader = 16;
constexpr size_t kLiveJpegMax = 40 * 1024;
constexpr size_t kLiveBytes = kLiveHeader + kLiveMaskW * kLiveMaskH + kLiveJpegMax;
constexpr uint32_t kLiveEveryMs = 125;   // up to 8 pictures a second while the page is open
extern uint8_t* gLiveFrame;               // PSRAM, allocated on first use
extern std::atomic<uint32_t> gLiveSeq;
extern std::atomic<uint32_t> gLiveLen;    // bytes of the current frame (header + mask + JPEG)
extern std::atomic<uint32_t> gLiveWantedAt;
// Copies the latest live frame into out (kLiveBytes); returns its length, 0 = none / changing.
size_t copyLiveFrame(uint8_t* out, uint32_t* seq = nullptr);

void sharedInit();
void postEvent(const robot::Event& e);   // safe from any task
void publishHints(const robot::PowerHints& h);

// Update 45: a task whose stack lives in PSRAM (internal RAM is short once Wi-Fi is in). Only for
// tasks that never write the flash themselves (their stack is unreachable while it's written).
// Falls back to internal RAM if PSRAM can't give it. false = no memory at all.
bool startTaskPsramStack(TaskFunction_t fn, const char* name, uint32_t stack, UBaseType_t prio, BaseType_t core);

// Update 45.2: a big buffer or object in PSRAM instead of the internal RAM's .bss (Wi-Fi needs that
// room). For data only the CPU touches (no DMA). Falls back to internal RAM if PSRAM is full.
void* psramAlloc(size_t bytes);
template <typename T>
T& psramObject() {
  return *new (psramAlloc(sizeof(T))) T();
}
robot::PowerHints readHints();

struct I2cLock {
  I2cLock() { xSemaphoreTake(gI2cMutex, portMAX_DELAY); }
  ~I2cLock() { xSemaphoreGive(gI2cMutex); }
};

// Free memory (internal RAM, PSRAM) on the serial console (MEM, and once at start-up).
void printMemory();
void memWatchRestart(const char* why);  // update 53.1: lowest internal RAM from now on
void printMemoryLow();                  // ... shown by MEM

}  // namespace app
