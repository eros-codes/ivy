#include "app/Tasks.h"

#include <Arduino.h>

#include "app/Console.h"
#include "app/Shared.h"
#include "app/Voice.h"
#include "config/Config.h"
#include "audio/BlowDetector.h"
#include "audio/MusicDetector.h"
#include "config/FirmwareConfig.h"
#include "sensing/ImuClassifier.h"
#include "sensing/Orientation.h"
#include "vision/VisionPipeline.h"

#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_err.h>
#include <cmath>
#include <cstring>
#include <new>

#include "dl_image_jpeg.hpp"
#include "img_converters.h"
#include "drivers/face/FaceModels.h"

namespace app {

namespace {
TaskDevices dev;

// ------------------------------------------------------------ IMU (core 0) --
void sensorTask(void*) {
  static robot::ImuClassifier& classifier =  // update 45.2: PSRAM (4 KB)
      *new (psramAlloc(sizeof(robot::ImuClassifier))) robot::ImuClassifier(robot::cfg::kImuSampleRateHz);
  static drv::Accel samples[180];
  TickType_t last = xTaskGetTickCount();
  // Update 51: IMUCAL - three still poses (standing, on its back, on its side), each held still
  // for 1.5 s. The zero error and the mounting tilt come out of the three (sensing/ImuCalibration.h).
  constexpr int kStillSamples = 300;       // 1.5 s at 200 Hz
  constexpr float kStillTolG = 0.04f;      // a sample this far from the running mean: it moved, start over
  constexpr uint32_t kPoseTimeoutMs = 90000;
  int step = 0;                            // 0 idle, 1..3 the pose it waits for
  int calN = 0;
  float calSum[3] = {0, 0, 0}, poses[3][3] = {};
  uint32_t stepAt = 0;
  robot::ImuCal cal = gImuCal;
  float shakeThr = 0.0f;
  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(fw::kImuPollMs));
    if (!dev.imu) continue;
    int n;
    {
      I2cLock lock;
      n = dev.imu->readFifo(samples, 180);
    }
    if (n < 0) {  // FIFO overflowed (e.g. long sleep): start fresh
      classifier.reset();
      continue;
    }
    const uint32_t now = millis();
    if (gShakeThr.load() != shakeThr) {
      shakeThr = gShakeThr.load();
      classifier.setShakeThreshold(shakeThr);
    }
    if (gImuCalResetRequest.exchange(false)) {  // IMUCAL=0
      cal = defaultImuCal();
      gImuCal = cal;
      classifier.reset();
      gImuCalResult = 3;
    }
    if (step > 0 && gImuCalCancel.exchange(false)) {
      step = 0;
      gImuCalStep = 0;
      gImuCalResult = 4;
      classifier.reset();
    }
    if (step == 0 && gImuCalRequest.exchange(false)) {
      step = 1;
      calN = 0;
      stepAt = now;
      gImuCalStep = 1;
    }
    if (step > 0 && now - stepAt > kPoseTimeoutMs) {
      step = 0;
      gImuCalStep = 0;
      gImuCalResult = 2;
      classifier.reset();
    }
    for (int i = 0; i < n; ++i) {  // 5 ms per sample at 200 Hz
      const uint32_t t = now - static_cast<uint32_t>((n - 1 - i) * 5);
      if (step > 0) {
        // calibrating: no events (being turned over for it isn't being played with)
        const float v[3] = {samples[i].x, samples[i].y, samples[i].z};
        bool moved = false;
        for (int a = 0; a < 3 && calN > 0; ++a) moved = moved || std::fabs(v[a] - calSum[a] / calN) > kStillTolG;
        if (moved) calN = 0;
        if (calN == 0) calSum[0] = calSum[1] = calSum[2] = 0.0f;
        for (int a = 0; a < 3; ++a) calSum[a] += v[a];
        if (++calN < kStillSamples) continue;
        const float mean[3] = {calSum[0] / calN, calSum[1] / calN, calSum[2] / calN};
        calN = 0;
        // a new pose? the first one roughly upright; the others clearly turned from all before
        bool fresh = step == 1 ? mean[robot::cfg::kImuUpAxis] * robot::cfg::kImuUpSign >= 0.8f : true;
        for (int k = 0; k < step - 1; ++k) fresh = fresh && robot::angleDeg(mean, poses[k]) >= robot::kMinPoseAngleDeg + 5.0f;
        if (!fresh) continue;  // still the last pose (or not standing yet): keep waiting
        for (int a = 0; a < 3; ++a) poses[step - 1][a] = mean[a];
        if (step < 3) {
          ++step;
          gImuCalStep = step;
          stepAt = now;
          continue;
        }
        robot::ImuCal c;
        const robot::ImuCalError e =
            robot::solveThreePose(poses[0], poses[1], poses[2], robot::cfg::kImuUpAxis, robot::cfg::kImuUpSign, c);
        if (e == robot::ImuCalError::Ok) {
          cal = c;
          gImuCal = c;
          gImuCalResult = 1;
        } else {
          gImuCalResult = 10 + static_cast<int>(e);
        }
        step = 0;
        gImuCalStep = 0;
        classifier.reset();
        continue;
      }
      classifier.setMotorActive(gMotorActive.load(), t);
      robot::Event ev[4];
      // update 48/51: the zero error off and the mounting tilt turned out (the log line stays raw)
      float x, y, z;
      cal.apply(samples[i].x, samples[i].y, samples[i].z, x, y, z);
      const int k = classifier.push(x, y, z, t, ev, 4);
      for (int j = 0; j < k; ++j) postEvent(ev[j]);
      if (gCalibration.load() && (i % 4 == 0))
        Console.printf("IMU,%.3f,%.3f,%.3f,%.3f\n", samples[i].x, samples[i].y, samples[i].z, classifier.debug().lin);
    }
    gSelfMoving = classifier.moving(now);
    // Gravity direction → robot frame (gravity eyes, upside-down detection).
    float gx, gy, gz, rx, ry, rz;
    classifier.gravity(gx, gy, gz);
    robot::imuToRobotFrame(gx, gy, gz, rx, ry, rz);
    gGravityX = rx;
    gGravityY = ry;
    gGravityZ = rz;
  }
}

// ---------------- microphone (I2S) + light / battery from the ADS task (core 0) --
void analogTask(void*) {
  // Update 45.2: these two (53 KB) in PSRAM - they were the biggest things in the internal RAM.
  static robot::MusicDetector& detector = psramObject<robot::MusicDetector>();
  static robot::BlowDetector& blow = psramObject<robot::BlowDetector>();  // update 38: the birthday candles
  static int16_t pcm[512];
  static int16_t speech[512];  // the same samples for voice commands (update 24)
  detector.setInputLatencyMs(fw::kMicLatencyMs);
  bool listening = false;
  int camRhythm = -1;
  uint32_t speakerQuietAt = 0;  // update 54.1: when the speaker last played
  uint32_t lastCal = 0;
  for (;;) {
    // Light sleep handshake: ask the sampler to stop, confirm once it has.
    if (gAnalogPauseRequest.load()) {
      dev.analog->pause();
      gAnalogPaused = dev.analog->paused();
      vTaskDelay(pdMS_TO_TICKS(2));
      continue;
    }
    dev.analog->resume();
    gAnalogPaused = false;

    const robot::PowerHints h = readHints();
    const bool wantListen = h.micOn && dev.analog->hasMic();
    if (wantListen != listening) {
      dev.analog->setListening(wantListen);
      listening = wantListen;
      detector.reset();
      camRhythm = -1;
    }
    // The camera's work disturbs the microphone's supply in a steady rhythm: face detection on
    // every Nth frame made the ~160 BPM tick in the real log (8 fps / 3). When that rhythm
    // changes (nobody around → fewer frames, drowsy), tell the detector: it expects the new
    // face-detection tick at once and learns any other tick again, so it never dances to it.
    // (update 52: face detection can be switched on and off at any time - that changes it too)
    const bool faceTick = gFaceOn.load() && gFaceLoad.load() == static_cast<int>(FaceLoad::Ready);
    const int rhythm = (h.cameraOn && dev.camera != nullptr) ? h.cameraFps * 2 + (faceTick ? 1 : 0) : 0;
    if (listening && rhythm != camRhythm) {
      camRhythm = rhythm;
      float tick = 0.0f;
      if (rhythm > 0 && faceTick && fw::kFaceEveryNFrames > 0) tick = (rhythm / 2) * 60.0f / fw::kFaceEveryNFrames;
      detector.roomRhythmChanged(&tick, tick > 0.0f ? 1 : 0);
    }
    // Update 51: MIC= / VMIC= (0 = AUTO) and what holds the automatic gain still: music being
    // followed (its level is part of what the detector judges), a command being heard, and the
    // robot's own sounds (they teach it nothing about the room).
    dev.analog->setSensitivity(gMicSens.load(), gVoiceSens.load());
    // Update 54.1: its own sound = while the speaker plays (really, not by the estimate) and for a
    // second after (the room's echo, the body's ring); the vibration motor counts too (the core).
    const uint32_t nowMs = millis();
    if (gSpeakerBusy.load()) speakerQuietAt = nowMs;
    const bool ownSound = static_cast<int32_t>(gMicMuteUntil.load() + fw::kAgcOwnSoundTailMs - nowMs) > 0 ||
                          nowMs - speakerQuietAt < fw::kAgcOwnSoundTailMs;
    const size_t n = dev.analog->read(pcm, 512, 50, voice::ready() ? speech : nullptr, detector.musicOn(),
                                      voice::listening(), ownSound);
    if (listening && n > 0) voice::push(speech, n);
    gLightLevel = dev.analog->lightLevel();
    gLightAvailable = dev.analog->hasLight();
    gBatteryVolts = dev.analog->batteryVolts();
    gMicAgcDb = dev.analog->musicGainDb();
    gVoiceAgcDb = dev.analog->voiceGainDb();
    // the detectors' absolute "loud enough" limits follow the gain AUTO took away
    detector.setInputGainDb(dev.analog->musicGainDb());
    blow.setInputGainDb(dev.analog->musicGainDb());

    const uint32_t now = millis();
    // Only real changes reach the log (3 dB or more, at most every 5 s; and when it is back to normal).
    if (dev.analog->musicAgc().takeLogNote(now)) {
      const float db = dev.analog->musicGainDb();
      if (db < 0.0f) Console.printf("mic: loud here - music input turned down %.0f dB (MIC=AUTO)\n", -db);
      else Console.println("mic: back to normal sensitivity (MIC=AUTO)");
    }
    if (dev.analog->voiceAgc().takeLogNote(now)) {
      const float db = dev.analog->voiceGainDb();
      if (db < 0.0f) Console.printf("mic: loud here - voice and clap input turned down %.0f dB (VMIC=AUTO)\n", -db);
      else Console.println("mic: voice back to normal sensitivity (VMIC=AUTO)");
    }
    if (listening && n > 0) {
      uint32_t mute = gMicMuteUntil.load();
      // Update 55.2: the sudden-sound and music detector deafens like the gain does (54.1) - while
      // the speaker really plays and a second after (the body rings) - not just for the estimate.
      const uint32_t speakerTail = speakerQuietAt + fw::kAgcOwnSoundTailMs;
      if (speakerQuietAt != 0 && static_cast<int32_t>(speakerTail - mute) > 0) mute = speakerTail;
      const bool muted = static_cast<int32_t>(mute - now) > 0;
      if (muted) detector.muteUntil(mute);
      robot::Event ev[2];
      const int k = detector.push(pcm, n, now, ev, 2);
      for (int j = 0; j < k; ++j) postEvent(ev[j]);
      // Blowing: it learns the room's level all the time (never its own sounds), and listens
      // for a blow only while the candles wait for one.
      if (!muted) {
        const bool armed = gBlowArmed.load();
        if (blow.push(pcm, n, now, armed)) {
          postEvent(robot::makeEvent(robot::EventType::Blow, now));
          Console.println("blow!");
        }
        if (armed && gCalibration.load() && now - lastCal >= 200) {
          const robot::BlowDebug& b = blow.debug();
          Console.printf("BLOW,%.1f,%.1f,%.2f,%u\n", b.db, b.floorDb, b.voicing, static_cast<unsigned>(b.runMs));
        }
      }
    }

    if (gCalibration.load() && now - lastCal >= 500) {
      lastCal = now;
      const robot::MusicFeatures& f = detector.features();
      // MIC: level (dBFS), room, above room, own floor, steady share, dips (dB), notes, in tune,
      // notes/s, notes change, beat, regular, subdivision, beat bands, bpm, glide, talking,
      // close enough, mode (1 notes / 2 beat), evidence (s), music,
      // song tempo (bounce octave), drive, section vs song average (dB), high point (update 14),
      // drums busier than the song's average (update 40)
      Console.printf("MIC,%.1f,%.1f,%.1f,%.1f,%.2f,%.1f,%.2f,%.2f,%.0f,%.2f,%.2f,%.2f,%.2f,%d,%.0f,%.2f,%d,%d,%d,%.1f,%d,%.0f,%.2f,%.1f,%d,%.2f\n",
                     f.gateDb, f.floorDb, f.excessDb, f.bedDb, f.sustain, f.dipDb, f.tonal, f.inTune, f.noteBirths,
                     f.noteChange, f.periodicity, f.regularity, f.subdivision, f.beatBands, f.bpm, f.glide,
                     f.speech ? 1 : 0, f.salient ? 1 : 0, f.mode, f.evidence, detector.musicOn() ? 1 : 0,
                     f.songBpm, f.drive, f.sectionDb, f.hype ? 1 : 0, f.busy);
      Console.printf("LIGHT,%.3f\nBAT,%.3f\n", dev.analog->lightLevel(), dev.analog->batteryVolts());
      // update 51: AGC,music dB,voice dB,music "near the top" share (0..1)
      Console.printf("AGC,%.1f,%.1f,%.2f\n", dev.analog->musicGainDb(), dev.analog->voiceGainDb(),
                     dev.analog->musicAgc().hotShare());
      Console.printf("ADS,%.3f,%.3f,%.3f\n", dev.analog->adsVolts(0), dev.analog->adsVolts(1), dev.analog->adsVolts(2));
    }
  }
}

// --------------------------------------------------------- speaker (core 0) --
bool newerSoundWaiting() { return uxQueueMessagesWaiting(gSoundQueue) > 0; }

void audioOutTask(void*) {
  for (;;) {
    robot::SoundRequest req;
    if (xQueueReceive(gSoundQueue, &req, pdMS_TO_TICKS(50)) == pdTRUE) {
      gSpeakerBusy = true;
      gSpeakerResting = false;
      dev.speaker->play(req, &newerSoundWaiting);
      if (uxQueueMessagesWaiting(gSoundQueue) == 0) gSpeakerBusy = false;
      continue;
    }
    // Amplifier: glide the output down before the night's light sleep (the PWM stops while
    // the chip sleeps — at the middle level that would click on every wake-up) and back up
    // in the morning, so the first sound of the day starts at once.
    if (!fw::kSpeakerAmp || !dev.speaker->ok()) {
      gSpeakerResting = true;
      continue;
    }
    const bool night = readHints().lightSleep;
    // Amplifier power: off after a short silence (no hiss), and always before the night.
    if (dev.speaker->ampIsOn() &&
        (night || millis() - dev.speaker->lastSoundEndMs() >= fw::kAmpOffAfterMs))
      dev.speaker->ampOff();
    if (night != dev.speaker->resting()) {
      gSpeakerBusy = true;
      dev.speaker->rest(night);
      gSpeakerBusy = false;
    }
    gSpeakerResting = dev.speaker->resting() && !dev.speaker->ampIsOn();
  }
}

// ---------------------------------------------------------- camera (core 1) --
// Update 15: VisionPipeline (camera movement vs. light vs. people, one tracked person that
// combines face and movement). ~80 KB: in fast internal RAM when there is plenty left over
// (update 16), otherwise in PSRAM.
bool gVisionInternal = false;

// ---- camera diagnostics (update 17) ----
uint8_t* gDiagFrame = nullptr;  // a copy of one 320x240 RGB565 frame, in PSRAM (SNAP / FACETEST)
constexpr size_t kDiagBytes = 320 * 240 * 2;

uint8_t* diagBuffer() {
  if (!gDiagFrame) gDiagFrame = static_cast<uint8_t*>(heap_caps_malloc(kDiagBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  return gDiagFrame;
}

// SNAP: the raw frame as base64 lines, for tools/python/snap_decode.py.
void dumpFrame(const uint8_t* px, int w, int h, bool le) {
  static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  Console.printf("SNAP,%d,%d,%s\n", w, h, le ? "LE" : "BE");
  const size_t n = static_cast<size_t>(w) * h * 2;
  char line[100];
  for (size_t i = 0; i < n;) {
    int k = 0;
    for (int g = 0; g < 24 && i < n; ++g) {  // 24 groups of 3 bytes = 96 characters
      const uint32_t b0 = px[i], b1 = i + 1 < n ? px[i + 1] : 0, b2 = i + 2 < n ? px[i + 2] : 0;
      const uint32_t v = (b0 << 16) | (b1 << 8) | b2;
      line[k++] = kB64[(v >> 18) & 63];
      line[k++] = kB64[(v >> 12) & 63];
      line[k++] = i + 1 < n ? kB64[(v >> 6) & 63] : '=';
      line[k++] = i + 2 < n ? kB64[v & 63] : '=';
      i += 3;
    }
    line[k] = 0;
    Console.println(line);
  }
  Console.println("SNAPEND");
}

// FACETEST (update 18): Espressif's own test picture and the camera frame through both face
// detectors. Their picture has exactly one face; if a detector misses it, that detector is not
// working on this board. "farther" = the frame shrunk to half in the middle of grey, as if you
// sat twice as far: found there but not as-is → you were too close for this narrow lens.
bool faceTry(drv::FaceDetector& face, drv::FaceModel m, const char* input, const uint8_t* px, int w, int h,
             bool rgb888) {
  drv::FaceBox f;
  const bool found = face.detectWith(m, px, w, h, rgb888, f);
  const drv::FaceDiag& d = face.diag();
  Console.printf("FACETEST,%s,%s,%d,%.2f,%d,%.2f,%u,%.2f,%.2f,%.2f,%d\n", drv::faceModelName(m), input, d.candidates,
                 d.bestCandidate, d.faces, d.bestFace, static_cast<unsigned>(d.ms), found ? f.cx : 0.0f,
                 found ? f.cy : 0.0f, found ? f.size : 0.0f, found && f.marks ? 1 : 0);
  return found;
}

inline void put565(uint8_t* dst, uint16_t px, bool le) {
  dst[0] = static_cast<uint8_t>(le ? px & 0xFF : px >> 8);
  dst[1] = static_cast<uint8_t>(le ? px >> 8 : px & 0xFF);
}
inline uint16_t get565(const uint8_t* src, bool le) {
  return le ? static_cast<uint16_t>((src[1] << 8) | src[0]) : static_cast<uint16_t>((src[0] << 8) | src[1]);
}

void faceTest(drv::FaceDetector& face, const uint8_t* src, int w, int h, bool le) {
  uint8_t* buf = diagBuffer();
  const size_t n565 = static_cast<size_t>(w) * h * 2;
  if (!buf || n565 > kDiagBytes) {
    Console.println("FACETEST: no memory");
    return;
  }
  // Espressif's picture, decoded exactly as their example does (RGB888) ...
  dl::image::jpeg_img_t jpg;
  jpg.data = const_cast<uint8_t*>(kFaceReferenceJpg);
  jpg.data_len = kFaceReferenceJpgSize;
  dl::image::img_t ref = dl::image::sw_decode_jpeg(jpg, dl::image::DL_IMAGE_PIX_TYPE_RGB888);
  // ... and the same picture in the camera's RGB565, the way the camera frames go in.
  uint8_t* ref565 = nullptr;
  if (ref.data) {
    ref565 = static_cast<uint8_t*>(heap_caps_malloc(static_cast<size_t>(ref.width) * ref.height * 2,
                                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (ref565) {
      const uint8_t* p = static_cast<const uint8_t*>(ref.data);
      for (int i = 0; i < ref.width * ref.height; ++i) {
        const uint16_t px = static_cast<uint16_t>(((p[3 * i] >> 3) << 11) | ((p[3 * i + 1] >> 2) << 5) | (p[3 * i + 2] >> 3));
        put565(ref565 + 2 * i, px, le);
      }
    }
  } else {
    Console.println("FACETEST: could not decode the reference picture");
  }
  // The camera frame shrunk to half in the middle of grey (114, the detectors' own padding).
  const uint16_t grey = static_cast<uint16_t>(((114 >> 3) << 11) | ((114 >> 2) << 5) | (114 >> 3));
  for (int i = 0; i < w * h; ++i) put565(buf + 2 * i, grey, le);
  for (int y = 0; y < h / 2; ++y)
    for (int x = 0; x < w / 2; ++x) {
      int r = 0, g = 0, b = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const uint16_t px = get565(src + 2 * ((2 * y + dy) * w + 2 * x + dx), le);
          r += (px >> 11) & 31;
          g += (px >> 5) & 63;
          b += px & 31;
        }
      put565(buf + 2 * ((y + h / 4) * w + x + w / 4), static_cast<uint16_t>(((r / 4) << 11) | ((g / 4) << 5) | (b / 4)), le);
    }

  Console.println("FACETEST,model,input,candidates,bestCandidate,faces,bestFace,ms,cx,cy,size,points");
  for (int mi = 0; mi < 2; ++mi) {
    const drv::FaceModel m = static_cast<drv::FaceModel>(mi);
    if (!face.has(m)) {
      Console.printf("FACETEST,%s,not-loaded\n", drv::faceModelName(m));
      continue;
    }
    const bool ref888 = ref.data && faceTry(face, m, "reference-rgb888", static_cast<const uint8_t*>(ref.data), ref.width,
                                            ref.height, true);
    const bool refOk565 = ref565 && faceTry(face, m, "reference-rgb565", ref565, ref.width, ref.height, false);
    const bool cam = faceTry(face, m, "camera", src, w, h, false);
    const bool far = faceTry(face, m, "camera-farther", buf, w, h, false);
    face.setThresholds(0.3f, 0.3f);
    const bool low = faceTry(face, m, "camera-threshold-0.3", src, w, h, false);
    face.setThresholds(gFaceThr1.load(), gFaceThr2.load());
    const char* verdict;
    if (!ref888 && !refOk565) verdict = "BROKEN: misses even Espressif's own picture";
    else if (ref888 && !refOk565) verdict = "COLOUR-PATH: Espressif's picture works only as RGB888, not as camera RGB565";
    else if (cam) verdict = "OK: sees you";
    else if (far) verdict = "TOO-CLOSE: works, sees you only when shrunk - sit farther from this narrow lens";
    else if (low) verdict = "WEAK: sees you only with a low threshold";
    else verdict = "NOT-YOU: works on Espressif's picture, not on yours - send this log with a SNAP";
    Console.printf("FACETEST,verdict,%s,%s\n", drv::faceModelName(m), verdict);
  }
  if (ref.data) heap_caps_free(ref.data);
  if (ref565) heap_caps_free(ref565);
  Console.println("FACETEST,done");
}

// Update 48: what a failed camera start means, in words (esp_camera_init's error).
const char* cameraErrorText(int err) {
  switch (err) {
    case ESP_ERR_NOT_FOUND: return "the sensor doesn't answer - ribbon cable not seated, or the sensor is broken";
    case ESP_ERR_NO_MEM: return "not enough memory for the camera";
    case ESP_ERR_NOT_SUPPORTED: return "a sensor answered but its model isn't supported";
    case ESP_ERR_INVALID_STATE: return "the camera driver was still busy";
    case ESP_ERR_TIMEOUT: return "the sensor didn't send a picture in time";
    default: return "see the code";
  }
}

// Update 48/51: the live picture for the page: a 320x240 grey JPEG + the "moving" mask + where
// the person is. Only while the page is open, at most every kLiveEveryMs; the grey copy is taken
// while the camera's frame is in hand, the JPEG made after it is given back.
uint8_t* gLiveGray = nullptr;  // 320x240, PSRAM

bool liveWanted(uint32_t now, uint32_t& lastLiveAt) {
  if (now - gLiveWantedAt.load() > 2000u) return false;  // nobody is looking
  if (now - lastLiveAt < kLiveEveryMs) return false;
  if (!gLiveGray) gLiveGray = static_cast<uint8_t*>(psramAlloc(kLiveW * kLiveH));
  if (!gLiveFrame) gLiveFrame = static_cast<uint8_t*>(psramAlloc(kLiveBytes));
  if (!gLiveGray || !gLiveFrame) return false;
  lastLiveAt = now;
  return true;
}

struct JpegSink {
  uint8_t* dst;
  size_t cap, len;
  bool full;
};

size_t jpegOut(void* arg, size_t index, const void* data, size_t len) {
  JpegSink* s = static_cast<JpegSink*>(arg);
  if (index + len > s->cap) {
    s->full = true;
    return 0;
  }
  std::memcpy(s->dst + index, data, len);
  if (index + len > s->len) s->len = index + len;
  return len;
}

void publishLive(const robot::VisionPipeline& vision, uint32_t now, int rotate) {
  const robot::VisionDebug& d = vision.debug();
  const robot::VisionTarget& tg = vision.target();
  auto s8 = [](float v) {
    const float c = v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v);
    return static_cast<uint8_t>(static_cast<int8_t>(c * 127.0f));
  };
  gLiveSeq.fetch_add(1);  // odd: being written
  uint8_t* h = gLiveFrame;
  JpegSink sink{h + kLiveHeader + kLiveMaskW * kLiveMaskH, kLiveJpegMax, 0, false};
  const bool ok = fmt2jpg_cb(gLiveGray, kLiveW * kLiveH, kLiveW, kLiveH, PIXFORMAT_GRAYSCALE, 72, jpegOut, &sink) &&
                  !sink.full && sink.len > 0;
  if (!ok) {
    gLiveLen = 0;
    gLiveSeq.fetch_add(1);
    return;
  }
  h[0] = 'I';
  h[1] = 'V';
  h[2] = 'Y';
  h[3] = '2';
  h[4] = static_cast<uint8_t>((tg.valid ? 1 : 0) | (tg.fromFace ? 2 : 0) | (d.ego ? 4 : 0) | (d.suppressed ? 8 : 0) |
                              (d.lighting ? 16 : 0));
  h[5] = s8(tg.valid ? tg.x : 0.0f);
  h[6] = s8(tg.valid ? tg.y : 0.0f);
  h[7] = static_cast<uint8_t>(d.blobs < 0 ? 0 : (d.blobs > 255 ? 255 : d.blobs));
  h[8] = static_cast<uint8_t>(d.changedRatio * 255.0f);
  h[9] = static_cast<uint8_t>(vision.peekaboo().state());
  h[10] = static_cast<uint8_t>(rotate == 90 ? 1 : (rotate == -90 ? 2 : 0));
  h[11] = 0;
  std::memcpy(h + 12, &now, 4);
  std::memcpy(h + kLiveHeader, vision.changedMask(), kLiveMaskW * kLiveMaskH);
  gLiveLen = static_cast<uint32_t>(kLiveHeader + kLiveMaskW * kLiveMaskH + sink.len);
  gLiveSeq.fetch_add(1);  // even: ready
}

// Update 53.1: set while the face models load; still set at the next start = that load crashed.
RTC_NOINIT_ATTR uint32_t gFaceLoadingMark;
RTC_NOINIT_ATTR uint32_t gFaceLoadingStep;  // 53.3: which step it was in
constexpr uint32_t kFaceLoadingMagic = 0xFACE0531u;

robot::VisionPipeline* makeVision() {
  constexpr size_t kKeepFree = 48 * 1024;  // for the drivers' own buffers
  void* mem = nullptr;
  // Update 45.5: with Wi-Fi always in PSRAM - in internal RAM it left the camera's DMA buffer no room.
  if (!fw::kWifi &&
      heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >= sizeof(robot::VisionPipeline) + kKeepFree) {
    mem = heap_caps_malloc(sizeof(robot::VisionPipeline), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    gVisionInternal = mem != nullptr;
  }
  if (!mem) mem = heap_caps_malloc(sizeof(robot::VisionPipeline), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = heap_caps_malloc(sizeof(robot::VisionPipeline), MALLOC_CAP_8BIT);
  return mem ? new (mem) robot::VisionPipeline() : nullptr;
}

void visionTask(void*) {
  static robot::VisionPipeline* vision = makeVision();
  static uint8_t* const gray = static_cast<uint8_t*>(psramAlloc(160 * 120));  // update 45.2: PSRAM (19 KB)
  constexpr int kMaxCameraFailures = 3;
  uint32_t lastFail = 0;
  int failures = 0;
  uint32_t frameNo = 0;
  uint32_t nextFrameAt = 0, lastPeriod = 0;
  if (!vision) {
    Console.printf("vision: out of memory — running without the camera\n");
    vTaskDelete(nullptr);
    return;
  }
  // Update 52: the face models; update 53.1: loaded "squeezed" - the internal RAM is held (all but
  // kFaceSqueezeLeaveKb) while they load, so ESP-DL puts in PSRAM whatever it only *prefers* to have
  // in internal RAM. Update 53.3: once, at the start, before the voice and Wi-Fi (main waits): with
  // them running, a second load left them too little and crashed (update 53.2's FACELOAD=16).
  // Each step is marked in RTC memory: a crash shows at the next start where it happened.
  auto loadFace = [&]() {
    const size_t in0 = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t ps0 = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    gFaceLoad = static_cast<int>(FaceLoad::Loading);
    gFaceLoadingMark = kFaceLoadingMagic;  // a crash from here on: not again at the next start
    gFaceLoadingStep = 1;                  // 1: holding the internal RAM
    const uint32_t t0 = millis();
    void* hold[24] = {};
    int holds = 0;
    const size_t leave = static_cast<size_t>(fw::kFaceSqueezeLeaveKb) * 1024;
    while (holds < 24) {
      const size_t freeB = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      if (freeB <= leave + 1024) break;
      size_t want = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      if (want > freeB - leave) want = freeB - leave;
      void* p = nullptr;
      while (want >= 512 && !(p = heap_caps_malloc(want & ~size_t(15), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT))) want /= 2;
      if (!p) break;  // only crumbs left
      hold[holds++] = p;
    }
    // The models are made of many small parts; normally anything under 4 KB goes to internal RAM.
    // While they load, even small parts go to PSRAM (update 52.1: from 16 bytes up).
    gFaceLoadingStep = 2;  // 2: loading
    heap_caps_malloc_extmem_enable(16);
    const bool faceOk = dev.face->begin();
    heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
    gFaceLoadingStep = 3;  // 3: giving the held RAM back
    for (int i = 0; i < holds; ++i) heap_caps_free(hold[i]);
    gFaceLoadingStep = 0;
    gFaceLoadingMark = 0;
    const size_t in1 = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t ps1 = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    gFaceLoadInternalKb = in0 > in1 ? static_cast<int>((in0 - in1) / 1024) : 0;
    gFaceLoadPsramKb = ps0 > ps1 ? static_cast<int>((ps0 - ps1) / 1024) : 0;
    Console.printf("face detector %s (%lu ms; took %d KB internal RAM, %d KB PSRAM; ESPDet %d KB, MNP %d KB internal)\n",
                   faceOk ? "ready, squeezed" : "failed to load (motion only)", static_cast<unsigned long>(millis() - t0),
                   gFaceLoadInternalKb.load(), gFaceLoadPsramKb.load(), dev.face->espdetInternalKb(), dev.face->mnpInternalKb());
    dev.face->setLittleEndian(fw::kCamRgb565LittleEndian);
    gFaceThr1 = fw::kFaceStage1Score;
    gFaceThr2 = fw::kFaceStage2Score;
    dev.face->setThresholds(fw::kFaceStage1Score, fw::kFaceStage2Score);
    dev.face->setModel(fw::kFaceModel);
    if (dev.face->ok()) gFaceModel = static_cast<int>(dev.face->model());
    if (dev.face->ok() && gFaceLoadInternalKb.load() > fw::kFaceMaxCostKb) {  // the voice and Wi-Fi come next
      dev.face->end();
      Console.printf("face detection: given back - it took %d KB internal RAM (at most %d: the voice and Wi-Fi come next)\n",
                     gFaceLoadInternalKb.load(), fw::kFaceMaxCostKb);
      gFaceLoad = static_cast<int>(FaceLoad::NoRoom);
      return;
    }
    gFaceLoad = static_cast<int>(dev.face->ok() ? FaceLoad::Ready : FaceLoad::Failed);
  };
  // Update 53.1: the last load never finished (a crash while loading): not again automatically.
  if (gFaceLoadingMark == kFaceLoadingMagic) {
    static const char* const kStep[] = {"?", "holding the internal RAM", "loading", "giving the RAM back"};
    const uint32_t step = gFaceLoadingStep < 4 ? gFaceLoadingStep : 0;
    gFaceLoadingMark = 0;
    gFaceLoadingStep = 0;
    gFaceLoad = static_cast<int>(FaceLoad::Failed);
    Console.printf("face detection: the robot restarted while it was loading last time (step: %s) - not loading it now "
                   "(RESTART tries again)\n", kStep[step]);
  }
  // Update 53.2: the usual mouth width of the last person (kept in the flash by the main loop -
  // this task's stack is in PSRAM, it must not touch the flash): a smile on arrival is seen too.
  vision->mimic().remember(gSmileUsual.load());
  if (gSmileUsual.load() > 0.0f) Console.printf("face copy: usual mouth width remembered (%.2f)\n", gSmileUsual.load());
  bool faceWasOn = false;
  uint64_t faceSumUs = 0;
  uint32_t faceN = 0, faceHitsN = 0, faceMaxUs = 0, faceWindowAt = millis();
  // With a motion sensor, only it says when the camera moves (update 17).
  vision->setImageEgo(dev.imu == nullptr);
  Console.printf("vision: %u bytes in %s RAM\n", static_cast<unsigned>(sizeof(robot::VisionPipeline)),
                 gVisionInternal ? "internal" : "PSRAM");
  if (!dev.face || !gFaceOn.load()) Console.println("vision: movement only (face detection off: FACE=1 + RESTART to try it)");
  printMemory();
  uint32_t perfAt = millis(), perfFrames = gDisplayFrames.load();
  gCamVFlip = fw::kCamVFlip;
  gCamHMirror = fw::kCamHMirror;
  bool vflip = fw::kCamVFlip, hmirror = fw::kCamHMirror;
  dev.camera->setOrientation(vflip, hmirror);
  dev.camera->setXclkMhz(gCamClkMhz.load());
  uint32_t faceStatAt = millis();
  int rotate = gCamRotate.load();
  // Update 52.1: the camera is turned (ROTATE): the face detector gets the turned picture too —
  // the same middle part the motion detector sees (update 52 gave it the picture lying on its
  // side, and the models only find upright faces).
  uint8_t* faceTurned = nullptr;
  auto facePicture = [&](const uint8_t* rgb, int w, int h, int& outW, int& outH) -> const uint8_t* {
    outW = w;
    outH = h;
    if (rotate != 90 && rotate != -90) return rgb;
    if (!faceTurned) faceTurned = static_cast<uint8_t*>(heap_caps_malloc(240 * 180 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!faceTurned) return rgb;
    drv::CameraInput::turnRgb565(rgb, w, h, faceTurned, rotate);
    outW = 240;
    outH = 180;
    return faceTurned;
  };
  uint32_t lastLiveAt = 0;
  for (;;) {
    if (gCamVFlip.load() != vflip || gCamHMirror.load() != hmirror) {
      vflip = gCamVFlip.load();
      hmirror = gCamHMirror.load();
      dev.camera->setOrientation(vflip, hmirror);
      vision->reset();
    }
    if (gCamRotate.load() != rotate) {  // ROTATE: the old picture isn't comparable any more
      rotate = gCamRotate.load();
      vision->reset();
    }
    if (gCamClkChanged.exchange(false)) {  // update 48: CAMCLK=10/20 - start again with the new clock
      dev.camera->setXclkMhz(gCamClkMhz.load());
      if (dev.camera->running()) dev.camera->stop();
      failures = 0;
      lastFail = 0;
      vision->reset();
    }
    const robot::PowerHints h = readHints();
    const uint32_t now = millis();
    robot::Event ev[8];
    int k = vision->update(now, ev, 8);
    for (int j = 0; j < k; ++j) postEvent(ev[j]);
    if (gAeChanged.exchange(false)) dev.camera->setAeLevel(gAeLevel.load());
    // Update 52: FACE=1 / FACE=0 at any time.
    const bool faceOn = dev.face && gFaceOn.load();
    gSmileUsualNow = vision->mimic().rememberNow();  // (saved by the main loop, 53.2)
    // Update 53.3: the models load at the start only (main asks, before the voice and Wi-Fi).
    if (gFaceBootLoad.exchange(false)) {
      if (faceOn && gFaceLoad.load() == static_cast<int>(FaceLoad::NotLoaded)) loadFace();
      gFaceBootDone = true;
      printMemory();
    }
    if (faceWasOn && !faceOn) vision->reset();  // the last face seen is not there any more
    faceWasOn = faceOn;
    if (now - faceWindowAt >= 10000) {  // FACE / PERF: what one detection costs, over 10 s
      gFaceAvgUs = faceN ? static_cast<uint32_t>(faceSumUs / faceN) : 0;
      gFaceMaxUs = faceMaxUs;
      gFaceTriesPerS = faceN * 1000.0f / (now - faceWindowAt);
      gFaceHitShare = faceN ? static_cast<float>(faceHitsN) / faceN : 0.0f;
      faceSumUs = 0;
      faceN = faceHitsN = faceMaxUs = 0;
      faceWindowAt = now;
    }
    if (gFaceThrChanged.exchange(false) && dev.face && dev.face->ok())
      dev.face->setThresholds(gFaceThr1.load(), gFaceThr2.load());
    const int wantModel = gFaceModelRequest.exchange(-1);
    if (wantModel >= 0 && dev.face) {
      // (update 52.1) MSR loads only now - and only with room for it in the internal RAM
      const bool needsLoad = wantModel == static_cast<int>(drv::FaceModel::MsrMnp) && !dev.face->has(drv::FaceModel::MsrMnp);
      const size_t freeIn = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      if (needsLoad && (gFaceLoad.load() != static_cast<int>(FaceLoad::Ready) ||
                        freeIn < static_cast<size_t>(gFaceMinKb.load()) * 1024)) {
        Console.printf("face detector: MSR not loaded - %u KB internal RAM free, it needs %d (or FACE=1 first)\n",
                       static_cast<unsigned>(freeIn / 1024), gFaceMinKb.load());
      } else {
        heap_caps_malloc_extmem_enable(16);
        dev.face->setModel(static_cast<drv::FaceModel>(wantModel));
        heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
      }
      gFaceModel = dev.face->ok() ? static_cast<int>(dev.face->model()) : -1;
      if (dev.face->ok() && dev.face->model() != static_cast<drv::FaceModel>(wantModel))
        Console.printf("face detector: %s is not available, staying with %s\n",
                       drv::faceModelName(static_cast<drv::FaceModel>(wantModel)), drv::faceModelName(dev.face->model()));
    }
    if (gCalibration.load() && dev.face && now - faceStatAt >= 2000) {
      // FACESTAT: tries, faces found, what the detector saw on the last try, which detector
      const drv::FaceDiag& d = dev.face->diag();
      Console.printf("FACESTAT,%u,%u,%d,%.2f,%d,%.2f,%u,%s\n", static_cast<unsigned>(gFaceTries.load()),
                     static_cast<unsigned>(gFaceHits.load()), d.candidates, d.bestCandidate, d.faces, d.bestFace,
                     static_cast<unsigned>(d.ms), drv::faceModelName(dev.face->model()));
      faceStatAt = now;
    }
    if (now - perfAt >= 1000) {  // PERF: display frames per second, ms of the last vision / face step
      const uint32_t frames = gDisplayFrames.load();
      gDisplayFps = (frames - perfFrames) * 1000.0f / (now - perfAt);
      if (gCalibration.load())
        Console.printf("PERF,%.1f,%.1f,%.1f,%d\n", (frames - perfFrames) * 1000.0f / (now - perfAt),
                       gVisionUs.load() / 1000.0f, gFaceUs.load() / 1000.0f, gVisionInternal ? 1 : 0);
      perfAt = now;
      perfFrames = frames;
    }

    if (!h.cameraOn || h.cameraFps == 0) {
      if (gCamState.load() == static_cast<int>(CamState::Running)) gCamState = static_cast<int>(CamState::Off);
      if (dev.camera->running()) {
        dev.camera->stop();
        vision->reset();
      }
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    if (!dev.camera->running()) {
      // Update 45.5: after the first tries, once a minute (not "until reset"): a camera that couldn't
      // get its memory in the morning gets another chance when it's free.
      const uint32_t wait = failures >= kMaxCameraFailures ? 60000u : 5000u;
      if (lastFail != 0 && now - lastFail < wait) {
        vTaskDelay(pdMS_TO_TICKS(500));  // waiting to retry: the robot runs without vision meanwhile
        continue;
      }
      if (!dev.camera->start()) {
        lastFail = now;
        ++failures;
        const int err = dev.camera->lastError();
        gCamLastErr = err;
        gCamState = static_cast<int>(CamState::Failing);
        // Update 48: the real reason (the driver's error code), the clock, and the memory.
        Console.printf("camera: init failed (%d) - %s [%s 0x%x] (XCLK %d MHz, largest DMA block %u KB)%s\n", failures,
                       cameraErrorText(err), esp_err_to_name(err), err, dev.camera->xclkMhz(),
                       static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024),
                       failures >= kMaxCameraFailures ? "; trying again every minute" : "");
        continue;
      }
      if (failures > 0 || gCamPid.load() == 0)
        Console.printf("camera: %s (PID 0x%x) running, XCLK %d MHz%s\n", dev.camera->sensorName(), dev.camera->sensorPid(),
                       dev.camera->xclkMhz(), failures > 0 ? " (after the failed tries)" : "");
      gCamPid = dev.camera->sensorPid();
      gCamLastErr = 0;
      gCamState = static_cast<int>(CamState::Running);
      failures = 0;
      vision->reset();  // a fresh start: the last frame is from another time
    }
    const uint32_t t0 = millis();
    bool liveTaken = false;
    dev.camera->withFrame([&](const uint8_t* rgb, int w, int h) {
      const bool le = dev.face && dev.face->littleEndian();
      drv::CameraInput::toGray160(rgb, w, h, gray, le, rotate);
      if (gSnapRequest.load()) {  // serial command CAM: 40x30 blocks, contrast stretched
        uint8_t lo = 255, hi = 0;
        for (int by = 0; by < kSnapH; ++by)
          for (int bx = 0; bx < kSnapW; ++bx) {
            int sum = 0;
            for (int y = 0; y < 4; ++y)
              for (int x = 0; x < 4; ++x) sum += gray[(by * 4 + y) * 160 + bx * 4 + x];
            const uint8_t v = static_cast<uint8_t>(sum / 16);
            gSnap[by * kSnapW + bx] = v;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
          }
        const int span = hi > lo ? hi - lo : 1;
        for (uint8_t& v : gSnap) v = static_cast<uint8_t>((v - lo) * 255 / span);
        gSnapRequest = false;
        gSnapReady = true;
      }
      // The room light (LDR): peekaboo tells a hand on the camera from the lights going off.
      vision->setRoomLight(gLightAvailable.load() ? gLightLevel.load() : -1.0f);
      // The robot knows when it moves itself (IMU, the vibration motor): the camera moves too.
      const bool selfMoving = gSelfMoving.load() || gMotorActive.load();
      const uint32_t v0 = micros();
      k = vision->processFrame(gray, millis(), selfMoving, ev, 8);
      gVisionUs = micros() - v0;
      // update 51: the page's camera view - the full-size grey picture, only while it is open
      if (liveWanted(millis(), lastLiveAt)) {
        drv::CameraInput::toGray320(rgb, w, h, gLiveGray, le, rotate);
        liveTaken = true;
      }
      for (int j = 0; j < k; ++j) postEvent(ev[j]);
      const robot::VisionDebug& d = vision->debug();
      if (gCalibration.load()) {
        const robot::VisionTarget& tg = vision->target();
        // changed share, camera shift x/y (px), camera moved, ignored, light, blobs, person x/y, from face
        // update 19: + peekaboo state (0 watching, 1 covered, 2 hiding), share changed vs. before
        Console.printf("MOTION,%.3f,%.2f,%.2f,%d,%d,%d,%d,%.2f,%.2f,%d,%d,%.2f\n", d.changedRatio, d.shiftX, d.shiftY,
                       d.ego ? 1 : 0, d.suppressed ? 1 : 0, d.lighting ? 1 : 0, d.blobs, tg.valid ? tg.x : 0.0f,
                       tg.valid ? tg.y : 0.0f, tg.valid ? (tg.fromFace ? 1 : 2) : 0,
                       static_cast<int>(vision->peekaboo().state()), vision->peekaboo().changedShare());
      }

      // Where is the face? (only WHERE — nothing is stored, nobody is recognised)
      if (fw::kFaceEveryNFrames > 0 && faceOn && dev.face->ok() && ++frameNo % fw::kFaceEveryNFrames == 0) {
        drv::FaceBox f;
        const uint32_t t = millis();
        ++gFaceTries;
        const uint32_t f0 = micros();
        int faceW = w, faceH = h;
        const uint8_t* facePx = facePicture(rgb, w, h, faceW, faceH);
        const bool found = dev.face->detect(facePx, faceW, faceH, f);
        gFaceUs = micros() - f0;
        if (found) ++gFaceHits;
        faceSumUs += gFaceUs.load();
        ++faceN;
        faceHitsN += found ? 1 : 0;
        if (gFaceUs.load() > faceMaxUs) faceMaxUs = gFaceUs.load();
        robot::FaceObs o;
        o.cx = f.cx;
        o.cy = f.cy;
        o.size = f.size;
        o.score = f.score;
        o.marks = f.marks;
        for (int m = 0; m < 5; ++m) {
          o.mx[m] = f.mx[m];
          o.my[m] = f.my[m];
        }
        k = vision->onFaces(&o, found ? 1 : 0, t, ev, 8);
        for (int j = 0; j < k; ++j) postEvent(ev[j]);
        if (found && gCalibration.load()) {
          // FACE: where, how big, how sure; then (update 19) what is copied: tilt, turn, up/down,
          // smiling, and the mouth width / eye distance now vs. this person's usual
          const robot::MimicPose& mp = vision->mimic().pose();
          Console.printf("FACE,%.2f,%.2f,%.2f,%.2f,%d,%.2f,%.2f,%.2f,%d,%.2f,%.2f\n", f.cx, f.cy, f.size, f.score,
                         f.marks ? 1 : 0, mp.roll, mp.yaw, mp.pitch, vision->mimic().smiling() ? 1 : 0,
                         vision->mimic().smileRatio(), vision->mimic().smileUsual());
        }
      }
    });
    if (liveTaken) publishLive(*vision, millis(), rotate);  // the JPEG, with the frame given back
    // Diagnostics on request (serial SNAP / FACETEST): one frame, copied, then examined.
    if ((gRawSnapRequest.load() || gFaceTestRequest.load()) && dev.camera->running()) {
      const bool snap = gRawSnapRequest.exchange(false);
      const bool test = gFaceTestRequest.exchange(false);
      const bool cal = gCalibration.exchange(false);  // no sensor lines in the middle of it
      dev.camera->withFrame([&](const uint8_t* rgb, int w, int h) {
        const bool le = fw::kCamRgb565LittleEndian;
        if (snap) dumpFrame(rgb, w, h, le);
        int faceW = w, faceH = h;
        const uint8_t* facePx = test ? facePicture(rgb, w, h, faceW, faceH) : rgb;
        if (test && faceOn && dev.face->ok()) faceTest(*dev.face, facePx, faceW, faceH, le);
        else if (test)
          Console.println(faceOn ? "FACETEST: face detector not available" : "FACETEST: face detection is off (FACE=1)");
      });
      gCalibration = cal;
    }
    // Fixed rate (update 18): a slow face-detection frame is made up by the next ones, so face
    // detection still starts on a steady beat (every kFaceEveryNFrames periods) — the rhythm the
    // microphone was told about above, now that ESPDet takes longer than one frame period.
    const int fpsAsked = gCamFps.load();  // FPS=n replaces the awake rates
    const uint32_t fps = (fpsAsked > 0 && h.cameraFps >= robot::cfg::kCameraFpsLowPower) ? fpsAsked : h.cameraFps;
    const uint32_t period = 1000u / fps;
    if (period != lastPeriod || static_cast<int32_t>(t0 - nextFrameAt) > static_cast<int32_t>(2 * period)) nextFrameAt = t0;
    lastPeriod = period;
    nextFrameAt += period;
    const int32_t wait = static_cast<int32_t>(nextFrameAt - millis());
    vTaskDelay(pdMS_TO_TICKS(wait > 0 ? wait : 1));
  }
}
}  // namespace

void startTasks(const TaskDevices& d) {
  dev = d;
  {  // the saved camera rotation: read here, a task with its stack in PSRAM can't read the flash
    Preferences p;
    if (p.begin("camera", true)) {
      const int r = p.getInt("rotate", 0);
      gCamRotate = (r == 90 || r == -90) ? r : 0;
      p.end();
    }
  }
  loadImuCal();   // update 51: IMUCAL's three-pose numbers, if it was ever run
  loadFaceOn();   // update 52: FACE=1 / FACE=0
  loadSmileUsual();  // update 53.2
  loadCamGreet();  // update 52.4: GREET=1/0
  loadMicSens();  // update 50/51
  {
    const float m = gMicSens.load(), v = gVoiceSens.load();
    if (m > kMicSensAuto || v > kMicSensAuto)
      Console.printf("  microphone: music %s, voice %s (MIC=AUTO / VMIC=AUTO for automatic)\n",
                     m > kMicSensAuto ? String(m, 2).c_str() : "AUTO", v > kMicSensAuto ? String(v, 2).c_str() : "AUTO");
  }
  startTaskPsramStack(sensorTask, "imu", fw::kStackSensors, 4, 0);  // update 45: stack in PSRAM
  xTaskCreatePinnedToCore(audioOutTask, "spk", fw::kStackAudioOut, nullptr, 5, nullptr, 0);
  // Update 45: these stacks in PSRAM - they never write the flash; the internal RAM they leave is
  // what Wi-Fi needs. The speaker's (its timing matters most) stays internal.
  startTaskPsramStack(analogTask, "adc", fw::kStackAnalog, 3, 0);
  startTaskPsramStack(visionTask, "cam", fw::kStackVision, fw::kVisionPriority, 1);
}

}  // namespace app
