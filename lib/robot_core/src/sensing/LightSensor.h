// =============================================================================
// LightSensor.h — نور محیط (LDR) با میانگین‌گیری و hysteresis
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

class LightSensor {
 public:
  // level: 0 = تاریک کامل … 1 = خیلی روشن
  void update(float level, bool available, uint32_t now);
  bool available() const { return available_; }
  float level() const { return level_; }
  bool isDark() const { return dark_; }
  bool darkFor(uint32_t ms, uint32_t now) const { return available_ && dark_ && now - since_ >= ms; }
  bool brightFor(uint32_t ms, uint32_t now) const { return available_ && !dark_ && now - since_ >= ms; }

 private:
  bool init_ = false;
  bool available_ = false;
  float level_ = 0.5f;
  bool dark_ = false;
  uint32_t since_ = 0;
  uint32_t last_ = 0;
};

}  // namespace robot
