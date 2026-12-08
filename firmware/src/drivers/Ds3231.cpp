#include "drivers/Ds3231.h"

#include "app/Shared.h"

namespace drv {

namespace {
uint8_t bcd2bin(uint8_t v) { return (v & 0x0F) + 10 * (v >> 4); }
uint8_t bin2bcd(int v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }
}  // namespace

bool Ds3231::begin(TwoWire& wire, uint8_t addr) {
  wire_ = &wire;
  addr_ = addr;
  wire_->beginTransmission(addr_);
  wire_->write(0x0F);  // status register
  if (wire_->endTransmission(false) != 0 || wire_->requestFrom(addr_, static_cast<uint8_t>(1)) != 1) {
    ok_ = false;
    return false;
  }
  lostPower_ = (wire_->read() & 0x80) != 0;  // OSF: oscillator stopped → time invalid
  ok_ = true;
  return true;
}

bool Ds3231::read(DateTime& t) {
  if (!ok_) return false;
  wire_->beginTransmission(addr_);
  wire_->write(0x00);
  const bool ok = wire_->endTransmission(false) == 0 && wire_->requestFrom(addr_, static_cast<uint8_t>(7)) == 7;
  app::noteI2c(ok);
  if (!ok) return false;
  uint8_t r[7];
  for (uint8_t& b : r) b = wire_->read();
  t.second = bcd2bin(r[0] & 0x7F);
  t.minute = bcd2bin(r[1] & 0x7F);
  if (r[2] & 0x40) {  // 12-hour mode
    int h = bcd2bin(r[2] & 0x1F) % 12;
    if (r[2] & 0x20) h += 12;
    t.hour = h;
  } else {
    t.hour = bcd2bin(r[2] & 0x3F);
  }
  t.day = bcd2bin(r[4] & 0x3F);
  t.month = bcd2bin(r[5] & 0x1F);
  t.year = 2000 + bcd2bin(r[6]);
  return true;
}

bool Ds3231::write(const DateTime& t) {
  if (!ok_) return false;
  wire_->beginTransmission(addr_);
  wire_->write(0x00);
  wire_->write(bin2bcd(t.second));
  wire_->write(bin2bcd(t.minute));
  wire_->write(bin2bcd(t.hour));  // 24-hour mode
  wire_->write(1);                // weekday (unused)
  wire_->write(bin2bcd(t.day));
  wire_->write(bin2bcd(t.month));
  wire_->write(bin2bcd(t.year % 100));
  if (wire_->endTransmission() != 0) return false;
  // Clear the OSF flag.
  wire_->beginTransmission(addr_);
  wire_->write(0x0F);
  wire_->write(0x00);
  lostPower_ = false;
  return wire_->endTransmission() == 0;
}

}  // namespace drv
