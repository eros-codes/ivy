#include "drivers/Oled.h"

namespace drv {

namespace {
static const uint8_t kSsd1306[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0x8D, 0x14,              // charge pump on
    0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E, 0xAF,
};
static const uint8_t kSh1106[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0xAD, 0x8B,              // DC-DC on
    0x32,                    // pump voltage 8.0 V
    0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0x1F, 0xDB, 0x40, 0xA4, 0xA6, 0xAF,
};
}  // namespace

bool Oled::commands(const uint8_t* list, size_t n) {
  wire_->beginTransmission(addr_);
  wire_->write(0x00);  // control byte: a stream of commands
  for (size_t i = 0; i < n; ++i) wire_->write(list[i]);
  return wire_->endTransmission() == 0;
}

bool Oled::begin(TwoWire& wire, uint8_t addr, fw::OledType type) {
  wire_ = &wire;
  addr_ = addr;
  type_ = type;
  if (type == fw::OledType::SH1106) {
    colOffset_ = 2;
    ok_ = commands(kSh1106, sizeof(kSh1106));
  } else {
    colOffset_ = 0;
    ok_ = commands(kSsd1306, sizeof(kSsd1306));
  }
  return ok_;
}

void Oled::flush(const uint8_t* buf) {
  if (!ok_) return;
  for (uint8_t page = 0; page < 8; ++page) {
    const uint8_t hdr[] = {static_cast<uint8_t>(0xB0 | page), static_cast<uint8_t>(colOffset_ & 0x0F),
                           static_cast<uint8_t>(0x10 | (colOffset_ >> 4))};
    commands(hdr, sizeof(hdr));
    for (int half = 0; half < 2; ++half) {
      wire_->beginTransmission(addr_);
      wire_->write(0x40);  // control byte: data
      wire_->write(buf + page * 128 + half * 64, 64);
      wire_->endTransmission();
    }
  }
}

// The panel's settings again, without switching it off first (no flicker). If a glitch on the
// wires (plugging something in while powered) confused the chip, it is back within seconds.
bool Oled::refresh() {
  if (!wire_) return false;
  const bool sh = type_ == fw::OledType::SH1106;
  const uint8_t* list = sh ? kSh1106 : kSsd1306;
  const size_t n = sh ? sizeof(kSh1106) : sizeof(kSsd1306);
  bool ok = commands(list + 1, n - 2);  // all but "display off" first and "display on" last
  if (ok && on_) {
    const uint8_t onCmd = 0xAF;
    ok = commands(&onCmd, 1);
  }
  if (ok && contrast_ >= 0) setContrast(static_cast<uint8_t>(contrast_));
  if (ok) ok_ = true;
  return ok;
}

void Oled::setContrast(uint8_t c) {
  contrast_ = c;
  const uint8_t cmd[] = {0x81, c};
  commands(cmd, sizeof(cmd));
}

void Oled::setOn(bool on) {
  on_ = on;
  const uint8_t cmd = on ? 0xAF : 0xAE;
  commands(&cmd, 1);
}

}  // namespace drv
