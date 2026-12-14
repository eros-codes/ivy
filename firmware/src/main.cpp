// =============================================================================
// main.cpp — firmware ربات رومیزی روی ESP32-S3 (برد HW-679)
//
// OLED 1.3" (SH1106) + BMI160 (یا MPU6050) + DS3231 + ADS1115 روی یک باس I2C
// لمس: دو TTP223 (پشتی از طریق ADS1115) — میکروفون: INMP441 (I2S) — نور و باتری: ADS1115
// صدا: PWM روی 38 → ماسفت IRLZ44N (گیت با 100Ω، پول‌داون 10k) → بلندگو از 5V، دیود 1N5819
// موتور ویبره: PWM روی 47 → ترانزیستور 2N3904 (بیس با 1k) → موتور از 3V3، دیود 1N4148
// تسک اصلی (loop): Robot (همان هسته‌ی شبیه‌ساز)؛ بقیه در app/Tasks.cpp
//
// هر قطعه اختیاری است: اگر چیزی وصل نباشد، گزارش «NOT FOUND» می‌آید و بقیه کار می‌کنند.
// =============================================================================
#include <Arduino.h>
#include <esp_system.h>
#include <Wire.h>
#include <soc/usb_serial_jtag_reg.h>

#include "app/Console.h"
#include "app/Devices.h"
#include "app/Net.h"
#include "app/Persistence.h"
#include "app/PowerManager.h"
#include "app/RtcClock.h"
#include "app/SleepDiary.h"
#include "app/SerialConsole.h"
#include "app/Shared.h"
#include "app/Tasks.h"
#include "app/Voice.h"
#include "config/FirmwareConfig.h"
#include "config/Pins.h"
#include "drivers/AnalogInputs.h"
#include "drivers/Bmi160.h"
#include "drivers/CameraInput.h"
#include "drivers/Ds3231.h"
#include "drivers/Mpu6050.h"
#include "drivers/Oled.h"
#include "drivers/ToneSpeaker.h"
#include "drivers/TouchPads.h"
#include "drivers/Vibration.h"
#include "drivers/face/FaceDetector.h"
#include "robot_core.h"

namespace {
drv::Oled oled;
drv::Bmi160 bmi;
drv::Mpu6050 mpu;
drv::IImu* imu = nullptr;
drv::Ds3231 rtc;
drv::TouchPads touch;
drv::AnalogBus analog;
drv::Vibration motor;
drv::ToneSpeaker speaker;
drv::CameraInput camera;
drv::FaceDetector faceDetector;

app::EspDisplay display(oled);
app::EspAudioOut audioOut;
app::EspHaptics haptics(motor);
app::RtcClock rtcClock;
app::SleepDiary sleepDiary;
app::PowerManager power;
app::SerialConsole console;
app::Persistence store;

robot::Robot core;
robot::RobotHost* host = nullptr;
uint32_t lastSave = 0;

void report(const char* what, bool ok) { app::Console.printf("  %-30s %s\n", what, ok ? "OK" : "NOT FOUND"); }

bool backPadTouched() { return analog.backTouched(); }

bool usesPin(int pin) {
  for (int p : {PIN_I2C_SDA, PIN_I2C_SCL, PIN_TOUCH_HEAD, PIN_TOUCH_BACK, PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DIN,
                PIN_MOTOR, PIN_SPEAKER})
    if (p == pin) return true;
  return false;
}

// GPIO19/20 are the chip's USB D-/D+. The USB-Serial-JTAG block keeps them as USB pads with
// a 1.5k pull-up on D+, which would disturb the microphone's I2S lines. HW-679 has no USB socket on them,
// so give them back to the GPIO matrix (Serial runs on UART0 instead).
void releaseUsbPins() {
  if (!usesPin(19) && !usesPin(20)) return;
#if ARDUINO_USB_CDC_ON_BOOT
#error "Pins 19/20 are used for sensors: set -DARDUINO_USB_CDC_ON_BOOT=0 in platformio.ini"
#endif
  SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_PAD_PULL_OVERRIDE);
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_DP_PULLUP | USB_SERIAL_JTAG_DP_PULLDOWN |
                                                     USB_SERIAL_JTAG_DM_PULLUP | USB_SERIAL_JTAG_DM_PULLDOWN);
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);
}

// The I2C driver of this core never recovers from a failed transfer by itself: every later
// read fails with ESP_ERR_INVALID_STATE. Free the bus (a chip may hold SDA low), restart
// the driver and re-initialise every chip on it.
void recoverI2c() {
  static uint32_t resets = 0;
  app::I2cLock lock;
  Wire.end();
  pinMode(PIN_I2C_SDA, INPUT_PULLUP);
  pinMode(PIN_I2C_SCL, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9; ++i) {  // clock out whatever a stuck chip still wants to send
    digitalWrite(PIN_I2C_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(PIN_I2C_SCL, HIGH);
    delayMicroseconds(5);
  }
  pinMode(PIN_I2C_SDA, OUTPUT_OPEN_DRAIN);  // STOP condition
  digitalWrite(PIN_I2C_SDA, LOW);
  delayMicroseconds(5);
  digitalWrite(PIN_I2C_SDA, HIGH);
  delayMicroseconds(5);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, fw::kI2cHz);
  oled.begin(Wire, fw::kAddrOled, fw::kOledType);
  if (imu == &bmi) bmi.begin(Wire, fw::kAddrImu, fw::kImuLsbPerG);
  else if (imu == &mpu) mpu.begin(Wire, fw::kAddrImu, fw::kImuLsbPerG);
  rtc.begin(Wire, fw::kAddrRtc);
  app::gI2cFailStreak = 0;
  app::Console.printf("I2C bus was stuck -> reset (#%u)\n", static_cast<unsigned>(++resets));
}

void saveMemory() {
  if (store.save(core.persistentState())) core.markStateSaved();
  lastSave = millis();
}
}  // namespace

void setup() {
  app::Console.begin(115200);
  app::tap::begin(fw::kLogCopyBytes);  // update 45: a copy of the log for the web page (from the start)
  app::sharedInit();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, fw::kI2cHz);
  // Woken from a battery-empty deep sleep: still empty → back to sleep (may not return).
  app::PowerManager::setQuietPins(PIN_MOTOR, PIN_SPEAKER, fw::kSpeakerAmp ? PIN_AMP_SHDN : -1);
  app::PowerManager::bootCheck(drv::AnalogBus::readBatteryOnce(Wire, fw::kAddrAds, ADS_CH_BATTERY));
  releaseUsbPins();
  delay(500);  // let the serial monitor catch up (and the TTP223s calibrate)

  if (fw::kFirmwareFix)
    app::Console.printf("\n=== Ivy, the desk companion — firmware update %d.%d ===\n", fw::kFirmwareUpdate, fw::kFirmwareFix);
  else
    app::Console.printf("\n=== Ivy, the desk companion — firmware update %d ===\n", fw::kFirmwareUpdate);
  {
    // Why did it (re)start? A brownout means the supply sagged (weak USB cable, loud speaker).
    const esp_reset_reason_t why = esp_reset_reason();
    const char* name = why == ESP_RST_POWERON ? "power on" : why == ESP_RST_BROWNOUT ? "BROWNOUT (supply too weak)"
                     : why == ESP_RST_PANIC ? "CRASH (panic)" : why == ESP_RST_SW ? "software restart"
                     : why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT ? "WATCHDOG (stuck)"
                     : why == ESP_RST_EXT ? "reset button" : why == ESP_RST_DEEPSLEEP ? "wake from deep sleep" : "other";
    app::Console.printf("  started because: %s\n", name);
  }

  report("OLED (0x3C)", oled.begin(Wire, fw::kAddrOled, fw::kOledType));
  // Accelerometer: BMI160 first, MPU6050 as fallback (both at 0x69).
  if (drv::Bmi160::probe(Wire, fw::kAddrImu) && bmi.begin(Wire, fw::kAddrImu, fw::kImuLsbPerG)) imu = &bmi;
  else if (mpu.begin(Wire, fw::kAddrImu, fw::kImuLsbPerG)) imu = &mpu;
  report(imu ? imu->name() : "IMU (BMI160 / MPU6050, 0x69)", imu != nullptr);
  const bool rtcOk = rtc.begin(Wire, fw::kAddrRtc);
  report("DS3231 (0x68)", rtcOk);
  if (rtcOk && rtc.lostPower()) app::Console.println("    RTC lost power (no coin cell, or it is empty)");
  app::Console.println("  microphone, light, battery, back pad:");
  drv::AnalogBus::Config ac;
  ac.micBclk = PIN_I2S_BCLK;
  ac.micWs = PIN_I2S_WS;
  ac.micDin = PIN_I2S_DIN;
  ac.adsAddr = fw::kAddrAds;
  ac.adsLdr = ADS_CH_LDR;
  ac.adsBattery = ADS_CH_BATTERY;
  ac.adsBack = ADS_CH_BACK;
  analog.begin(ac, Wire);
  delay(30);  // a few ADS readings of the back pad
  touch.begin(PIN_TOUCH_HEAD, PIN_TOUCH_BACK, fw::kTouchActiveHigh, analog.hasBackTouch() ? &backPadTouched : nullptr);
  report("touch head (TTP223, GPIO 39)", touch.headOk());
  report("touch back (TTP223, ADS A2)", touch.backOk());
  report(fw::kSpeakerAmp ? "speaker (GPIO 38 -> PAM8403)" : "speaker (GPIO 38 -> IRLZ44N)",
         speaker.begin(PIN_SPEAKER, fw::kSpeakerAmp ? PIN_AMP_SHDN : -1));
  if (fw::kSpeakerAmp && PIN_AMP_SHDN >= 0)
    app::Console.printf("  amplifier SHDN (GPIO %d)          off between sounds\n", PIN_AMP_SHDN);
  report("motor (2N3904 on GPIO47)", motor.begin(PIN_MOTOR));
  rtcClock.begin(rtc);
  // Update 27: a clock that lost its power is set from the build time once per upload;
  // otherwise it stays "unknown" and the robot has no night rules until T=... sets it.
  if (rtcOk && rtc.lostPower()) {
    if (rtcClock.setFromBuildTimeOnce())
      app::Console.println("    clock set from the upload time (~2 min off). Exact: T=YYYY-MM-DD HH:MM:SS");
    else
      app::Console.println("    !! CLOCK NOT SET: no night sleep by the clock until T=YYYY-MM-DD HH:MM:SS");
  } else if (!rtcOk) {
    app::Console.println("    !! no clock module: no night sleep by the clock until T=YYYY-MM-DD HH:MM:SS");
  }
  if (!sleepDiary.begin()) app::Console.println("  sleep log: no memory for it (SLEEPLOG off)");

  core.begin(millis(), esp_random());
  robot::PersistentState mem;
  const bool firstBoot = !store.load(mem);
  if (!firstBoot) {
    core.restoreState(mem);
    app::Console.printf("  memory restored: affection %.2f, day %u\n", mem.affection, static_cast<unsigned>(mem.dayIndex));
  } else {
    app::Console.println("  memory: first boot — hello, world!");
  }
  if (firstBoot) store.save(core.persistentState());  // born once: the next power-up is a normal one
  if (firstBoot || fw::kIntroEveryBoot) core.playIntro(millis());
  // Update 43: born once — saved now, so switching it off within 10 minutes isn't a new birth
  if (firstBoot) saveMemory();
  static robot::RobotHost h(core, display, audioOut, haptics);
  host = &h;
  power.begin(PIN_TOUCH_HEAD, fw::kTouchActiveHigh);
  app::startTasks({imu, &analog, &speaker, &camera, &faceDetector});  // update 52: FACE=1 / FACE=0
  // Update 45: SERVICE = this one start without the voice recogniser (Wi-Fi surely fits).
  const bool serviceStart = fw::kWifi && app::net::takeServiceMode();
  if (serviceStart) app::Console.println("SERVICE START: no voice commands this time - Wi-Fi + updates (RESTART: normal)");
  // Update 45.4: Wi-Fi's share of the internal RAM put aside first - the recogniser would take it all.
  // Update 45.5: only after the camera has its DMA buffer (it needs one big piece; up to 3 s).
  // Update 53.3: the face models first, while nothing else wants the internal RAM (squeezed, they
  // take ~15 KB). The camera task loads them; this waits (they take ~0.6 s).
  for (int i = 0; i < 60 && !camera.running(); ++i) delay(50);
  app::gFaceBootLoad = true;
  for (int i = 0; i < 100 && !app::gFaceBootDone.load(); ++i) delay(50);
  if (!app::gFaceBootDone.load()) app::Console.println("face detection: the camera task didn't answer in 5 s - going on without it");
  if (fw::kWifi && fw::kVoiceCommands && analog.hasMic() && !serviceStart) {
    app::net::reserveMemory();
  }
  // Voice commands (update 24): after the camera task has taken its memory.
  if (fw::kVoiceCommands && analog.hasMic() && !serviceStart) {
    delay(300);
    if (!app::voice::begin()) app::Console.println("voice: off");
    app::printMemory();
  }
  // Wi-Fi (update 45): last, with what memory the voice recogniser left.
  if (fw::kWifi && app::net::begin()) {
    app::printMemory();
    // Update 45.1: no light sleep for the first minutes after starting, so the page can always be
    // reached after a power-on or reset (a dark room put it to sleep within a minute, Wi-Fi off).
    console.stayAwake(fw::kWifiBootAwakeMs);
  }
  // The face on the screen comes first: this loop (robot + display, same core as the camera)
  // gets a higher priority than the vision task, which only uses the time left over.
  vTaskPrioritySet(nullptr, fw::kLoopPriority);
  app::gStartupDone = true;  // update 52.1 (53.3: face detection loads before the voice now)
  app::memWatchRestart("the start");  // update 53.1: MEM shows the lowest from here on
  console.setSpeaker(&speaker);
  console.setHaptics(&haptics);
  console.setDiary(&sleepDiary);
  app::SerialConsole::printHelp();
}

void loop() {
  static TickType_t last = xTaskGetTickCount();
  const uint32_t now = millis();

  touch.update();
  core.setTouch(touch.head(), touch.back());
  {
    const float fake = console.lightOverride();  // LIGHT=… (update 42: tests)
    if (fake >= 0.0f) core.setLight(fake, true);
    else core.setLight(app::gLightLevel.load(), app::gLightAvailable.load());
  }
  core.setBatteryVoltage(app::gBatteryVolts.load());
  core.setGravity(app::gGravityX.load(), app::gGravityY.load(), app::gGravityZ.load());

  robot::Event e;
  while (xQueueReceive(app::gEventQueue, &e, 0) == pdTRUE) core.postEvent(e);

  static uint32_t lastI2cReset = 0;
  if (app::gI2cFailStreak.load() >= 10 && now - lastI2cReset >= 3000) {  // at most every 3 s
    lastI2cReset = now;
    recoverI2c();
  }

  // The screen's settings again every few seconds (update 20): a glitch on the wires (something
  // plugged in while powered) can leave the OLED frozen or dark until it is told again.
  static uint32_t lastOledRefresh = 0;
  if (now - lastOledRefresh >= fw::kOledRefreshMs) {
    lastOledRefresh = now;
    app::I2cLock lock;
    if (!oled.ok()) oled.begin(Wire, fw::kAddrOled, fw::kOledType);
    else oled.refresh();
  }

  core.setClockKnown(rtcClock.valid());
  core.setCalendarDay(rtcClock.calendarDay(now));
  host->step(now, rtcClock.secondsOfDay(now));
  app::gBlowArmed = core.partyWantsBlow(now);
  haptics.poll();
  sleepDiary.sample(now, core);
  static uint32_t lastClockReminder = 0;
  if (!rtcClock.valid() && now - lastClockReminder >= fw::kClockReminderMs) {
    lastClockReminder = now;
    app::Console.println("!! clock not set: no night sleep by the clock. T=YYYY-MM-DD HH:MM:SS");
  }

  app::gMotorActive = core.imuMasked(now) || haptics.testing();
  app::gMicMuteUntil = core.micMuteUntil();
  robot::PowerHints hints = core.powerHints();
  if (app::net::updating()) {  // update 45: an update is being written - nothing else busy, no sleep
    hints.cameraOn = false;
    hints.micOn = false;
    hints.lightSleep = false;
    hints.deepSleep = false;
  }
  app::publishHints(hints);
  core.behavior().setCameraGreetings(app::gGreetOn.load());  // update 52.4: GREET=
  core.behavior().setLiftReactions(app::gLiftOn.load());     // update 55: LIFT=
  {  // update 54: the feelings, for the web page's bars
    const robot::Emotions& emo = core.behavior().emotions();
    for (int i = 0; i < robot::kEmotionCount && i < 7; ++i)
      app::gEmo[i] = static_cast<uint8_t>(emo.level(static_cast<robot::Emotion>(i)) * 100.0f + 0.5f);
    app::gEmoScar = static_cast<uint8_t>(emo.scar() * 100.0f + 0.5f);
  }
  console.poll(core, rtcClock, touch, store);
  if (app::net::visitedRecently(now)) console.stayAwake(fw::kWifiAwakeMs);  // the page open
  // Update 45.1: Wi-Fi is off only while the chip really light-sleeps; any other time it's on.
  if (app::net::suspended() && (!hints.lightSleep || console.noSleep())) app::net::resume();
  if (app::net::restartRequested()) {  // RESTART, SERVICE or a finished update (update 45)
    saveMemory();
    app::Console.flush();
    delay(300);
    ESP.restart();
  }
  power.apply(hints);

  // Memory: at most every 10 minutes (flash wear), and before sleeping. Update 43: the birthday
  // right away (a few seconds) — switched off sooner than 10 minutes, it asked again every time.
  if (core.stateDirty() && (now - lastSave >= robot::cfg::kPersistMinIntervalMs || hints.lightSleep || hints.deepSleep ||
                            (core.saveSoon() && now - lastSave >= fw::kSaveSoonMs)))
    saveMemory();
  static uint32_t smileSaveAt = 0;  // update 53.2: the usual mouth width, every 10 min if it changed
  if (now - smileSaveAt >= robot::cfg::kPersistMinIntervalMs) {
    smileSaveAt = now;
    app::saveSmileUsualIfChanged();
  }

  // Deep sleep only with a real battery measurement (never because of a floating pin).
  if (hints.deepSleep && analog.hasBattery()) {
    haptics.setDuty(0);  // the loop stops here: a vibration in progress would stay on (update 36)
    app::net::suspend();
    power.deepSleep(oled);
  }

  // Night: light sleep between short wake-ups, once every peripheral is idle.
  const bool parked = !camera.running() && !app::gSpeakerBusy.load() && app::gSpeakerResting.load() &&
                      !haptics.testing();
  if (hints.lightSleep && parked && !console.noSleep()) {
    app::net::suspend();  // update 45: light sleep can't keep Wi-Fi - off until it's awake again
    app::gAnalogPauseRequest = true;   // stop the mic DMA and ADS polling; also lets the IMU task drain its FIFO
    for (int i = 0; i < 15 && !app::gAnalogPaused.load(); ++i) vTaskDelay(pdMS_TO_TICKS(2));
    vTaskDelay(pdMS_TO_TICKS(10));
    const uint32_t ms = hints.sleepWakeIntervalMs < fw::kSleepWakeMaxMs ? hints.sleepWakeIntervalMs : fw::kSleepWakeMaxMs;
    bool serialWake = false;
    {
      app::I2cLock lock;  // never fall asleep in the middle of an I2C transfer
      serialWake = power.lightSleep(ms, touch.headOk());
    }
    if (serialWake) {  // update 41: someone is typing — awake for a while, say so
      console.stayAwake(fw::kSerialAwakeMs);
      app::Console.println("(asleep — woke up for the serial line; send the command again)");
    }
    app::gAnalogPauseRequest = false;
    last = xTaskGetTickCount();
    return;
  }
  vTaskDelayUntil(&last, pdMS_TO_TICKS(fw::kMainTickMs));
}
