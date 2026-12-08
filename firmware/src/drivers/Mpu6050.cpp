#include "drivers/Mpu6050.h"

#include <Arduino.h>

#include "app/Shared.h"

namespace drv {

namespace {
constexpr uint8_t kSmplrtDiv = 0x19, kConfig = 0x1A, kAccelConfig = 0x1C, kFifoEn = 0x23;
constexpr uint8_t kIntStatus = 0x3A, kUserCtrl = 0x6A, kPwrMgmt1 = 0x6B, kPwrMgmt2 = 0x6C;
constexpr uint8_t kFifoCountH = 0x72, kFifoRw = 0x74, kWhoAmI = 0x75;
}  // namespace

bool Mpu6050::write(uint8_t reg, uint8_t v) {
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  wire_->write(v);
  return wire_->endTransmission() == 0;
}

bool Mpu6050::read(uint8_t reg, uint8_t* buf, uint8_t n) {
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  const bool ok = wire_->endTransmission(false) == 0 && wire_->requestFrom(addr_, n) == n;
  if (ok_) app::noteI2c(ok);  // only once the chip is known to be there
  if (!ok) return false;
  for (uint8_t i = 0; i < n; ++i) buf[i] = wire_->read();
  return true;
}

bool Mpu6050::begin(TwoWire& wire, uint8_t addr, float lsbPerG) {
  wire_ = &wire;
  addr_ = addr;
  lsb_ = lsbPerG;
  ok_ = read(kWhoAmI, &who_, 1);
  if (!ok_) return false;
  // Clones answer 0x68/0x70/0x72/0x98 — accept anything that responds.
  ok_ = write(kPwrMgmt1, 0x80);  // reset
  delay(100);
  ok_ = write(kPwrMgmt1, 0x00) && ok_;   // wake, internal 8 MHz clock
  ok_ = write(kPwrMgmt2, 0x07) && ok_;   // gyro standby (accelerometer only)
  ok_ = write(kConfig, 0x02) && ok_;     // DLPF 94 Hz → 1 kHz internal rate
  ok_ = write(kSmplrtDiv, 4) && ok_;     // 1 kHz / (1 + 4) = 200 Hz
  ok_ = write(kAccelConfig, 0x10) && ok_;  // ±8 g
  ok_ = write(kFifoEn, 0x08) && ok_;     // accelerometer → FIFO
  resetFifo();
  return ok_;
}

void Mpu6050::resetFifo() {
  write(kUserCtrl, 0x04);  // reset FIFO
  write(kUserCtrl, 0x40);  // enable FIFO
}

int Mpu6050::readFifo(Accel* out, int maxOut) {
  if (!ok_) return 0;
  uint8_t st = 0, cnt[2] = {0, 0};
  if (!read(kIntStatus, &st, 1) || !read(kFifoCountH, cnt, 2)) return 0;
  const int count = (cnt[0] << 8) | cnt[1];
  if ((st & 0x10) || count >= 1020) {  // overflow: frames may be misaligned
    resetFifo();
    return -1;
  }
  int samples = count / 6;
  if (samples > maxOut) samples = maxOut;
  int n = 0;
  uint8_t buf[120];
  while (n < samples) {
    int chunk = samples - n;
    if (chunk > 20) chunk = 20;
    if (!read(kFifoRw, buf, static_cast<uint8_t>(chunk * 6))) break;
    for (int i = 0; i < chunk; ++i) {
      const uint8_t* p = buf + i * 6;
      out[n].x = static_cast<int16_t>((p[0] << 8) | p[1]) / lsb_;
      out[n].y = static_cast<int16_t>((p[2] << 8) | p[3]) / lsb_;
      out[n].z = static_cast<int16_t>((p[4] << 8) | p[5]) / lsb_;
      ++n;
    }
  }
  return n;
}

}  // namespace drv
