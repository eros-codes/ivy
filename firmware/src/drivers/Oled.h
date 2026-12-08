// 128x64 OLED over I2C: SH1106 (most 1.3" modules) or SSD1306 (0.96").
// Both are driven in page mode, so the same framebuffer works for either.
#pragma once
#include <Wire.h>

#include <cstddef>
#include <cstdint>

#include "config/FirmwareConfig.h"

namespace drv {

class Oled {
 public:
  bool begin(TwoWire& wire, uint8_t addr, fw::OledType type);
  void flush(const uint8_t* buf1024);   // caller holds the I2C lock
  void setContrast(uint8_t c);
  void setOn(bool on);
  bool ok() const { return ok_; }
  // Sends the settings again (no flicker): a chip confused by a glitch on the wires recovers.
  bool refresh();

 private:
  bool commands(const uint8_t* list, size_t n);
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0x3C;
  uint8_t colOffset_ = 0;  // SH1106 RAM is 132 columns wide → the panel starts at column 2
  bool ok_ = false;
  bool on_ = true;
  int contrast_ = -1;
  fw::OledType type_ = fw::OledType::SH1106;
};

}  // namespace drv
