#include "app/PowerManager.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_sleep.h>

#include "app/Console.h"
#include "app/Shared.h"
#include "app/Voice.h"
#include "config/Config.h"
#include "config/FirmwareConfig.h"

namespace app {

int PowerManager::quiet_[3] = {-1, -1, -1};

void PowerManager::setQuietPins(int motorPin, int speakerPin, int shdnPin) {
  quiet_[0] = motorPin;
  quiet_[1] = speakerPin;
  quiet_[2] = shdnPin;
}

// Every driving pin LOW (motor off, speaker transistor off, amplifier off) and held there
// for the whole deep sleep (update 36).
void PowerManager::holdQuietPinsLow() {
  bool any = false;
  for (int pin : quiet_) {
    if (pin < 0) continue;
    const gpio_num_t g = static_cast<gpio_num_t>(pin);
    pinMode(pin, OUTPUT);  // also takes the pin away from the PWM
    digitalWrite(pin, LOW);
    gpio_hold_dis(g);      // a hold from the last sleep would keep the old pad state
    digitalWrite(pin, LOW);
    gpio_hold_en(g);
    any = true;
  }
  if (any) gpio_deep_sleep_hold_en();  // ESP32-S3: needed for digital pads in deep sleep
}

void PowerManager::begin(int headTouchPin, bool touchActiveHigh) {
  headPin_ = headTouchPin;
  activeHigh_ = touchActiveHigh;
}

void PowerManager::apply(const robot::PowerHints& h) {
  // Listening for its name (update 24) needs more than 80 MHz; asleep (microphone off) it doesn't.
  const uint32_t low = (h.micOn && voice::ready()) ? fw::kVoiceCpuLowMhz : 80;
  // Update 40: full speed while it listens for a command (the recogniser is heavy; at 160 MHz a
  // command it didn't understand could keep core 0 busy long enough for the watchdog).
  const uint32_t want = (h.cpuLow && !voice::listening()) ? low : 240;
  if (want == mhz_) return;
  mhz_ = want;
  setCpuFrequencyMhz(want);
}

bool PowerManager::lightSleep(uint32_t ms, bool headWake) {
  // Update 41: a character on the serial line (UART0, the USB-serial adapter) wakes it, so a
  // command typed while it sleeps isn't lost in silence. The characters that wake it are
  // dropped; main keeps it out of light sleep for a while so the next line gets through.
  if (!uartWake_) {
    uart_set_wakeup_threshold(UART_NUM_0, 3);
    esp_sleep_enable_uart_wakeup(UART_NUM_0);
    uartWake_ = true;
  }
  const bool wantGpio = headWake && headPin_ >= 0;
  if (wantGpio != gpioWake_) {
    const gpio_num_t pin = static_cast<gpio_num_t>(headPin_);
    if (wantGpio) {
      // The TTP223 drives its output while touched → level wake-up.
      gpio_wakeup_enable(pin, activeHigh_ ? GPIO_INTR_HIGH_LEVEL : GPIO_INTR_LOW_LEVEL);
      esp_sleep_enable_gpio_wakeup();
    } else {
      // A floating / stuck pad would wake us up immediately, again and again.
      if (headPin_ >= 0) gpio_wakeup_disable(pin);
      esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    }
    gpioWake_ = wantGpio;
  }
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(ms) * 1000ULL);
  Console.flush();  // UART output stops during light sleep
  esp_light_sleep_start();
  return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UART;
}

void PowerManager::deepSleep(drv::Oled& oled) {
  Console.println("battery critical → deep sleep (will check again every few minutes)");
  delay(3000);  // leave the sleeping face visible for a moment
  {
    I2cLock lock;
    oled.setOn(false);
  }
  holdQuietPinsLow();
  Console.flush();
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(fw::kDeepSleepCheckMs) * 1000ULL);
  esp_deep_sleep_start();
}

void PowerManager::bootCheck(float volts) {
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER) return;
  if (volts <= 0.0f || volts >= robot::cfg::kBatteryCriticalRecoverV) return;
  holdQuietPinsLow();
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(fw::kDeepSleepCheckMs) * 1000ULL);
  esp_deep_sleep_start();
}

}  // namespace app
