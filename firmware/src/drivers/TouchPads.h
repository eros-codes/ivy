// Two TTP223 capacitive touch modules (digital output, any GPIO — or, for the back pad,
// any other source such as the ADS1115: pass a read function instead of a pin).
// Don't touch the pads for ~0.5 s after power-up: the TTP223 calibrates then.
//
// Unconnected pads are harmless: the pin gets a pull-down (pull-up for active-low), and a
// pad that reads "touched" at boot or for kTouchStuckMs without a break counts as "not
// connected" until it reads "released" again (HW-679: 38/39 also carry SD-card pull-ups).
#pragma once
#include <cstdint>

namespace drv {

class TouchPads {
 public:
  // backExt != nullptr: the back pad is read with backExt() (already "touched = true").
  void begin(int headPin, int backPin, bool activeHigh, bool (*backExt)() = nullptr);
  void update();
  bool head() const { return head_.state; }
  bool back() const { return back_.state; }
  // false when the pad is not configured, or looks unconnected / stuck right now.
  bool headOk() const { return head_.used() && !head_.stuck; }
  bool backOk() const { return back_.used() && !back_.stuck; }
  int headPin() const { return head_.pin; }
  bool activeHigh() const { return activeHigh_; }

 private:
  struct Pad {
    int pin = -1;
    bool (*ext)() = nullptr;
    bool used() const { return pin >= 0 || ext != nullptr; }
    bool state = false;
    bool stuck = false;
    uint32_t activeSince = 0;
    bool wasActive = false;
  };
  bool read(const Pad& p) const;
  void begin(Pad& p, int pin, bool (*ext)());
  void update(Pad& p, uint32_t now);
  Pad head_, back_;
  bool activeHigh_ = true;
};

}  // namespace drv
