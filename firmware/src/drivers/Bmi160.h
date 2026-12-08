// Bosch BMI160 accelerometer, 200 Hz, ±8 g, burst-read from the 1 KB FIFO
// (headerless, accelerometer-only frames of 6 bytes, little-endian).
#pragma once
#include <Wire.h>

#include <cstdint>

#include "drivers/ImuTypes.h"

namespace drv {

class Bmi160 : public IImu {
 public:
  static bool probe(TwoWire& wire, uint8_t addr);  // CHIP_ID == 0xD1
  bool begin(TwoWire& wire, uint8_t addr, float lsbPerG);
  int readFifo(Accel* out, int maxOut) override;
  bool ok() const override { return ok_; }
  const char* name() const override { return "BMI160"; }

 private:
  bool write(uint8_t reg, uint8_t v);
  bool read(uint8_t reg, uint8_t* buf, uint8_t n);
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0x69;
  float lsb_ = 4096.0f;
  bool ok_ = false;
};

}  // namespace drv
