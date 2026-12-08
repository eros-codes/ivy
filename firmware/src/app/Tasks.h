// =============================================================================
// Tasks.h — تسک‌های FreeRTOS: IMU، میکروفون (I2S) و ورودی‌های ADS1115 (نور/باتری/لمس پشت)،
// بلندگو و دوربین
// =============================================================================
#pragma once
#include "drivers/AnalogInputs.h"
#include "drivers/CameraInput.h"
#include "drivers/ImuTypes.h"
#include "drivers/ToneSpeaker.h"
#include "drivers/face/FaceDetector.h"

namespace app {

struct TaskDevices {
  drv::IImu* imu;          // BMI160 or MPU6050 (may be nullptr if none found)
  drv::AnalogBus* analog;
  drv::ToneSpeaker* speaker;
  drv::CameraInput* camera;
  drv::FaceDetector* face;  // may fail to load: then the robot follows motion only
};

void startTasks(const TaskDevices& d);

}  // namespace app
