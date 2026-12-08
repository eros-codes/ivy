// vision_eval — runs the robot's vision over a scene made by tools/python/vision_testset.py and
// prints, for every camera frame, where the robot thinks the person is (image coordinates) and
// every vision event it would send. Scored by tools/python/vision_eval.py.
//
//   ./vision_eval scene.gray scene.txt
//
// scene.txt (written by vision_eval.py from scene.json), one line per frame:
//   t_ms  hint(0/1)  tried(0/1)  nFaces  [cx cy size score] * nFaces
// Output:
//   F  t  has  x  y  src        (src: 0 none, 1 face, 2 motion)
//   E  t  EventName  intensity  dirX  dirY
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "config/Config.h"
#include "events/Event.h"
#include "vision/VisionPipeline.h"

using namespace robot;

namespace {

struct FrameIn {
  uint32_t t = 0;
  bool hint = false, tried = false;
  std::vector<FaceObs> faces;
};

void printEvent(const Event& e) {
  std::printf("E %u %s %.3f %.3f %.3f\n", e.t, eventName(e.type), e.intensity, e.dirX, e.dirY);
}

struct NewPipeline {
  VisionPipeline vp;
  NewPipeline() {
    if (std::getenv("VISION_IMU")) vp.setImageEgo(false);  // like the robot: camera movement only from the IMU
  }
  void frame(const uint8_t* gray, const FrameIn& f) {
    Event ev[8];
    int k = vp.processFrame(gray, f.t, f.hint, ev, 8);
    for (int i = 0; i < k; ++i) printEvent(ev[i]);
    if (f.tried) {
      k = vp.onFaces(f.faces.empty() ? nullptr : f.faces.data(), static_cast<int>(f.faces.size()), f.t, ev, 8);
      for (int i = 0; i < k; ++i) printEvent(ev[i]);
    }
    k = vp.update(f.t, ev, 8);
    for (int i = 0; i < k; ++i) printEvent(ev[i]);
    const VisionTarget& tg = vp.target();
    std::printf("F %u %d %.3f %.3f %d", f.t, tg.valid ? 1 : 0, tg.x, tg.y, tg.valid ? (tg.fromFace ? 1 : 2) : 0);
    const VisionDebug& d = vp.debug();
    std::printf(" D %.2f %.2f %d %d %.3f %d\n", d.shiftX, d.shiftY, d.ego ? 1 : 0, d.lighting ? 1 : 0, d.changedRatio, d.blobs);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: %s scene.gray scene.txt\n", argv[0]);
    return 1;
  }
  FILE* fg = std::fopen(argv[1], "rb");
  FILE* ft = std::fopen(argv[2], "r");
  if (!fg || !ft) {
    std::printf("cannot open input\n");
    return 1;
  }
  static NewPipeline newp;
  static uint8_t gray[160 * 120];
  while (std::fread(gray, 1, sizeof(gray), fg) == sizeof(gray)) {
    FrameIn f;
    int hint = 0, tried = 0, nf = 0;
    if (std::fscanf(ft, "%u %d %d %d", &f.t, &hint, &tried, &nf) != 4) break;
    f.t += 1000;  // like the robot: the clock is never 0
    f.hint = hint != 0;
    f.tried = tried != 0;
    for (int i = 0; i < nf; ++i) {
      FaceObs o;
      if (std::fscanf(ft, "%f %f %f %f", &o.cx, &o.cy, &o.size, &o.score) != 4) break;
      f.faces.push_back(o);
    }
    newp.frame(gray, f);
  }
  return 0;
}
