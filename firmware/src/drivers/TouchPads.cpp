#include "drivers/TouchPads.h"

#include <Arduino.h>

#include "config/FirmwareConfig.h"

namespace drv {

void TouchPads::begin(Pad& p, int pin, bool (*ext)()) {
  p = Pad();
  p.ext = ext;
  if (ext) {  // e.g. the ADS1115: "touched" now = someone touching it while it calibrates
    p.stuck = ext();
    return;
  }
  p.pin = pin;
  if (pin < 0) return;
  // The TTP223 output is push-pull, so the weak pull only matters when nothing is connected.
  pinMode(pin, activeHigh_ ? INPUT_PULLDOWN : INPUT_PULLUP);
  delayMicroseconds(50);
  // A connected, untouched TTP223 reads "released" here. "Touched" at boot = floating/pulled
  // pin (or someone touching it while it calibrates): ignore until it reads released.
  p.stuck = read(p);
}

void TouchPads::begin(int headPin, int backPin, bool activeHigh, bool (*backExt)()) {
  activeHigh_ = activeHigh;
  begin(head_, headPin, nullptr);
  begin(back_, backPin, backExt);
}

bool TouchPads::read(const Pad& p) const {
  if (p.ext) return p.ext();
  if (p.pin < 0) return false;
  return (digitalRead(static_cast<uint8_t>(p.pin)) == HIGH) == activeHigh_;
}

void TouchPads::update(Pad& p, uint32_t now) {
  if (!p.used()) return;
  const bool raw = read(p);
  if (!raw) {
    p.wasActive = false;
    p.stuck = false;  // released → it is a real, working pad
    p.state = false;
    return;
  }
  if (!p.wasActive) {
    p.wasActive = true;
    p.activeSince = now;
  }
  if (now - p.activeSince >= fw::kTouchStuckMs) p.stuck = true;
  p.state = !p.stuck;
}

void TouchPads::update() {
  const uint32_t now = millis();
  update(head_, now);
  update(back_, now);
}

}  // namespace drv
