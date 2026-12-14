// =============================================================================
// FirmwareConfig.h — تنظیمات سخت‌افزاری (رفتار ربات در lib/robot_core/.../Config.h)
// =============================================================================
#pragma once
#include <cstdint>

#include "drivers/face/FaceDetector.h"

namespace fw {

// The firmware's update number: the boot banner and STATUS show it (update 51: it said 48 for
// three updates - now it lives here, next to everything else that changes with an update).
constexpr int kFirmwareUpdate = 55;
constexpr int kFirmwareFix = 4;  // 55.1/55.2: the hand is not a knock or a bang, no gentle lift; 55.3: hello = a face after 20 min; 55.4: 265 phrases (0 = none)
// Update 54.1: the automatic microphone gain ignores the robot's own sounds (and the vibration
// motor) - while they play and this long after (echo); it only learns the room.
constexpr uint32_t kAgcOwnSoundTailMs = 1000;

// ------------------------------------------------------- Wi-Fi (update 45) ---
// The robot joins the home Wi-Fi (WIFI=name,password on the serial line or the web page) and
// serves a page at http://ivy.local (or its IP): the live log, every serial command, and an
// update upload. PlatformIO uploads over Wi-Fi too ([env:esp32s3_ota], ota_upload.py sends the
// file to that same page - update 53). No home Wi-Fi saved, or it can't be reached: its own network
// "Ivy-setup" for setting it. The radio is off only while the chip light-sleeps (it can't keep
// Wi-Fi); for 10 minutes after starting, and while the page is in use, it doesn't light-sleep.
constexpr bool kWifi = true;                       // false: no Wi-Fi at all (as before update 45)
constexpr const char* kWifiHost = "ivy";           // http://ivy.local
constexpr const char* kWifiSetupAp = "Ivy-setup";  // its own network while it has no home Wi-Fi
constexpr const char* kWifiDefaultPass = "ivy12345";  // web page, updates, Ivy-setup (WEBPASS=… changes it)
constexpr uint32_t kWifiConnectWaitMs = 20000;     // home Wi-Fi not joined within this → Ivy-setup on too
constexpr uint32_t kWifiRetryMs = 30000;           // then tries the home Wi-Fi again this often
constexpr uint32_t kWifiAwakeMs = 60000;           // a web visit keeps it out of light sleep this long
constexpr uint32_t kWifiBootAwakeMs = 10UL * 60UL * 1000UL;  // after starting: no light sleep this long (update 45.1)
constexpr size_t kLogCopyBytes = 32768;            // how much log the web page can catch up on (PSRAM)
// Update 53: Wi-Fi on ESP-IDF itself (no Arduino WiFi / WebServer / ArduinoOTA / mDNS / telnet).
// The page's server runs the Wi-Fi housekeeping too - one task instead of four.
constexpr uint32_t kStackHttp = 5120;              // internal RAM: an update writes the flash from this task
constexpr int kWifiStaticRxBuffers = 2;            // fixed receive buffers (internal RAM, 1.6 KB each; the standard is 8; 53.1: 4 -> 2)
constexpr bool kWifiAmpduRx = false;               // 53.1: no receive aggregation (its reorder buffers); a little slower uploads
constexpr bool kWifiWpa3 = false;                  // WPA3-only routers need true (+2.5 KB for the Wi-Fi task)
constexpr uint32_t kWifiTaskStack = 4096;          // the Wi-Fi driver's task without WPA3 (6.5 KB with it)
// A new firmware is on trial until its page (or the uploader) is reached over Wi-Fi; nobody in this
// long, or a crash / reset before it: the chip goes back to the firmware it had before.
constexpr uint32_t kWifiTrialMs = 5UL * 60UL * 1000UL;
// Less internal RAM free than this after the voice recogniser: Wi-Fi stays off rather than starve
// the rest (SERVICE = one start with room for it). Update 53 measures what it really takes (log).
constexpr uint32_t kWifiMinInternalKb = 32;
constexpr uint32_t kWifiReserveKb = 56;  // held for it while the voice recogniser starts (update 45.4)

// ---------------------------------------------------------------- I2C ------
constexpr uint32_t kI2cHz = 400000;
constexpr uint32_t kOledRefreshMs = 3000;  // the OLED's settings are sent again this often (update 20)
constexpr uint8_t kAddrOled = 0x3C;
constexpr uint8_t kAddrImu = 0x69;   // BMI160 SAO / MPU6050 AD0 → 3.3V (0x68 is the DS3231)
constexpr uint8_t kAddrRtc = 0x68;
constexpr uint8_t kAddrAds = 0x48;   // ADS1115 ADDR → GND

// --------------------------------------------------------------- OLED ------
// Most 1.3" modules use the SH1106; 0.96" ones use the SSD1306.
// If the picture looks shifted by 2 pixels or garbled, switch this.
enum class OledType : uint8_t { SSD1306, SH1106 };
constexpr OledType kOledType = OledType::SH1106;

// --------------------------------------------------------------- Touch -----
constexpr bool kTouchActiveHigh = true;   // TTP223 default (A/B jumpers open)
// A pad that reads "touched" at boot, or without a break for this long, is treated as
// not connected (floating pin / SD-card pull-up) until it reads "released" again.
constexpr uint32_t kTouchStuckMs = 60000;

// --------------------------------------------------- Microphone (I2S) -----
// INMP441: 24-bit samples in 32-bit I2S slots at 16 kHz (exactly what the music detector
// expects, no resampling). The sample is shifted down to int16: a smaller shift = louder.
// 13 puts normal music at the desk (~70 dB SPL) around -32 dBFS, comfortably above the
// detector's -42 dBFS floor. Check with CAL=1 (first MIC field = level in dBFS).
constexpr uint32_t kMicRate = 16000;
constexpr int kMicShift = 13;
// Update 48: the microphone sits behind the face plate now (a small hole and a tube): a little
// more gain, +3 dB (×1.4) for music and for speech. Room noise goes up by the same 3 dB; the
// music detector compares against the room, so it isn't fooled by it. 1.0 = as before.
// Update 51: this is the most it ever gets. With MIC=AUTO (the default) it is turned down only
// while the sound keeps hitting the top (a car, a party), and back up slowly afterwards; the
// high-pass (cfg::kMicHighPassHz, Config.h) removes the rumble first. See audio/MicConditioner.h.
constexpr float kMicGain = 1.4f;
constexpr uint32_t kMicStartupMs = 350;       // INMP441 needs 2^18 clock cycles (~260 ms) to start
// How old the newest samples already are when the detector gets them (DMA chunks of 16 ms):
// beat times sent to the eyes are corrected by this. If the eyes land a bit late on the beat,
// raise it; early, lower it (kBounceLeadMs in Config.h is the display's part).
constexpr uint32_t kMicLatencyMs = 10;
// Voice commands (update 24): "Hey Ivy" (update 39; was "Hi ESP") + an English command, recognised on the chip (ESP-SR).
// Needs the speech models in the "model" partition (partitions_voice.csv; the upload writes them).
constexpr bool kVoiceCommands = true;
constexpr int kVoiceShift = 14;              // the microphone for speech: ×4 (12 clipped on a close voice in the test)
constexpr float kVoiceGain = 1.4f;           // update 48: +3 dB on top (behind the face plate); 1.0 = as before
constexpr float kVoiceHighPassHz = 150.0f;   // the room's rumble (it drowned quiet speech in the test recordings)
constexpr float kVoiceThreshold = 0.2f;      // how sure the recogniser must be (the test's right answers: 0.2–0.5)
constexpr uint32_t kVoiceCpuLowMhz = 160;    // "low power" while listening: 80 MHz is too slow for it

// ---------------------------------------------------------- ADS1115 -----
// Single-shot conversions, ±4.096 V range, 860 samples/s (~1.2 ms each).
// The back pad is read every 10 ms; light every 100 ms; battery every 500 ms.
constexpr uint32_t kAdsPollMs = 10;
constexpr int kAdsLightEvery = 10;
constexpr int kAdsBatteryEvery = 50;
constexpr float kAdsVdd = 3.3f;               // the LDR divider hangs from 3.3 V
constexpr float kBackTouchOnV = 2.0f;         // TTP223 output: touched ≈ 3.3 V, released ≈ 0 V
constexpr float kBackTouchOffV = 1.2f;        //   (hysteresis, so a half-connected wire can't flicker)
constexpr float kBatteryDividerRatio = 2.0f;  // 100k / 100k
constexpr float kBatteryMinPlausibleV = 2.5f; // outside 2.5..4.6 V → no battery on the divider
constexpr float kBatteryMaxPlausibleV = 4.6f;

// -------------------------------------------------------------- Clock ------
// Update 27: a clock module that lost its power is set once from the build time plus this
// (building, uploading the speech models, booting ≈ 2 min).
constexpr uint32_t kBuildToRunSec = 120;
// While the clock is unknown, a reminder on the monitor this often.
constexpr uint32_t kClockReminderMs = 30UL * 60UL * 1000UL;

// -------------------------------------------------------------- Speaker ----
// A fixed ~39 kHz PWM carrier on PIN_SPEAKER whose width follows the sound samples 16 000
// times a second.
// Update 25.2: no amplifier. The PWM switches a 2N3904 (GPIO 38 → 1k → base, emitter → GND)
// and the speaker hangs between +5 V (through a ~22 Ω resistor) and the collector; the
// speaker itself smooths the 39 kHz away. Between sounds the transistor is off: no current,
// so no hiss at all. Every sound fades the middle level (50 %) in and out.
// true = the old PAM8403 wiring: PWM → 100k / 10k / 10nF filter → amplifier input; the output
// rests at 50 % while awake and the amplifier is switched off between sounds (PIN_AMP_SHDN).
// "Classic" mode (old square wave) only works without the amplifier.
constexpr bool kSpeakerAmp = false;
constexpr uint8_t kSpeakerPwmBits = 10;
constexpr uint32_t kSpeakerCarrierHz = 39062;
constexpr uint32_t kSpeakerSampleRate = 16000;
constexpr float kSpeakerSwing = 0.95f;        // how much of the duty range the loudest sound uses
constexpr uint32_t kSpeakerRampMs = 10;       // amplifier: soft start / end of every sound (no pop)
// Transistor: how long the middle level takes to come in / go out around every sound. The
// speaker's cone moves to its middle meanwhile; slower = a softer "tuk", but a later start.
constexpr uint32_t kSpeakerMidRampMs = 25;
constexpr uint32_t kSpeakerIdleRampMs = 300;  // amplifier: glide to / from the resting level
constexpr uint32_t kSpeakerStepMs = 2;        // classic mode only
// Amplifier shutdown (PIN_AMP_SHDN): off between sounds, so its own hiss is gone completely.
// It wakes up this long before a sound (PAM8403: tens of ms, with its own pop suppression) and
// goes off again after this much silence (several sounds in a row keep it on).
constexpr uint32_t kAmpWakeMs = 40;
constexpr uint32_t kAmpOffAfterMs = 600;

// -------------------------------------------------------------- Motor ------
constexpr uint32_t kMotorPwmHz = 20000;
constexpr uint8_t kMotorPwmBits = 8;

// -------------------------------------------------------------- Intro ------
// "Hello, world" birth animation: always on the very first boot (empty memory),
// and on demand with the serial command HELLO. true = play it on every power-up.
constexpr bool kIntroEveryBoot = false;

// ------------------------------------------------------------- Camera ------
// Picture orientation. Try live with the serial commands CAMFLIP / CAMMIRROR and CAM,
// then put the values that make faces detected here.
constexpr bool kCamVFlip = false;
constexpr bool kCamHMirror = false;
// Update 48: the camera's clock (XCLK) in MHz: 20 (as always) or 10. A long ribbon cable can
// garble the picture signals at 20; 10 MHz is gentler and plenty for the small picture the
// robot uses. Try it live with CAMCLK=10 / CAMCLK=20 (until reset), then put the better one here.
constexpr int kCamXclkMhz = 20;

// --------------------------------------------------------------- Face -------
// Face detection (update 23: OFF). With the first, narrow camera lens a face at desk distance
// was bigger than the picture or cut off, and the small on-chip models rarely found it; the camera
// was used for movement only. Update 52: the wide (~112°) lens is in, so it can be tried again
// at any time with FACE=1 / FACE=0 (remembered; FACE / PERF show what it costs). This is only the
// value when nothing was ever set. On = the face features of updates 15–19 (face, copying, too close).
constexpr bool kFaceDetection = false;
constexpr int kFaceEveryNFrames = 3;          // with face detection on: on every 3rd camera frame
// Update 52.1: the voice recogniser and Wi-Fi come first. The face models load only after both
// have started, only with at least this much internal RAM free, and they are given back if less
// than kFaceKeepInternalKb is left afterwards (update 52: loaded first, they left the voice none).
// Update 53.1: they load "squeezed" (see Tasks.cpp), so they need far less than the 42 KB measured
// the normal way: 40 to try. If squeezed fails, the normal way needs Keep + NormalCost.
// Update 53.3: the face models load once, at the start, before the voice and Wi-Fi - "squeezed"
// (everything but kFaceSqueezeLeaveKb of the internal RAM held while they load, so ESP-DL puts
// in PSRAM all it can: 15 KB internal instead of 42, and as fast - update 53.2 measured both).
// Loading them later, with the voice and Wi-Fi running, once left them too little and crashed.
constexpr int kFaceSqueezeLeaveKb = 16;
constexpr int kFaceMaxCostKb = 24;       // took more internal RAM than this: given back (the voice and Wi-Fi come next)
constexpr int kFaceMinInternalKb = 70;   // FACEMODEL=MSR loads (at runtime, the normal way) only with this much free
// Which face detector (update 18): ESPDet-Pico (one stage, more accurate, also finds faces that
// are very close / cut off at the edge; ~130-200 ms) or MsrMnp (the one before, ~45-65 ms).
// If the chosen one doesn't load, the other one is used. Serial FACEMODEL=ESPDET / MSR to try.
constexpr drv::FaceModel kFaceModel = drv::FaceModel::Espdet;
// Byte order of the camera's RGB565 pixels: the OV2640 / esp32-camera deliver big-endian (the
// first byte holds red and the top of green) — the same order the grey picture for the motion
// detector is made from, and that picture looks right. (Before update 17 the order was guessed
// by trial and locked after a single hit, which could lock the wrong one.)
constexpr bool kCamRgb565LittleEndian = false;
// Face detector thresholds (Espressif's defaults): ESPDet uses the first; MSR+MNP both stages.
// Serial FACETHR=a,b to try others.
constexpr float kFaceStage1Score = 0.5f;
constexpr float kFaceStage2Score = 0.5f;

// ---------------------------------------------------------------- IMU ------
constexpr uint32_t kImuPollMs = 20;
constexpr float kImuLsbPerG = 4096.0f;        // ±8 g on both BMI160 and MPU6050
// Update 48: the accelerometer's zero error (g, IMU axes), from the calibration log (standing, on
// its back, on its right side: the offset that makes all three read exactly 1 g). Subtracted from
// every sample before anything uses it; the CAL=1 "IMU," lines still show the raw values, so a new
// calibration log can be taken any time. Set all three to 0 to switch it off.
constexpr float kImuOffsetX = 0.027f;
constexpr float kImuOffsetY = -0.023f;
constexpr float kImuOffsetZ = -0.031f;
// Update 51: the same log's standing reading. The board sits ~8 degrees tilted in the head; the
// readings are turned by that much (the smallest turn that makes standing read straight up), so
// gravity, "on its back" and "stood up" are measured from the real up. IMUCAL measures both again
// (three poses) and keeps them in flash; IMUCAL=0 comes back to these. A new robot: IMUCAL.
constexpr float kImuStandingX = 1.018f;
constexpr float kImuStandingY = -0.089f;
constexpr float kImuStandingZ = -0.149f;

// -------------------------------------------------------- Main / power -----
constexpr uint32_t kMainTickMs = 10;
constexpr uint32_t kSleepWakeMaxMs = 700;     // IMU FIFO holds ~850 ms at 200 Hz
constexpr uint32_t kSaveSoonMs = 2000;          // update 43: the birthday is saved this soon (not after 10 min)
constexpr uint32_t kSerialAwakeMs = 30000;    // update 41: serial input keeps it out of light sleep this long
constexpr uint32_t kDeepSleepCheckMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kRtcResyncMs = 10UL * 60UL * 1000UL;

// --------------------------------------------------------------- Tasks -----
constexpr uint32_t kStackSensors = 4096;
constexpr uint32_t kStackAnalog = 8192;
constexpr uint32_t kStackAds = 3072;
constexpr uint32_t kStackAudioOut = 4096;
constexpr uint32_t kStackVision = 12288;  // update 18: room for the larger face detector
// Task priorities on core 1: the main loop (robot + display) above vision (update 16).
constexpr unsigned kLoopPriority = 2;
constexpr unsigned kVisionPriority = 1;

}  // namespace fw
