#include "hal/Hal.h"

#include "config/Config.h"

namespace robot {

void RobotHost::step(uint32_t now, uint32_t secondsOfDay) {
  robot_.tick(now, secondsOfDay);

  const uint8_t duty = robot_.hapticDuty();
  if (duty != lastDuty_) {
    haptics_.setDuty(duty);
    lastDuty_ = duty;
  }

  SoundRequest s;
  while (robot_.popSound(s)) audio_.play(s);

  if (firstFrame_ || now - lastFrame_ >= cfg::kFrameIntervalMs) {
    firstFrame_ = false;
    lastFrame_ = now;
    robot_.render(now);
    const uint8_t c = robot_.powerHints().contrast;
    if (c != lastContrast_) {
      display_.setContrast(c);
      lastContrast_ = c;
    }
    display_.drawFrame(robot_.frame().data(), FrameBuffer::kBytes);
  }
}

}  // namespace robot
