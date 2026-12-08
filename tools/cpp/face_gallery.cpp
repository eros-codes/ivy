// face_gallery — renders every expression, every tool screen, the hobbies and the daily routine into one PGM image (face_gallery.pgm)
// so you can review the faces without hardware. Open with GIMP, IrfanView, etc.
#include <cstdio>
#include <vector>

#include "display/FaceRenderer.h"

using namespace robot;

namespace {
struct Scene {
  const char* name;
  FaceInput in;
  uint32_t at;  // the moment shown (ms); solo / routine animations start at 1
};

std::vector<Scene> scenes() {
  std::vector<Scene> v;
  for (int e = 0; e < static_cast<int>(Expression::Count); ++e) {
    FaceInput in;
    in.expr = static_cast<Expression>(e);
    v.push_back({expressionName(in.expr), in, 1400});
  }
  auto tool = [&](const char* name, UiMode m, auto&& setup) {
    FaceInput in;
    in.ui.mode = m;
    setup(in.ui);
    v.push_back({name, in, 1400});
  };
  tool("Clock", UiMode::Clock, [](UiView& u) { u.clockHour = 9; u.clockMinute = 41; });
  tool("TimerSetup", UiMode::TimerSetup, [](UiView& u) { u.setupMinutes = 25; });
  tool("Stopwatch", UiMode::Stopwatch, [](UiView& u) { u.stopwatchRunning = true; u.stopwatchElapsedMs = 3 * 60000 + 27400; });
  tool("Dice 5|2", UiMode::Dice, [](UiView& u) { u.toolResultVisible = true; u.diceValue = 5; u.diceValue2 = 2; });
  tool("CoinFlip", UiMode::CoinFlip, [](UiView& u) { u.toolResultVisible = true; u.coinHeads = true; });
  tool("Dice (idle)", UiMode::Dice, [](UiView&) {});

  auto solo = [&](const char* name, uint8_t kind, uint8_t variant, uint32_t at) {
    FaceInput in;
    in.solo = kind;
    in.soloStart = 1;
    in.soloVariant = variant;
    v.push_back({name, in, at});
  };
  solo("Coding", 1, 0, 1400);
  static const char* const kPics[6] = {"Drawing house", "Drawing cat", "Drawing flower", "Drawing sun", "Drawing heart",
                                       "Drawing itself"};
  for (uint8_t p = 0; p < 6; ++p) solo(kPics[p], 4, p, 50000);
  {
    FaceInput in;
    in.solo = 4;
    in.soloStart = 1;
    in.soloVariant = 1;
    in.expr = Expression::Happy;
    v.push_back({"Drawing: proud", in, 77500});
  }

  static const char* const kDishes[9] = {"Toast", "Fried egg", "Cereal", "Chelow kabab", "Noodles",
                                         "Burger", "Soup", "Pizza", "Salad"};
  for (uint8_t d = 1; d <= 9; ++d) {
    FaceInput in;
    in.routine = 1;
    in.routineStart = 1;
    in.dish = d;
    in.foodLeft = 1.0f;
    v.push_back({kDishes[d - 1], in, 1400});
  }
  for (uint8_t d : {1, 4, 7}) {
    FaceInput in;
    in.routine = 1;
    in.routineStart = 1;
    in.dish = d;
    in.foodLeft = 0.45f;
    v.push_back({"half eaten", in, 1400});
  }
  auto routine = [&](const char* name, uint8_t phase, float progress, Expression e, uint32_t at, bool blush = false) {
    FaceInput in;
    in.routine = phase;
    in.routineStart = 1;
    in.routineProgress = progress;
    in.dish = 4;
    in.foodLeft = 0.0f;
    in.expr = e;
    in.blush = blush;
    if (phase == 5) {
      in.bounceBpm = 84.0f;
      in.bounceAmp = 1.5f;
    }
    v.push_back({name, in, at});
  };
  routine("Yum", 2, 0.5f, Expression::Happy, 1400);
  routine("Burp", 3, 0.3f, Expression::Happy, 1400, true);
  routine("Brushing", 4, 0.4f, Expression::Neutral, 1400);
  routine("Brushing: sparkle", 4, 0.95f, Expression::Happy, 1400);
  routine("Bath", 5, 0.4f, Expression::Happy, 6000);
  routine("Shaking dry", 6, 0.4f, Expression::Happy, 1650);
  routine("Clean!", 7, 0.5f, Expression::Happy, 1400);
  return v;
}
}  // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "face_gallery.pgm";
  const std::vector<Scene> all = scenes();
  const int cols = 4, scale = 3, pad = 6;
  const int n = static_cast<int>(all.size());
  const int rows = (n + cols - 1) / cols;
  const int cw = FrameBuffer::W * scale + pad, ch = FrameBuffer::H * scale + pad;
  const int W = cols * cw + pad, H = rows * ch + pad;
  std::vector<uint8_t> img(W * H, 40);

  for (int i = 0; i < n; ++i) {
    FaceRenderer r;
    FrameBuffer fb;
    const Scene& sc = all[i];
    uint32_t t = sc.at - 40 * 33;
    r.begin(3, t);
    for (int k = 0; k < 40; ++k) r.render(t += 33, sc.in, fb);  // settle (no blink mid-frame)
    const int ox = pad + (i % cols) * cw, oy = pad + (i / cols) * ch;
    for (int y = 0; y < FrameBuffer::H; ++y)
      for (int x = 0; x < FrameBuffer::W; ++x) {
        const uint8_t val = fb.getPixel(x, y) ? 235 : 0;
        for (int sy = 0; sy < scale; ++sy)
          for (int sx = 0; sx < scale; ++sx) img[(oy + y * scale + sy) * W + ox + x * scale + sx] = val;
      }
    std::printf("%2d: %s\n", i, sc.name);
  }
  FILE* f = std::fopen(path, "wb");
  if (!f) return 1;
  std::fprintf(f, "P5\n%d %d\n255\n", W, H);
  std::fwrite(img.data(), 1, img.size(), f);
  std::fclose(f);
  std::printf("wrote %s (%dx%d)\n", path, W, H);
  return 0;
}
