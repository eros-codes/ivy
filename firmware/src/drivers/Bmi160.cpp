#include "drivers/Bmi160.h"

#include <Arduino.h>

#include "app/Shared.h"

namespace drv {

namespace {
constexpr uint8_t kChipId = 0x00, kPmuStatus = 0x03, kFifoLength = 0x22, kFifoData = 0x24;
constexpr uint8_t kAccConf = 0x40, kAccRange = 0x41, kFifoConfig1 = 0x47, kCmd = 0x7E;
constexpr uint8_t kCmdSoftReset = 0xB6, kCmdAccNormal = 0x11, kCmdFifoFlush = 0xB0;
}  // namespace

bool Bmi160::probe(TwoWire& wire, uint8_t addr) {
  wire.beginTransmission(addr);
  wire.write(kChipId);
  if (wire.endTransmission(false) != 0) return false;
  if (wire.requestFrom(addr, static_cast<uint8_t>(1)) != 1) return false;
  return wire.read() == 0xD1;
}

bool Bmi160::write(uint8_t reg, uint8_t v) {
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  wire_->write(v);
  return wire_->endTransmission() == 0;
}

bool Bmi160::read(uint8_t reg, uint8_t* buf, uint8_t n) {
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  const bool ok = wire_->endTransmission(false) == 0 && wire_->requestFrom(addr_, n) == n;
  app::noteI2c(ok);
  if (!ok) return false;
  for (uint8_t i = 0; i < n; ++i) buf[i] = wire_->read();
  return true;
}

bool Bmi160::begin(TwoWire& wire, uint8_t addr, float lsbPerG) {
  wire_ = &wire;
  addr_ = addr;
  lsb_ = lsbPerG;
  if (!probe(wire, addr)) return ok_ = false;
  write(kCmd, kCmdSoftReset);
  delay(20);
  ok_ = write(kCmd, kCmdAccNormal);  // accelerometer on, gyro stays suspended
  delay(10);
  ok_ = write(kAccConf, 0x29) && ok_;     // normal filter, ODR 200 Hz
  ok_ = write(kAccRange, 0x08) && ok_;    // ±8 g → 4096 LSB/g
  ok_ = write(kFifoConfig1, 0x40) && ok_; // accelerometer → FIFO, headerless
  ok_ = write(kCmd, kCmdFifoFlush) && ok_;
  uint8_t pmu = 0;
  if (ok_ && read(kPmuStatus, &pmu, 1)) ok_ = ((pmu >> 4) & 0x03) == 0x01;  // acc in normal mode
  return ok_;
}

int Bmi160::readFifo(Accel* out, int maxOut) {
  if (!ok_) return 0;
  uint8_t len2[2] = {0, 0};
  if (!read(kFifoLength, len2, 2)) return 0;
  const int len = ((len2[1] & 0x07) << 8) | len2[0];
  if (len >= 1000) {  // (nearly) full: frames may have been dropped, start fresh
    write(kCmd, kCmdFifoFlush);
    return -1;
  }
  int frames = len / 6;
  if (frames > maxOut) frames = maxOut;
  int n = 0;
  uint8_t buf[120];
  while (n < frames) {
    int chunk = frames - n;
    if (chunk > 20) chunk = 20;
    if (!read(kFifoData, buf, static_cast<uint8_t>(chunk * 6))) break;
    for (int i = 0; i < chunk; ++i) {
      const uint8_t* p = buf + i * 6;
      out[n].x = static_cast<int16_t>(p[0] | (p[1] << 8)) / lsb_;
      out[n].y = static_cast<int16_t>(p[2] | (p[3] << 8)) / lsb_;
      out[n].z = static_cast<int16_t>(p[4] | (p[5] << 8)) / lsb_;
      ++n;
    }
  }
  return n;
}

}  // namespace drv
