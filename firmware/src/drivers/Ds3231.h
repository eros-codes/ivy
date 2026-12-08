// DS3231 real-time clock (only what the robot needs).
#pragma once
#include <Wire.h>

#include <cstdint>

namespace drv {

struct DateTime {
  int year, month, day, hour, minute, second;
};

class Ds3231 {
 public:
  bool begin(TwoWire& wire, uint8_t addr);
  bool read(DateTime& t);          // caller holds the I2C lock
  bool write(const DateTime& t);   // caller holds the I2C lock
  bool lostPower() const { return lostPower_; }
  bool ok() const { return ok_; }

 private:
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0x68;
  bool ok_ = false;
  bool lostPower_ = false;
};

}  // namespace drv
