#include "app/SerialConsole.h"

#include "behavior/Emotions.h"

#include <Arduino.h>
#include <Preferences.h>

#include <Wire.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "app/Console.h"
#include "app/Net.h"
#include "app/Shared.h"
#include "app/Voice.h"
#include "voice/VoiceCommands.h"
#include "util/Jalali.h"
#include "config/Config.h"
#include "config/FirmwareConfig.h"

namespace app {

namespace {
// Update 51: MIC / VMIC - AUTO (and how much it has turned down right now) or the fixed value.
void printMic() {
  auto one = [](const char* name, float sens, float db) {
    if (sens <= kMicSensAuto) Console.printf("  %-5s AUTO, now %s%.0f dB\n", name, db < 0.0f ? "" : "+", db);
    else Console.printf("  %-5s fixed %.2f (1 = normal; %s=AUTO for automatic)\n", name, sens, name);
  };
  Console.println("microphone:");
  one("MIC", gMicSens.load(), gMicAgcDb.load());
  one("VMIC", gVoiceSens.load(), gVoiceAgcDb.load());
}

// Update 52: face detection - on or off, loaded, and what it costs (the camera task measures it).
void printFace() {
  const int load = gFaceLoad.load();
  const char* state = load == static_cast<int>(FaceLoad::Ready)     ? "loaded"
                      : load == static_cast<int>(FaceLoad::Loading) ? "loading"
                      : load == static_cast<int>(FaceLoad::Failed)  ? "FAILED to load"
                      : load == static_cast<int>(FaceLoad::NoRoom)  ? "not loaded: it took too much internal RAM (RESTART tries again)"
                                                                    : "not loaded yet";
  Console.printf("face detection: %s, models %s", gFaceOn.load() ? "ON" : "OFF", state);
  if (load == static_cast<int>(FaceLoad::Ready))
    Console.printf(" (%s; took %d KB internal RAM, %d KB PSRAM)", gFaceModel.load() == 0 ? "ESPDet-Pico" : "MSR+MNP",
                   gFaceLoadInternalKb.load(), gFaceLoadPsramKb.load());
  Console.println();
  if (gFaceOn.load() && load == static_cast<int>(FaceLoad::Ready)) {
    Console.printf("  last 10 s: %.1f tries/s, one takes %.0f ms on average (at most %.0f ms), a face in %.0f%% of them\n",
                   gFaceTriesPerS.load(), gFaceAvgUs.load() / 1000.0f, gFaceMaxUs.load() / 1000.0f, gFaceHitShare.load() * 100.0f);
    if (gFaceTriesPerS.load() == 0.0f) Console.println("  (no tries: the camera is off - nobody in front of it, or the robot is asleep)");
  }
}

// Update 52: PERF - the robot's work right now, to see what face detection takes from the rest.
void printPerf() {
  Console.printf("screen: %.1f frames/s; camera: %s, one frame's motion step %.1f ms\n", gDisplayFps.load(),
                 gCamState.load() == static_cast<int>(CamState::Running) ? "running" : "off", gVisionUs.load() / 1000.0f);
  printFace();
  printMemory();
  voice::printStatus();
}
}  // namespace

void SerialConsole::printHelp() {
  Console.println("commands (upper or lower case):");
  Console.println("  T=YYYY-MM-DD HH:MM:SS   set the clock");
  Console.println("  BDAY | BDAY=8-11 | BDAY=0  the birthday, Persian calendar month-day / set it / forget it");
  Console.println("  PARTY | BLOW            the birthday party now / a fake blow on the candles");
  Console.println("  WIN                     the \"we won!\" show (23 s; holding the head ends it)");
  Console.println("  CAL=1 / CAL=0           stream raw sensor values / stop");
  Console.println("  STATUS | MEMORY | FORGET | NOSLEEP=1 | NOSLEEP=0");
  Console.println("  GREET=1 / GREET=0       a hello for whoever the camera sees showing up: on / off (remembered)");
  Console.println("  LIFT=1 / LIFT=0         \"0o0\" when picked up, relief when set down: on / off (remembered)");
  Console.println("  tests: LIGHT=0..1 | LIGHT=AUTO | SLEPT=hours | IDLE=minutes | TESTMODE=1/0 | UNHEARD");
  Console.println("  SLEEPLOG                the night: state, light, clock, why awake - every 10 min");
  Console.println("  TAP | PET               fake touch (face + sound + motor without the TTP223s)");
  Console.println("  HELLO                   replay the birth animation");
  Console.println("  SOLO | HICCUP | CLAP    its own hobby now / a hiccup bout / fake loud sound");
  Console.println("  SONG                    the song now (as after \"Hey Ivy\" + two claps)");
  Console.println("  MEAL | MEAL=B|L|D       a meal now (next in turn / breakfast / lunch / dinner)");
  Console.println("  BATH | ROUTINE          a bath now / today's meal and bath times");
  Console.println("  CAM                     camera picture as text + face detector stats");
  Console.println("  CAMFLIP | CAMMIRROR     turn the camera picture upside down / mirror it (until reset)");
  Console.println("  FPS=1..25 | FPS=0       camera frames per second while awake (until reset) / the normal ones");
  Console.println("  IMUCAL | IMUCAL=0       calibrate the accelerometer: 3 poses, it tells you which (remembered) / back to default");
  Console.println("  IMUCAL=STOP             stop a calibration half way");
  Console.println("  SHAKE | SHAKE=0.35     how strong a gentle shake must be, g (until reset; SHAKE=0 = normal)");
  Console.println("  MIC | MIC=AUTO | MIC=1.5   microphone for music, loud sounds, blowing: AUTO (normal, turned down");
  Console.println("                           only while it's too loud) or a fixed sensitivity 0.5..4, 1 = normal (remembered)");
  Console.println("  VMIC | VMIC=AUTO | =1.5  the same for voice commands and claps");
  Console.println("  ROTATE 90 | -90 | 0     turn the camera picture clockwise / counter-clockwise / not (remembered)");
  Console.println("  CAMCLK=10 | CAMCLK=20   camera clock in MHz; 10 can help a long ribbon cable (until reset)");
  Console.println("  SAY: text               show the text on the screen for a few seconds (English; SAY: alone ends it)");
  Console.println("  SNAP                    the raw camera frame as text (tools/python/snap_decode.py makes a picture)");
  Console.println("  FACE | FACE=1 | FACE=0   face detection: what it costs / on / off (remembered; on: copies tilt and smile)");
  Console.println("  FACEMIN=70              FACEMODEL=MSR loads only with this many KB of internal RAM free (until reset)");
  Console.println("  PERF                    what the robot's work costs right now: screen, camera, face detection, memory");
  Console.println("  FACETEST                Espressif's test picture + one camera frame through both face detectors (sit in front first)");
  Console.println("  AE=-2..2                camera exposure: darker .. brighter (until reset)");
  Console.println("  FACETHR=0.5,0.5         face detector score thresholds, stage 1 and 2 (until reset)");
  Console.println("  FACEMODEL=ESPDET / MSR  which face detector (until reset)");
  Console.println("  EMO                     the feelings now: joy, love, hurt, sad, lonely, fear, excited (and bars on the page)");
  Console.println("  MEM | MEM=0             free memory (internal RAM, PSRAM) and the lowest since... / watch from now");
  Console.println("  SOUNDS                  play every sound once, with its name");
  Console.println("  LOUD=0.5                loudest sound as a share of the full swing, 0.02..1 (until reset)");
  Console.println("  SOUND=SMOOTH | CLASSIC  smooth sound / the old square wave");
  Console.println("  I2C                     which parts answer on SDA/SCL, at which address");
  Console.println("  BUZZ                    vibration motor at full power for 1 s (wiring test)");
  Console.println("  VOICE | VOICELIST       voice commands: what it heard so far / every phrase it knows");
  Console.println("  VTHR=0.2                how sure a voice command must be, 0.05..0.95 (until reset)");
  net::printHelp();
}

void SerialConsole::printSnapshot() {
  static const char kShades[] = " .:-=+*#%@";
  Console.println("camera (40x30, top of the picture first):");
  for (int y = 0; y < kSnapH; ++y) {
    char row[kSnapW + 3];
    for (int x = 0; x < kSnapW; ++x) row[x] = kShades[gSnap[y * kSnapW + x] * 9 / 255];
    row[kSnapW] = '|';
    row[kSnapW + 1] = 0;
    Console.printf("  |%s\n", row);
  }
  const int model = gFaceModel.load();
  Console.printf("face detector: %u tries, %u faces, model %s, flip=%d mirror=%d, exposure %d\n",
                 static_cast<unsigned>(gFaceTries.load()), static_cast<unsigned>(gFaceHits.load()),
                 model < 0 ? "-" : drv::faceModelName(static_cast<drv::FaceModel>(model)), gCamVFlip.load() ? 1 : 0,
                 gCamHMirror.load() ? 1 : 0, gAeLevel.load());
}

void SerialConsole::scanI2c() {
  int found = 0;
  bool at48 = false, at68 = false, at69 = false;
  uint8_t id68 = 0, id69 = 0;
  Console.println("I2C scan (SDA 41, SCL 40):");
  {
    I2cLock lock;
    for (uint8_t a = 1; a < 127; ++a) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() != 0) continue;
      ++found;
      const char* what = "?";
      switch (a) {
        case 0x3C: case 0x3D: what = "OLED"; break;
        case 0x48: what = "ADS1115 (light A0, battery A1, back pad A2)"; break;
        case 0x49: case 0x4A: case 0x4B: what = "ADS1115 with ADDR not on GND (must be 0x48: ADDR -> GND)"; break;
        case 0x57: what = "EEPROM on the DS3231 clock board"; break;
        case 0x68: what = "DS3231 clock (or BMI160 / MPU6050 with SAO/AD0 -> GND)"; at68 = true; break;
        case 0x69: what = "BMI160 / MPU6050 (SAO/AD0 -> 3.3V)"; at69 = true; break;
        default: break;
      }
      if (a == 0x48) at48 = true;
      Console.printf("  0x%02X  %s\n", a, what);
    }
    // Who is really there? BMI160 says 0xD1 in register 0x00; a DS3231 never does (seconds).
    auto readReg = [](uint8_t addr, uint8_t reg, uint8_t& v) {
      Wire.beginTransmission(addr);
      Wire.write(reg);
      if (Wire.endTransmission(false) != 0 || Wire.requestFrom(addr, static_cast<uint8_t>(1)) != 1) return false;
      v = static_cast<uint8_t>(Wire.read());
      return true;
    };
    if (at69 && !readReg(0x69, 0x00, id69)) id69 = 0;
    if (at68 && !readReg(0x68, 0x00, id68)) id68 = 0;
  }
  if (found == 0) Console.println("  nothing answers: check the SDA/SCL wires and 3.3V/GND of all parts");
  else if (!at48) Console.println("  -> nothing at 0x48: the ADS1115 does not answer. Check its VDD, GND, SDA, SCL and ADDR -> GND");
  if (at69) Console.printf("  0x69 id 0x%02X: %s\n", id69, id69 == 0xD1 ? "BMI160 OK" : "not a BMI160 (MPU6050?)");
  if (!at69) {
    if (at68 && id68 == 0xD1)
      Console.println("  -> the BMI160 answers at 0x68: its SAO wire is NOT at 3.3V (and it collides with the clock!)");
    else
      Console.println("  -> nothing at 0x69: the BMI160 does not answer. Check its VCC, GND, SDA, SCL and SAO -> 3.3V");
  }
}

void SerialConsole::poll(robot::Robot& r, RtcClock& clock, const drv::TouchPads& touch, Persistence& store) {
  while (Console.available() > 0) {
    stayAwake(fw::kSerialAwakeMs);  // typing: no light sleep until the line is complete
    const char c = static_cast<char>(Console.read());
    if (c == '\r' || c == '\n') {  // CR, LF or CRLF all end a line
      buf_[len_] = 0;
      if (len_ > 0) handle(buf_, r, clock, store);
      len_ = 0;
    } else if (c == '\b' || c == 127) {
      if (len_ > 0) --len_;
    } else if (len_ < static_cast<int>(sizeof(buf_)) - 1 && c >= 32 && c < 127) {
      buf_[len_++] = c;
    }
  }
  if (demoNext_ > 0 && !gSpeakerBusy.load() && static_cast<int32_t>(millis() - demoAt_) >= 0) {
    if (demoNext_ >= static_cast<int>(robot::SoundId::Count)) {
      demoNext_ = 0;
      Console.println("sounds: done");
    } else {
      const robot::SoundId id = static_cast<robot::SoundId>(demoNext_++);
      Console.printf("sound: %s\n", robot::soundName(id));
      r.playSound(id);
      demoAt_ = millis() + robot::soundDurationMs(id) + 600;
    }
  }
  // Update 51: IMUCAL in three poses - the IMU task measures, this says what to do (log + screen).
  {
    static const char* const kPoseText[4] = {"", "1/3: stand me up and let go", "2/3: lay me on my back",
                                             "3/3: now on my side"};
    static const char* const kPoseLog[4] = {
        "", "IMU calibration 1/3: stand it upright on a flat table and let go (it measures 1.5 s of stillness)",
        "IMU calibration 2/3: got it. Now lay it on its back (face up) and let go",
        "IMU calibration 3/3: got it. Now lay it on its side (either side) and let go"};
    const int step = gImuCalStep.load();
    if (step != calStepShown_) {
      calStepShown_ = step;
      if (step >= 1 && step <= 3) {
        Console.println(kPoseLog[step]);
        r.showMessage(kPoseText[step], millis());
        calShownAt_ = millis();
      }
    } else if (step >= 1 && step <= 3 && millis() - calShownAt_ >= 4500) {  // keep it on the screen
      r.showMessage(kPoseText[step], millis());
      calShownAt_ = millis();
    }
  }
  if (const int cal = gImuCalResult.exchange(0)) {
    if (cal == 1) {
      const robot::ImuCal c = gImuCal;
      Console.printf("IMU calibration: zero error %.3f, %.3f, %.3f g; board tilt %.1f degrees %s\n", c.b[0], c.b[1],
                     c.b[2], c.tiltDeg(), saveImuCal() ? "(saved)" : "(NOT saved - until reset)");
      r.showMessage("calibrated, thank you!", millis());
    } else if (cal == 2) {
      Console.println("IMU calibration: no new pose for 90 s - stopped, nothing changed. IMUCAL to try again");
      r.showMessage("", millis());
    } else if (cal == 3) {
      Console.printf("IMU calibration: back to the FirmwareConfig.h values %s\n", saveImuCal() ? "(saved)" : "(NOT saved)");
    } else if (cal == 4) {
      Console.println("IMU calibration: stopped, nothing changed");
      r.showMessage("", millis());
    } else {
      Console.printf("IMU calibration: NOT changed - %s. IMUCAL to try again\n",
                     robot::imuCalErrorText(static_cast<robot::ImuCalError>(cal - 10)));
      r.showMessage("calibration failed - try again", millis());
    }
  }
  if (gSnapReady.load()) {
    gSnapReady = false;
    printSnapshot();
  }
  if (gCalibration.load() && millis() - lastCal_ >= 100) {
    lastCal_ = millis();
    // Same 4-field format serial_plot.py expects (TTP223 is digital: raw == state).
    Console.printf("TOUCH,%d,%d,%d,%d\n", touch.head(), touch.back(), touch.head(), touch.back());
  }
}

void SerialConsole::handle(const char* raw, robot::Robot& r, RtcClock& clock, Persistence& store) {
  // Update 45: the Wi-Fi commands first, as typed (a network's name and password keep their case).
  if (net::command(raw)) return;
  // Update 48: SAY: text keeps its upper and lower case (handled before the line is upper-cased).
  {
    const char* p = raw;
    while (*p == ' ') ++p;
    if ((p[0] == 'S' || p[0] == 's') && (p[1] == 'A' || p[1] == 'a') && (p[2] == 'Y' || p[2] == 'y') &&
        (p[3] == ':' || p[3] == ' ' || p[3] == 0)) {
      const char* text = p[3] ? p + 4 : p + 3;
      while (*text == ' ') ++text;
      r.showMessage(text, millis());
      if (*text) Console.printf("> SAY: %s\n", text);
      else Console.println("> SAY: (message cleared)");
      return;
    }
  }
  // Trim, upper-case, and echo what was understood (terminals often don't show what you type).
  char line[sizeof(buf_)];
  while (*raw == ' ') ++raw;
  int n = 0;
  for (; raw[n] && n < static_cast<int>(sizeof(line)) - 1; ++n)
    line[n] = (raw[n] >= 'a' && raw[n] <= 'z') ? static_cast<char>(raw[n] - 32) : raw[n];
  while (n > 0 && line[n - 1] == ' ') --n;
  line[n] = 0;
  if (n == 0) return;
  Console.printf("> %s\n", line);

  drv::DateTime t{};
  if (std::sscanf(line, "T=%d-%d-%d %d:%d:%d", &t.year, &t.month, &t.day, &t.hour, &t.minute, &t.second) == 6) {
    // (update 37) a typo must not set a nonsense time: the clock chip would keep it, and the
    // night rules and the new-day count would follow it
    if (t.year < 2000 || t.year > 2099 || t.month < 1 || t.month > 12 || t.day < 1 || t.day > 31 || t.hour < 0 ||
        t.hour > 23 || t.minute < 0 || t.minute > 59 || t.second < 0 || t.second > 59)
      Console.println("time NOT set: use T=YYYY-MM-DD HH:MM:SS, 24-hour, e.g. T=2026-11-02 21:30:00");
    else
      Console.printf("time set %s\n", clock.set(t) ? "OK" : "(RTC not found — kept in RAM only)");
  } else if (std::strcmp(line, "CAL=1") == 0) {
    gCalibration = true;
  } else if (std::strcmp(line, "CAL=0") == 0) {
    gCalibration = false;
  } else if (std::strcmp(line, "NOSLEEP=1") == 0) {
    noSleep_ = true;
    Console.println("light sleep disabled");
  } else if (std::strcmp(line, "NOSLEEP=0") == 0) {
    noSleep_ = false;
    Console.println("light sleep enabled");
  } else if (std::strcmp(line, "EMO") == 0) {  // update 54: the feelings
    const robot::Emotions& emo = r.behavior().emotions();
    Console.print("feelings:");
    for (int i = 0; i < robot::kEmotionCount; ++i) {
      const robot::Emotion e = static_cast<robot::Emotion>(i);
      Console.printf(" %s %d%%", robot::emotionName(e), static_cast<int>(emo.level(e) * 100.0f + 0.5f));
    }
    const robot::Emotion d = emo.dominant();
    Console.printf("\n  showing: %s; grudge: %s; scar %d%% (what old grudges left - fades over days, never quite)\n",
                   d == robot::Emotion::Count ? "nothing in particular" : robot::emotionName(d),
                   emo.sulking() ? "SULKING (petting + sorry, or a few sorries)"
                   : emo.hurtShows() ? "hurt (a sorry is for it)"
                                     : "none",
                   static_cast<int>(emo.scar() * 100.0f + 0.5f));
  } else if (std::strcmp(line, "STATUS") == 0) {
    const robot::RobotStatus s = r.status();
    Console.printf("firmware update %d.%d; face detection %s\n", fw::kFirmwareUpdate, fw::kFirmwareFix,
                   gFaceOn.load() ? "ON" : "off (FACE=1)");
    Console.printf("%02d:%02d:%02d state=%s face=%s v=%.2f a=%.2f e=%.2f battery=%.2fV (%d/4%s) light=%.2f music=%d person=%d lids=%.2f\n",
                  s.hour, s.minute, s.second, robot::activityName(s.activity), robot::expressionName(s.expression),
                  s.valence, s.arousal, s.energy, s.batteryVolts, s.batteryBars, s.batteryCharging ? ", charging" : "",
                  s.lightLevel, s.musicOn, s.personPresent,
                  r.behavior().face(millis()).sleepyLids);
    static const char* const kWake[] = {"-", "drowsy", "cross"};
    Console.printf("gravity x=%.2f y=%.2f upside=%d hobby=%s waking=%s(%.2f) routine=%s/%s%s\n", s.tiltX, s.tiltY,
                  s.upsideDown, robot::soloName(r.behavior().solo()),
                  kWake[static_cast<int>(r.behavior().wakeMood())], r.behavior().anger(),
                  robot::routineName(r.behavior().routine()), robot::routinePhaseName(r.behavior().routinePhase()),
                  r.behavior().routineAside() ? " (set aside)" : "");
    Console.printf("sleep: clock=%s night=%d light=%s%.2f%s dark=%d sleep-time=%d idle=%lum slept=%.2fh%s  awake because: ",
                  s.clockKnown ? "set" : "NOT-SET", s.night, s.lightAvailable ? "" : "(none)", s.lightLevel,
                  lightOverride_ >= 0.0f ? "(fake)" : "", s.dark, s.sleepTime,
                  static_cast<unsigned long>(s.idleMs / 60000u), r.behavior().sleptMs(millis()) / 3600000.0f,
                  r.behavior().testMode() ? " TEST" : "");
    SleepDiary::printWhy(s.whyAwake);
    {  // update 48: the camera
      static const char* const kCam[] = {"off (asleep or resting)", "running", "FAILING"};
      const int st = gCamState.load();
      Console.printf("camera: %s, sensor PID 0x%x, XCLK %d MHz", kCam[st >= 0 && st <= 2 ? st : 0], gCamPid.load(),
                    gCamClkMhz.load());
      if (st == static_cast<int>(CamState::Failing)) Console.printf(", last error 0x%x", gCamLastErr.load());
      Console.println("");
    }
    for (int i = r.logCount() - 1; i >= 0; --i) Console.printf("  %s\n", r.logLine(i));
  } else if (std::strcmp(line, "BDAY") == 0) {
    const robot::RobotStatus s = r.status();
    if (s.birthdayMonth == 0) Console.println("birthday: not known (BDAY=month-day, Persian calendar)");
    else Console.printf("birthday: %d-%d (Persian calendar)%s\n", s.birthdayMonth, s.birthdayDay, s.birthdayToday ? " - TODAY!" : "");
    const uint16_t today = clock.calendarDay(millis());
    if (today != 0) {
      const robot::JalaliDate j = robot::jalaliFromDays2000(today);
      Console.printf("today: %d-%d-%d (Persian)\n", j.year, j.month, j.day);
    } else {
      Console.println("today: the date isn't known - T=YYYY-MM-DD HH:MM:SS");
    }
  } else if (std::strncmp(line, "BDAY=", 5) == 0) {
    int m = 0, d = 0;
    if (std::strcmp(line + 5, "0") == 0) {
      r.clearBirthday();
      Console.println("birthday forgotten: it asks again at the next start");
    } else if (std::sscanf(line + 5, "%d-%d", &m, &d) == 2 && m >= 1 && m <= 12 && d >= 1 &&
               d <= robot::jalaliMonthDays(0, m)) {
      r.setBirthday(m, d);
      Console.printf("birthday set: %d-%d (Persian calendar)\n", m, d);
    } else {
      Console.println("BDAY=month-day in the Persian calendar, e.g. BDAY=8-11 (11 Aban); BDAY=0 forgets it");
    }
  } else if (std::strcmp(line, "PARTY") == 0) {
    r.startParty(millis());
    Console.println("happy birthday! (blow on the microphone when it says BLOW!, or send BLOW)");
  } else if (std::strcmp(line, "WIN") == 0) {  // update 52.3
    r.startVictory(millis());
    Console.println(r.victoryActive() ? "WE WON! (23 s)" : "not now (the intro or the party is on)");
  } else if (std::strcmp(line, "BLOW") == 0) {
    r.postEvent(robot::makeEvent(robot::EventType::Blow, millis()));
    Console.println(r.partyWantsBlow(millis()) ? "fake blow" : "fake blow (the candles aren't waiting for one now)");
  } else if (std::strncmp(line, "LIGHT=", 6) == 0) {  // update 42: a fake room light for tests
    if (std::strcmp(line + 6, "AUTO") == 0) {
      lightOverride_ = -1.0f;
      Console.println("light: the sensor again");
    } else {
      const float v = static_cast<float>(atof(line + 6));
      lightOverride_ = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
      Console.printf("light: fake %.2f (LIGHT=AUTO for the sensor)\n", lightOverride_);
    }
  } else if (std::strncmp(line, "SLEPT=", 6) == 0) {  // update 42: "it has been asleep N hours longer"
    const float h = static_cast<float>(atof(line + 6));
    if (h <= 0.0f || h > 24.0f) Console.println("SLEPT=hours, e.g. SLEPT=8 or SLEPT=6.5");
    else if (r.behavior().debugAddSleep(static_cast<uint32_t>(h * 3600000.0f)))
      Console.printf("slept: +%.2f h (asleep %.2f h now)\n", h, r.behavior().sleptMs(millis()) / 3600000.0f);
    else Console.println("slept: it isn't asleep");
  } else if (std::strncmp(line, "IDLE=", 5) == 0) {  // update 42: "nobody touched it / moved for N minutes"
    const float m = static_cast<float>(atof(line + 5));
    if (m <= 0.0f || m > 600.0f) Console.println("IDLE=minutes, e.g. IDLE=10");
    else {
      r.behavior().debugIdle(static_cast<uint32_t>(m * 60000.0f), millis());
      Console.printf("idle: as if untouched for %.1f min\n", m);
    }
  } else if (std::strcmp(line, "LIFT=1") == 0 || std::strcmp(line, "LIFT=0") == 0) {  // update 55
    gLiftOn = line[5] == '1';
    Console.printf("picked up / set down reactions %s %s\n", gLiftOn.load() ? "ON" : "OFF",
                   saveCamGreet() ? "(saved)" : "(NOT saved - until reset)");
  } else if (std::strcmp(line, "GREET=1") == 0 || std::strcmp(line, "GREET=0") == 0) {  // update 52.4
    gGreetOn = line[6] == '1';
    Console.printf("camera hello %s %s\n", gGreetOn.load() ? "ON" : "OFF", saveCamGreet() ? "(saved)" : "(NOT saved - until reset)");
  } else if (std::strcmp(line, "TESTMODE=1") == 0 || std::strcmp(line, "TESTMODE=0") == 0) {
    r.behavior().setTestMode(line[9] == '1', millis());
    Console.println(line[9] == '1' ? "test mode: no meals / bath, not 'just switched on'" : "test mode off");
  } else if (std::strcmp(line, "UNHEARD") == 0) {  // update 42: as if a command wasn't understood → "?"
    r.postEvent(robot::makeEvent(robot::EventType::VoiceUnheard, millis()));
    Console.println("fake: not understood");
  } else if (std::strcmp(line, "SLEEPLOG") == 0) {
    if (diary_) diary_->print();
    else Console.println("sleep log: off");
  } else if (std::strcmp(line, "MEMORY") == 0) {
    const robot::PersistentState m = r.persistentState();
    Console.printf("affection=%.3f day=%u today=%u greeted=%u pets=%u lonely=%d\n", m.affection,
                  static_cast<unsigned>(m.dayIndex), m.interactionsToday, m.greetedToday,
                  static_cast<unsigned>(m.totalPets), r.status().lonely);
  } else if (std::strcmp(line, "HELLO") == 0) {
    r.playIntro(millis());
    Console.println("hello, world!");
  } else if (std::strcmp(line, "TAP") == 0) {
    r.postEvent(robot::makeEvent(robot::EventType::Tap, millis()));
    Console.println("fake tap");
  } else if (std::strcmp(line, "PET") == 0) {
    r.postEvent(robot::makeEvent(robot::EventType::Pet, millis()));
    Console.println("fake pet");
  } else if (std::strcmp(line, "SOLO") == 0) {
    r.behavior().debugStartSolo(millis());
    Console.printf("doing its own thing: %s\n", robot::soloName(r.behavior().solo()));
  } else if (std::strncmp(line, "MEAL", 4) == 0) {
    int which = -1;
    if (line[4] == '=') which = line[5] == 'B' ? 0 : (line[5] == 'L' ? 1 : (line[5] == 'D' ? 2 : -1));
    r.behavior().debugStartMeal(millis(), which);
    Console.printf("%s: %s\n", robot::mealName(r.behavior().currentMeal()), robot::dishName(r.behavior().currentDish()));
  } else if (std::strcmp(line, "BATH") == 0) {
    r.behavior().debugStartBath(millis());
    Console.println("bath time!");
  } else if (std::strcmp(line, "ROUTINE") == 0) {
    const robot::BehaviorEngine& b = r.behavior();
    static const robot::MealKind kMeals[3] = {robot::MealKind::Breakfast, robot::MealKind::Lunch, robot::MealKind::Dinner};
    if (b.wakeMinute() >= 0) Console.printf("woke up at %02d:%02d\n", b.wakeMinute() / 60, b.wakeMinute() % 60);
    else Console.println("no morning wake seen today: default times");
    for (robot::MealKind m : kMeals) {
      const int t = b.mealMinute(m);
      Console.printf("  %-9s %02d:%02d %s\n", robot::mealName(m), t / 60, t % 60, b.mealDoneToday(m) ? "(done)" : "");
    }
    const int bt = b.bathMinute();
    Console.printf("  bath      %02d:%02d %s\n", bt / 60, bt % 60, b.bathDueToday() ? "(today)" : "(not today)");
  } else if (std::strcmp(line, "HICCUP") == 0) {
    r.behavior().debugHiccups(millis());
    Console.println("hic!");
  } else if (std::strcmp(line, "SONG") == 0) {  // update 44: as after "Hey Ivy" + two claps
    r.postEvent(robot::makeEvent(robot::EventType::VoiceClaps, millis()));
    Console.println("the song");
  } else if (std::strcmp(line, "CLAP") == 0) {
    r.postEvent(robot::makeEvent(robot::EventType::LoudSound, millis(), 1.0f));
    Console.println("fake loud sound");
  } else if (std::strcmp(line, "SOUNDS") == 0) {
    demoNext_ = 1;
    demoAt_ = millis();
  } else if (std::strcmp(line, "SOUND=SMOOTH") == 0 || std::strcmp(line, "SOUND=CLASSIC") == 0) {
    if (speaker_) speaker_->setClassic(line[6] == 'C');
    Console.printf("speaker sound: %s\n", speaker_ && speaker_->classic() ? "classic square wave" : "smooth");
    if (line[6] == 'C' && fw::kSpeakerAmp) Console.println("  (classic is off with the amplifier: it would pop)");
  } else if (std::strncmp(line, "LOUD=", 5) == 0) {
    float v = 0.0f;
    if (speaker_ && std::sscanf(line + 5, "%f", &v) == 1) {
      speaker_->setSwing(v);
      Console.printf("loudest sound = %.2f of the full swing (put it in FirmwareConfig.h: kSpeakerSwing)\n",
                     speaker_->swing());
      r.playSound(robot::SoundId::Trill);  // a short sample at the new level
    } else {
      Console.println("LOUD=<0.02..1>, e.g. LOUD=0.5");
    }
  } else if (std::strcmp(line, "I2C") == 0) {
    scanI2c();
  } else if (std::strcmp(line, "BUZZ") == 0) {
    if (haptics_) {
      haptics_->testFullPower(1000);
      Console.println("motor: full power for 1 s (GPIO 47) - nothing? check the motor wires, the 2N3904 and its 1k");
    } else {
      Console.println("motor: not available");
    }
  } else if (std::strcmp(line, "CAM") == 0) {
    gSnapRequest = true;  // the camera task fills gSnap; poll() prints it
    Console.println("taking a picture... (needs the camera running: awake robot)");
  } else if (std::strcmp(line, "SNAP") == 0) {
    gRawSnapRequest = true;
    Console.println("SNAP: sending one frame (~20 s; needs the camera running: awake robot)...");
  } else if (std::strcmp(line, "FACE") == 0) {
    printFace();
  } else if (std::strcmp(line, "FACE=1") == 0 || std::strcmp(line, "FACE=0") == 0) {
    gFaceOn = line[5] == '1';
    Console.printf("face detection %s %s\n", gFaceOn.load() ? "ON" : "OFF", saveFaceOn() ? "(saved)" : "(NOT saved - until reset)");
    // Update 53.3: the models load only at the start (later, with voice and Wi-Fi running, it crashed)
    if (gFaceOn.load() && gFaceLoad.load() != static_cast<int>(FaceLoad::Ready))
      Console.println("  the models load at the next start: RESTART");
  } else if (std::strncmp(line, "FACEMIN=", 8) == 0) {
    const int kb = std::atoi(line + 8);
    if (kb >= 20 && kb <= 200) {
      gFaceMinKb = kb;
      Console.printf("FACEMODEL=MSR loads with at least %d KB internal RAM free (until reset)\n", kb);
    } else {
      Console.println("FACEMIN=20..200 (KB)");
    }
  } else if (std::strcmp(line, "PERF") == 0) {
    printPerf();
  } else if (std::strcmp(line, "FACETEST") == 0) {
    gFaceTestRequest = true;
    Console.println("FACETEST: sit in front of the camera, looking at it...");
  } else if (std::strncmp(line, "AE=", 3) == 0) {
    const int v = std::atoi(line + 3);
    gAeLevel = v < -2 ? -2 : (v > 2 ? 2 : v);
    gAeChanged = true;
    Console.printf("camera exposure level %d (-2 darker .. 2 brighter)\n", gAeLevel.load());
  } else if (std::strncmp(line, "FACETHR=", 8) == 0) {
    float a = 0, b = 0;
    if (std::sscanf(line + 8, "%f,%f", &a, &b) == 2 && a > 0 && a < 1 && b > 0 && b < 1) {
      gFaceThr1 = a;
      gFaceThr2 = b;
      gFaceThrChanged = true;
      Console.printf("face detector thresholds %.2f / %.2f\n", a, b);
    } else {
      Console.println("FACETHR=<stage1>,<stage2>, e.g. FACETHR=0.4,0.5 (Espressif default 0.5,0.5)");
    }
  } else if (std::strcmp(line, "FACEMODEL=ESPDET") == 0 || std::strcmp(line, "FACEMODEL=MSR") == 0) {
    gFaceModelRequest = line[10] == 'E' ? 0 : 1;
    Console.printf("face detector: switching to %s (until reset)\n", line[10] == 'E' ? "ESPDet-Pico" : "MSR+MNP");
  } else if (std::strcmp(line, "VOICE") == 0) {
    voice::printStatus();
  } else if (std::strcmp(line, "VOICELIST") == 0) {
    for (int i = 0; i < robot::kVoicePhraseCount; ++i)
      Console.printf("  %-18s -> %s\n", robot::kVoicePhrases[i].text, robot::voiceCommandName(robot::kVoicePhrases[i].command));
  } else if (std::strncmp(line, "VTHR=", 5) == 0) {
    voice::setThreshold(static_cast<float>(atof(line + 5)));
    voice::printStatus();
  } else if (std::strcmp(line, "MEM") == 0) {
    printMemory();
    printMemoryLow();
  } else if (std::strcmp(line, "MEM=0") == 0) {
    memWatchRestart("MEM=0");
    printMemory();
    Console.println("  new watch of the lowest internal RAM: MEM in a while shows it");
  } else if (std::strcmp(line, "CAMFLIP") == 0) {
    gCamVFlip = !gCamVFlip.load();
    Console.printf("camera upside down: %d\n", gCamVFlip.load() ? 1 : 0);
  } else if (std::strcmp(line, "IMUCAL") == 0) {
    gImuCalResult = 0;
    gImuCalCancel = false;
    gImuCalRequest = true;
  } else if (std::strcmp(line, "IMUCAL=STOP") == 0) {
    gImuCalCancel = true;
  } else if (std::strcmp(line, "IMUCAL=0") == 0) {
    gImuCalResetRequest = true;
  } else if (std::strcmp(line, "MIC") == 0 || std::strcmp(line, "VMIC") == 0) {
    printMic();
  } else if (std::strncmp(line, "MIC=", 4) == 0 || std::strncmp(line, "VMIC=", 5) == 0) {
    const bool voice = line[0] == 'V';
    const char* arg = line + (voice ? 5 : 4);
    const float v = std::strcmp(arg, "AUTO") == 0 ? kMicSensAuto : static_cast<float>(atof(arg));
    if (v == kMicSensAuto || (v >= kMicSensMin && v <= kMicSensMax)) {
      (voice ? gVoiceSens : gMicSens) = v;
      Console.printf("%s %s\n", voice ? "VMIC" : "MIC", saveMicSens() ? "(saved)" : "(NOT saved - until reset)");
      printMic();
    } else {
      Console.printf("%s=AUTO or 0.5..4, 1 = normal (e.g. %s=1.5)\n", voice ? "VMIC" : "MIC", voice ? "VMIC" : "MIC");
    }
  } else if (std::strcmp(line, "SHAKE") == 0) {
    const float v = gShakeThr.load();
    Console.printf("gentle shake threshold: %.2f g%s\n", v > 0.0f ? v : robot::cfg::kShakeGentleRmsMin, v > 0.0f ? "" : " (normal)");
  } else if (std::strncmp(line, "SHAKE=", 6) == 0) {
    const float v = static_cast<float>(atof(line + 6));
    if (v == 0.0f || (v >= 0.1f && v <= 0.8f)) {
      gShakeThr = v;
      Console.printf("gentle shake threshold: %.2f g%s\n", v > 0.0f ? v : robot::cfg::kShakeGentleRmsMin,
                     v > 0.0f ? " (until reset)" : " (normal)");
    } else {
      Console.println("SHAKE=0.1..0.8 (g), SHAKE=0 for the normal one");
    }
  } else if (std::strncmp(line, "FPS=", 4) == 0) {
    const int n = atoi(line + 4);
    if (n >= 0 && n <= 25) {
      gCamFps = n;
      Console.printf("camera fps: %d%s\n", n, n ? " (until reset)" : " (normal)");
    } else {
      Console.println("FPS=1..25, FPS=0 for the normal rate");
    }
  } else if (std::strcmp(line, "ROTATE") == 0) {
    Console.printf("camera rotation: %d\n", gCamRotate.load());
  } else if (std::strncmp(line, "ROTATE ", 7) == 0 || std::strncmp(line, "ROTATE=", 7) == 0) {
    const char* a = line + 7;
    const bool cw = std::strcmp(a, "90") == 0, ccw = std::strcmp(a, "-90") == 0;
    if (cw || ccw || std::strcmp(a, "0") == 0) {
      const int deg = cw ? 90 : (ccw ? -90 : 0);
      gCamRotate = deg;
      Preferences p;  // its own namespace: FORGET doesn't touch it
      bool saved = false;
      if (p.begin("camera", false)) {
        saved = p.putInt("rotate", deg) == sizeof(int32_t);
        p.end();
      }
      Console.printf("camera rotation: %d %s\n", deg, saved ? "(saved)" : "(NOT saved - until reset)");
    } else {
      Console.println("ROTATE 90 (clockwise), ROTATE -90 (counter-clockwise) or ROTATE 0");
    }
  } else if (std::strncmp(line, "CAMCLK=", 7) == 0) {  // update 48
    const int mhz = atoi(line + 7);
    if (mhz == 10 || mhz == 20) {
      gCamClkMhz = mhz;
      gCamClkChanged = true;
      Console.printf("camera clock: %d MHz (the camera starts again with it; until reset - kCamXclkMhz keeps it)\n", mhz);
    } else {
      Console.println("CAMCLK=10 or CAMCLK=20");
    }
  } else if (std::strcmp(line, "CAMMIRROR") == 0) {
    gCamHMirror = !gCamHMirror.load();
    Console.printf("camera mirrored: %d\n", gCamHMirror.load() ? 1 : 0);
  } else if (std::strcmp(line, "FORGET") == 0) {
    store.erase();
    r.restoreState(robot::PersistentState());
    Console.println("memory erased — nice to meet you!");
  } else {
    printHelp();
  }
}

}  // namespace app
