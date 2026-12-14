#include "app/Shared.h"

#include <freertos/idf_additions.h>

#include <Preferences.h>
#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cmath>
#include <cstring>

#include "app/Console.h"
#include "config/Config.h"
#include "config/FirmwareConfig.h"

namespace app {

QueueHandle_t gEventQueue = nullptr;
QueueHandle_t gSoundQueue = nullptr;
SemaphoreHandle_t gI2cMutex = nullptr;
std::atomic<bool> gMotorActive{false};
std::atomic<bool> gSelfMoving{false};
std::atomic<uint32_t> gMicMuteUntil{0};
std::atomic<bool> gBlowArmed{false};
std::atomic<bool> gCalibration{false};
std::atomic<float> gGravityX{0.0f};
std::atomic<float> gGravityY{0.0f};
std::atomic<float> gGravityZ{1.0f};
std::atomic<float> gLightLevel{0.5f};
std::atomic<bool> gLightAvailable{false};
std::atomic<float> gBatteryVolts{0.0f};
std::atomic<bool> gAnalogPauseRequest{false};
std::atomic<bool> gAnalogPaused{false};
std::atomic<bool> gSpeakerBusy{false};
std::atomic<bool> gSpeakerResting{false};
std::atomic<uint32_t> gI2cFailStreak{0};
uint8_t gSnap[kSnapW * kSnapH] = {};
std::atomic<bool> gSnapRequest{false};
std::atomic<bool> gSnapReady{false};
std::atomic<bool> gCamVFlip{false};
std::atomic<bool> gCamHMirror{false};
std::atomic<int> gCamRotate{0};
robot::ImuCal gImuCal = defaultImuCal();
std::atomic<bool> gImuCalRequest{false};
std::atomic<bool> gImuCalCancel{false};
std::atomic<bool> gImuCalResetRequest{false};
std::atomic<int> gImuCalStep{0};
std::atomic<int> gImuCalResult{0};
std::atomic<float> gShakeThr{0.0f};
std::atomic<float> gMicSens{kMicSensAuto}, gVoiceSens{kMicSensAuto};
std::atomic<float> gMicAgcDb{0.0f}, gVoiceAgcDb{0.0f};

// Update 52: FACE=1 / FACE=0 (namespace "face"); nothing saved = kFaceDetection.
void loadFaceOn() {
  Preferences p;
  if (!p.begin("face", true)) return;
  gFaceOn = p.getBool("on", fw::kFaceDetection);
  p.end();
}

// Update 52.4: GREET=1/0 (namespace "greet"); nothing saved = on. (LEAVE= went in 53.2.)
void loadCamGreet() {
  Preferences p;
  if (!p.begin("greet", true)) return;
  gGreetOn = p.getBool("hello", true);
  gLiftOn = p.getBool("lift", true);  // update 55
  p.end();
}

void loadSmileUsual() {
  Preferences p;
  if (!p.begin("mimic", true)) return;
  gSmileUsual = p.getFloat("smile", 0.0f);
  p.end();
}

void saveSmileUsualIfChanged() {
  const float v = gSmileUsualNow.load(), was = gSmileUsual.load();
  if (v <= 0.0f || (was > 0.0f && std::fabs(v - was) <= 0.03f * was)) return;
  Preferences p;
  if (!p.begin("mimic", false)) return;
  p.putFloat("smile", v);
  p.end();
  gSmileUsual = v;
}

bool saveCamGreet() {
  Preferences p;
  if (!p.begin("greet", false)) return false;
  const bool ok = p.putBool("hello", gGreetOn.load()) > 0 && p.putBool("lift", gLiftOn.load()) > 0;
  p.end();
  return ok;
}

bool saveFaceOn() {
  Preferences p;
  if (!p.begin("face", false)) return false;
  const bool ok = p.putBool("on", gFaceOn.load()) > 0;
  p.end();
  return ok;
}

// Update 51: 0 (or nothing saved) = AUTO; 0.5..4 = a fixed sensitivity set with MIC= / VMIC=.
void loadMicSens() {
  Preferences p;
  if (!p.begin("mic", true)) return;
  // 1.0 = "normal", which is what AUTO gives while it isn't too loud: update 50 saved both values
  // whenever one was set, so a 1.0 is almost always one nobody chose - it becomes AUTO.
  auto ok = [](float v) { return v >= kMicSensMin && v <= kMicSensMax && v != 1.0f ? v : kMicSensAuto; };
  gMicSens = ok(p.getFloat("music", kMicSensAuto));
  gVoiceSens = ok(p.getFloat("voice", kMicSensAuto));
  p.end();
}

bool saveMicSens() {
  Preferences p;
  if (!p.begin("mic", false)) return false;
  const bool ok = p.putFloat("music", gMicSens.load()) && p.putFloat("voice", gVoiceSens.load());
  p.end();
  return ok;
}

// Update 51: namespace "imucal" (bias + rotation). The one-pose numbers of update 49 ("imu": x,
// y, z) took the mounting tilt for zero error: they are not used any more (IMUCAL again).
robot::ImuCal defaultImuCal() {
  const float b[3] = {fw::kImuOffsetX, fw::kImuOffsetY, fw::kImuOffsetZ};
  const float up[3] = {fw::kImuStandingX, fw::kImuStandingY, fw::kImuStandingZ};
  return robot::tiltCal(b, up, robot::cfg::kImuUpAxis, robot::cfg::kImuUpSign);
}

void loadImuCal() {
  Preferences p;
  if (!p.begin("imucal", true)) return;
  robot::ImuCal c;
  if (p.getBytesLength("b") == sizeof(c.b) && p.getBytesLength("r") == sizeof(c.r)) {
    p.getBytes("b", c.b, sizeof(c.b));
    p.getBytes("r", c.r, sizeof(c.r));
    gImuCal = c;
  }
  p.end();
}

bool saveImuCal() {
  Preferences p;
  if (!p.begin("imucal", false)) return false;
  const robot::ImuCal d = defaultImuCal();
  bool same = true;
  for (int i = 0; i < 3; ++i) same = same && gImuCal.b[i] == d.b[i];
  for (int i = 0; i < 9; ++i) same = same && gImuCal.r[i] == d.r[i];
  const bool ok = same ? p.clear()
                       : (p.putBytes("b", gImuCal.b, sizeof(gImuCal.b)) == sizeof(gImuCal.b) &&
                          p.putBytes("r", gImuCal.r, sizeof(gImuCal.r)) == sizeof(gImuCal.r));
  p.end();
  {  // the old one-pose numbers go
    Preferences old;
    if (old.begin("imu", false)) {
      old.clear();
      old.end();
    }
  }
  return ok;
}
std::atomic<int> gCamFps{0};
std::atomic<uint32_t> gFaceTries{0};
std::atomic<uint32_t> gFaceHits{0};
std::atomic<bool> gFaceOn{fw::kFaceDetection};
std::atomic<bool> gGreetOn{true};
std::atomic<bool> gLiftOn{true};
std::atomic<bool> gStartupDone{false};
std::atomic<int> gFaceMinKb{fw::kFaceMinInternalKb};
std::atomic<bool> gFaceBootLoad{false};
std::atomic<uint8_t> gEmo[7] = {};
std::atomic<uint8_t> gEmoScar{0};
std::atomic<bool> gFaceBootDone{false};
std::atomic<float> gSmileUsual{0.0f};
std::atomic<float> gSmileUsualNow{0.0f};
std::atomic<int> gFaceLoad{static_cast<int>(FaceLoad::NotLoaded)};
std::atomic<int> gFaceLoadInternalKb{0};
std::atomic<int> gFaceLoadPsramKb{0};
std::atomic<uint32_t> gFaceAvgUs{0}, gFaceMaxUs{0};
std::atomic<float> gFaceTriesPerS{0.0f}, gFaceHitShare{0.0f};
std::atomic<float> gDisplayFps{0.0f};
std::atomic<int> gFaceModel{-1};
std::atomic<int> gFaceModelRequest{-1};
std::atomic<bool> gRawSnapRequest{false};
std::atomic<bool> gFaceTestRequest{false};
std::atomic<int> gAeLevel{0};
std::atomic<bool> gAeChanged{false};
std::atomic<float> gFaceThr1{0.5f};
std::atomic<float> gFaceThr2{0.5f};
std::atomic<bool> gFaceThrChanged{false};
std::atomic<uint32_t> gDisplayFrames{0};
std::atomic<uint32_t> gVisionUs{0};
std::atomic<uint32_t> gFaceUs{0};
std::atomic<int> gCamState{static_cast<int>(CamState::Off)};
std::atomic<int> gCamLastErr{0};
std::atomic<int> gCamPid{0};
std::atomic<int> gCamClkMhz{fw::kCamXclkMhz};
std::atomic<bool> gCamClkChanged{false};
uint8_t* gLiveFrame = nullptr;
std::atomic<uint32_t> gLiveSeq{0};
std::atomic<uint32_t> gLiveLen{0};
std::atomic<uint32_t> gLiveWantedAt{0};

size_t copyLiveFrame(uint8_t* out, uint32_t* seq) {
  if (!gLiveFrame) return 0;
  for (int tries = 0; tries < 4; ++tries) {
    const uint32_t s1 = gLiveSeq.load();
    if (s1 == 0 || (s1 & 1u)) {  // nothing yet / being written
      vTaskDelay(pdMS_TO_TICKS(3));
      continue;
    }
    const size_t len = gLiveLen.load();
    if (len < kLiveHeader || len > kLiveBytes) return 0;
    std::memcpy(out, gLiveFrame, len);
    if (gLiveSeq.load() == s1) {
      if (seq) *seq = s1 / 2;
      return len;
    }
  }
  return 0;
}

namespace {
portMUX_TYPE hintsMux = portMUX_INITIALIZER_UNLOCKED;
robot::PowerHints hints;
}  // namespace

void sharedInit() {
  gEventQueue = xQueueCreate(32, sizeof(robot::Event));
  gSoundQueue = xQueueCreate(4, sizeof(robot::SoundRequest));
  gI2cMutex = xSemaphoreCreateMutex();
}

void postEvent(const robot::Event& e) { xQueueSend(gEventQueue, &e, 0); }

void publishHints(const robot::PowerHints& h) {
  portENTER_CRITICAL(&hintsMux);
  hints = h;
  portEXIT_CRITICAL(&hintsMux);
}

robot::PowerHints readHints() {
  portENTER_CRITICAL(&hintsMux);
  const robot::PowerHints h = hints;
  portEXIT_CRITICAL(&hintsMux);
  return h;
}

bool startTaskPsramStack(TaskFunction_t fn, const char* name, uint32_t stack, UBaseType_t prio, BaseType_t core) {
  if (xTaskCreatePinnedToCoreWithCaps(fn, name, stack, nullptr, prio, nullptr, core, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) ==
      pdPASS)
    return true;
  return xTaskCreatePinnedToCore(fn, name, stack, nullptr, prio, nullptr, core) == pdPASS;
}

void* psramAlloc(size_t bytes) {
  void* p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : calloc(1, bytes);
}

void printMemory() {
  Console.printf("memory: internal %u KB free (largest block %u KB, DMA-capable %u KB), PSRAM %u KB free\n",
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
                 static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA) / 1024),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
}

// Update 53.1: the lowest the internal RAM went since a moment (Wi-Fi up, face detection loaded,
// MEM=0) - what the voice, Wi-Fi and the rest really need left over, measured instead of guessed.
namespace {
uint32_t gWatchSince = 0;
const char* gWatchWhy = nullptr;
}  // namespace

void memWatchRestart(const char* why) {
  heap_caps_monitor_local_minimum_free_size_stop();
  if (heap_caps_monitor_local_minimum_free_size_start() != ESP_OK) return;
  gWatchSince = millis();
  gWatchWhy = why;
}

void printMemoryLow() {
  if (!gWatchWhy) return;
  const uint32_t s = (millis() - gWatchSince) / 1000;
  Console.printf("  lowest internal RAM free since %s (%lum%02lus ago): %u KB  (MEM=0 starts a new watch)\n", gWatchWhy,
                 static_cast<unsigned long>(s / 60), static_cast<unsigned long>(s % 60),
                 static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024));
}

}  // namespace app
