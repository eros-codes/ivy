// MPU6050 accelerometer, 200 Hz, ±8 g, read in bursts from the on-chip FIFO.
#pragma once
#include <Wire.h>

#include <cstdint>

#include "drivers/ImuTypes.h"

namespace drv {

class Mpu6050 : public IImu {
 public:
  bool begin(TwoWire& wire, uint8_t addr, float lsbPerG);
  // Reads all complete samples from the FIFO (caller holds the I2C lock).
  // Returns the sample count; -1 when the FIFO overflowed and was reset.
  int readFifo(Accel* out, int maxOut) override;
  bool ok() const override { return ok_; }
  const char* name() const override { return "MPU6050"; }
  uint8_t whoAmI() const { return who_; }

 private:
  bool write(uint8_t reg, uint8_t v);
  bool read(uint8_t reg, uint8_t* buf, uint8_t n);
  void resetFifo();
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0x69;
  float lsb_ = 4096.0f;
  bool ok_ = false;
  uint8_t who_ = 0;
};

}  // namespace drv
