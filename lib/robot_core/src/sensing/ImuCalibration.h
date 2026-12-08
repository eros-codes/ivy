// =============================================================================
// ImuCalibration.h — کالیبره‌ی شتاب‌سنج با سه حالت (آپدیت ۵۱)
//
// دو خطای جدا داریم که IMUCAL قدیمی (آپدیت ۴۹) قاطی‌شان می‌کرد:
//   ۱) خطای صفر خود حسگر (bias): در هر حالتی همان چند میلی‌g است.
//   ۲) کج نصب شدن برد در سر ربات (حدود ۸ درجه در این ربات): ربات صاف ایستاده، ولی حسگر
//      «بالا» را کمی کج می‌بیند. این خطا نیست که کم شود؛ باید چرخاند.
// IMUCAL قدیمی کجی را هم از خواندن‌ها کم می‌کرد؛ پس در حالت ایستاده درست بود ولی خوابیده
// روی پشت یا پهلو تا ۰٫۱۵ g خطا داشت.
//
// حالا سه حالت ثابت: ایستاده، روی پشت، روی پهلو. اندازه‌ی گرانش در هر سه دقیقاً ۱ g است،
// پس مرکز کره‌ای به شعاع ۱ که از هر سه نقطه می‌گذرد = خطای صفر (زاویه‌ی دقیق خوابیدن ربات
// لازم نیست). بعد از کم کردن آن، جهت «ایستاده» همان بالای واقعی است: کوچک‌ترین چرخشی که آن را
// روی محور بالای حسگر می‌برد = جبران کجی (چرخش دور خود محور بالا لازم نیست و حدس زده نمی‌شود).
//   خروجی:  v' = R · (v − b)
// =============================================================================
#pragma once

namespace robot {

struct ImuCal {
  float b[3] = {0.0f, 0.0f, 0.0f};                                    // zero error (g, IMU axes)
  float r[9] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};  // rotation, row-major
  void apply(float x, float y, float z, float& ox, float& oy, float& oz) const {
    const float dx = x - b[0], dy = y - b[1], dz = z - b[2];
    ox = r[0] * dx + r[1] * dy + r[2] * dz;
    oy = r[3] * dx + r[4] * dy + r[5] * dz;
    oz = r[6] * dx + r[7] * dy + r[8] * dz;
  }
  float tiltDeg() const;  // how far the rotation turns (0 = none)
};

enum class ImuCalError {
  Ok,
  PosesTooAlike,  // two of the three poses less than kMinPoseAngleDeg apart
  NoSphere,       // the three readings don't fit a 1 g sphere (moved, or a broken sensor)
  BiasTooBig,     // a zero error beyond what a BMI160 / MPU6050 ever has
  TiltTooBig,     // standing reads more than kMaxTiltDeg from up: it wasn't standing
};
const char* imuCalErrorText(ImuCalError e);

constexpr float kMinPoseAngleDeg = 40.0f;
constexpr float kMaxBiasG = 0.15f;
constexpr float kMaxTiltDeg = 25.0f;

// Only the tilt: bias b, and the standing reading `up` (bias already removed or not: b is taken off).
ImuCal tiltCal(const float b[3], const float up[3], int upAxis, float upSign);

// The three still readings (g, IMU axes). On Ok, `out` holds the zero error and the tilt.
ImuCalError solveThreePose(const float standing[3], const float second[3], const float third[3], int upAxis,
                           float upSign, ImuCal& out);

// Angle between two readings (degrees, 0..180).
float angleDeg(const float a[3], const float b[3]);

}  // namespace robot
