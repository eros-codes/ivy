// imu_replay — feeds a phyphox accelerometer CSV through the robot's IMU classifier.
//   ./imu_replay acceleration.csv
// Record with phyphox → "Acceleration with g" → export CSV (comma separated).
// Columns: time (s), ax, ay, az in m/s². The data is resampled to 200 Hz.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "sensing/ImuClassifier.h"

using namespace robot;

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: %s phyphox.csv\n", argv[0]);
    return 1;
  }
  FILE* f = std::fopen(argv[1], "r");
  if (!f) {
    std::printf("cannot open %s\n", argv[1]);
    return 1;
  }
  struct S { double t; float x, y, z; };
  std::vector<S> data;
  char line[512];
  while (std::fgets(line, sizeof(line), f)) {
    for (char* p = line; *p; ++p)
      if (*p == ';' || *p == '\t' || *p == '"') *p = ',';
    S s;
    char* p = line;
    char* end = nullptr;
    s.t = std::strtod(p, &end);
    if (end == p) continue;  // header
    p = end + 1; s.x = std::strtof(p, &end);
    p = end + 1; s.y = std::strtof(p, &end);
    p = end + 1; s.z = std::strtof(p, &end);
    data.push_back(s);
  }
  std::fclose(f);
  if (data.size() < 10) {
    std::printf("not enough samples\n");
    return 1;
  }
  // Detect "without g" exports: mean magnitude far below 9.81.
  double meanMag = 0;
  for (const S& s : data) meanMag += std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z);
  meanMag /= data.size();
  const bool addG = meanMag < 3.0;
  if (addG) std::printf("note: data looks like 'linear acceleration' (no g); adding 1 g on z.\n");

  ImuClassifier c(200.0f);
  size_t k = 0;
  int events = 0;
  for (double t = data.front().t; t <= data.back().t; t += 0.005) {
    while (k + 1 < data.size() && data[k + 1].t < t) ++k;
    const S& a = data[k];
    const S& b = data[k + 1 < data.size() ? k + 1 : k];
    const double u = b.t > a.t ? (t - a.t) / (b.t - a.t) : 0.0;
    const float g = 9.81f;
    const float ax = static_cast<float>(a.x + (b.x - a.x) * u) / g;
    const float ay = static_cast<float>(a.y + (b.y - a.y) * u) / g;
    const float az = static_cast<float>(a.z + (b.z - a.z) * u) / g + (addG ? 1.0f : 0.0f);
    Event ev[4];
    const int n = c.push(ax, ay, az, static_cast<uint32_t>(t * 1000.0), ev, 4);
    for (int i = 0; i < n; ++i) {
      std::printf("%8.3fs  %-12s  intensity %.2f\n", t, eventName(ev[i].type), ev[i].intensity);
      ++events;
    }
  }
  std::printf("%d events. Tune thresholds in lib/robot_core/src/config/Config.h (IMU section).\n", events);
  return 0;
}
