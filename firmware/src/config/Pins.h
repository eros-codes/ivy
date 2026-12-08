// =============================================================================
// Pins.h — نقشه‌ی پین‌ها برای برد HW-679 (ESP32-S3-CAM، N16R8)
//
// پین‌هایی که روی هدر این برد بیرون آمده‌اند (فقط همین‌ها قابل استفاده‌اند):
//   ردیف بالا:  41  40  39  38  47  14  GND  VCC(5V)
//   ردیف پایین: RST TX  RX  19  20  0   GND  3V3
//
// سیم‌کشی فعلی (برد سوراخ‌دار hardware/perfboard و همان نقشه برای PCB):
//   - میکروفون INMP441 دیجیتال (I2S) روی 14 / 19 / 20
//   - بلندگو بدون آمپلی: PWM از 38 → 100Ω → گیت IRLZ44N (10k به GND)؛ بلندگو بین 5V و درین،
//     دیود 1N5819 دو سر بلندگو
//   - موتور ویبره: PWM از 47 → 1k → بیس 2N3904؛ موتور بین 3V3 و کلکتور، دیود 1N4148 دو سرش
//   - ADS1115 (I2C، 0x48): A0 = LDR، A1 = ولتاژ باتری (نصف)، A2 = TTP223 پشت
//   - TTP223 سر روی 39 (ربات را از خواب سبک شبانه بیدار می‌کند)
//   - پین 0 فقط دکمه‌ی BOOT است (قبلاً SHDN آمپلی PAM8403 بود)
//
// قوانین این برد:
//   - 19 و 20 پین‌های USB خود چیپ‌اند. firmware آن‌ها را از USB آزاد می‌کند؛
//     Serial از TX/RX (UART0) و برد مبدل بیرونی می‌آید.
//   - 38، 39 و 40 به اسلات کارت SD هم وصل‌اند: کارت SD داخل برد نگذار.
//   - 0 پین بوت است. فقط موقع فلش به GND وصل می‌شود. هیچ مقاومت pull-down نگذار.
//   - هر قطعه‌ای که هنوز وصل نیست را می‌شود -1 گذاشت؛ firmware بقیه را اجرا می‌کند.
// =============================================================================
#pragma once

// ---------------------------------------------------------- Camera (DVP) ---
// HW-679 / ESP32-S3-CAM (same layout as ESP32-S3-EYE and Keyestudio/Freenove S3 CAM)
#define CAM_PIN_PWDN   -1
#define CAM_PIN_RESET  -1
#define CAM_PIN_XCLK   15
#define CAM_PIN_SIOD    4
#define CAM_PIN_SIOC    5
#define CAM_PIN_D7     16
#define CAM_PIN_D6     17
#define CAM_PIN_D5     18
#define CAM_PIN_D4     12
#define CAM_PIN_D3     10
#define CAM_PIN_D2      8
#define CAM_PIN_D1      9
#define CAM_PIN_D0     11
#define CAM_PIN_VSYNC   6
#define CAM_PIN_HREF    7
#define CAM_PIN_PCLK   13

// ------------------------ I2C: OLED 1.3" + BMI160 + DS3231 + ADS1115 ------
#define PIN_I2C_SDA    41
#define PIN_I2C_SCL    40

// --------------------------------------------------------- TTP223 touch ---
#define PIN_TOUCH_HEAD 39   // TTP223 "I/O" (or "SIG") output — also wakes the robot at night
#define PIN_TOUCH_BACK -1   // the back pad is read through the ADS1115 (channel below)

// ------------------------------------------------- INMP441 microphone (I2S) --
#define PIN_I2S_BCLK   14   // INMP441 SCK
#define PIN_I2S_WS     19   // INMP441 WS          (L/R → GND: left channel)
#define PIN_I2S_DIN    20   // INMP441 SD          (-1 = no microphone)

// ------------------------------------------------- ADS1115 (I2C, 0x48) ------
#define ADS_CH_LDR      0   // A0: 3.3V — LDR — A0 — 10k — GND                  (-1 = none)
#define ADS_CH_BATTERY  1   // A1: BAT+ — 100k — A1 — 100k — GND (+10nF to GND)  (-1 = none)
#define ADS_CH_BACK     2   // A2: TTP223 back "I/O" output                      (-1 = none)

// ------------------------------------------------------------ outputs -------
#define PIN_MOTOR      47   // PWM → 1k → 2N3904 base; motor between 3V3 and the collector (1N4148 across it)
#define PIN_SPEAKER    38   // PWM → 100 Ω → IRLZ44N gate (10k to GND); speaker between 5V and the drain (1N5819 across it)
// Only with the old PAM8403 wiring (kSpeakerAmp = true): its SHDN (pin 12 of the chip, lifted
// off its pad) → GPIO 0, LOW = amplifier off between sounds. GPIO 0 is also the BOOT pin: never
// add a pull-down on it. -1 = not wired. (Update 25.2: no amplifier, GPIO 0 is free.)
#define PIN_AMP_SHDN   -1
