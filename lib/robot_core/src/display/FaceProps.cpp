// =============================================================================
// FaceProps.cpp — وسیله‌های کنار چهره: غذاها، مسواک، حمام و دفتر نقاشی
// =============================================================================
#include <cmath>
#include <cstdint>
#include <cstring>

#include "config/Config.h"
#include "display/FaceRenderer.h"
#include "util/MathUtil.h"

namespace robot {

namespace {
// ------------------------------------------------------------------ food ----
// '#' = food (eaten bite by bite), '+' = plate / bowl / cutlery (stays), '.' = empty.
const char* const kToast[] = {
  "...#########...",
  ".##..#....#.##.",
  "#.............#",
  "#..#..###...#.#",
  ".#....###....#.",
  ".#..#.....#..#.",
  ".#.......#...#.",
  ".#############.",
  "+++++++++++++++",
};
const char* const kEgg[] = {
  "......######..........",
  "...###......###.......",
  "..#.............##....",
  ".#.....####.......#...",
  "#.....##.###.......#..",
  "#.....######......#...",
  ".##....####......#....",
  "...###.........##.....",
  "......#########.......",
  "++++++++++++++++++++++",
};
const char* const kCereal[] = {  // a bowl with a spoon
  "...................+..",
  ".....#.##.#..##...+...",
  "...##.#..##.#..#.+##..",
  "..#.#..#.#..##.#+..#..",
  "++++++++++++++++++++..",
  ".+..+..+..+..+..+.+...",
  "..+..............+....",
  "...++++++++++++++.....",
  ".......++++++.........",
};
const char* const kKabab[] = {  // chelow kabab: rice, two skewers, a grilled tomato
  "...#######..............",
  ".##.#..#..##............",
  "#..#..#..#..#.#########.",
  "#.#..#..#..#.##.#.#.#.##",
  "#..#..#..#..#.#########.",
  "#.#..#..#..#.#########..",
  "#..#..#..#..##.#.#.#.##.",
  "#############.#########.",
  "++++++++++++++++++++++++",
};
const char* const kNoodles[] = {  // a bowl with chopsticks
  "...............+...+..",
  "..............+...+...",
  "..#.##.#.##..+...+....",
  ".#.#..#.#..#+...+.....",
  "#.##.#..##.#.#.+......",
  "++++++++++++++++++....",
  ".+..............+.....",
  "..+............+......",
  "...++++++++++++.......",
  ".....++++++++.........",
};
const char* const kBurger[] = {
  ".....##########.....",
  "...##..#....#..##...",
  "..#..............#..",
  "..################..",
  ".#.#.#.#.#.#.#.#.#..",
  "..################..",
  "..#..............#..",
  "...##############...",
  "++................++",
  ".++++++++++++++++++.",
};
const char* const kSoup[] = {  // steam (animated) above a bowl
  "....#....#....#.......",
  ".....#....#....#......",
  "....#....#....#.......",
  "..################....",
  "++++++++++++++++++++..",
  ".+..................+.",
  "..+................+..",
  "...++++++++++++++++...",
  ".......++++++++.......",
};
const char* const kPizza[] = {
  "###################",
  "###################",
  ".#..##.......##.#..",
  "..#####...#...##...",
  "...#.##..##..#.....",
  "....#.......#......",
  ".....#.##..#.......",
  "......#.#.#........",
  ".......#.#.........",
  "........#..........",
};
const char* const kSalad[] = {
  "...#..##..#.##..#.....",
  "..#.##..#.##..##.#....",
  ".#.#..##.#..#.#..#....",
  "++++++++++++++++++++..",
  ".+..+..+..+..+..+.+...",
  "..+..............+....",
  "...++++++++++++++.....",
  ".......++++++.........",
};

struct Art {
  const char* const* rows;
  int n;
  bool level;  // true: a bowl, the level goes down; false: eaten from the right
};

#define ART(a, lvl) Art{a, static_cast<int>(sizeof(a) / sizeof(a[0])), lvl}
const Art kArts[] = {
  ART(kToast, false), ART(kEgg, false),     ART(kCereal, true), ART(kKabab, false), ART(kNoodles, true),
  ART(kBurger, false), ART(kSoup, true), ART(kPizza, false), ART(kSalad, true),
};
#undef ART

// What is left of the food, the plate (and crumbs) get a 1-pixel black outline that hugs them
// (update 26). No black box any more: around the food and wherever it has been eaten, the eyes
// stay visible.
void drawFood(FrameBuffer& fb, uint32_t now, int dish, float left, bool crumbs = false) {
  if (dish < 1 || dish > 9) return;
  const Art& a = kArts[dish - 1];
  int w = 0;
  int fx0 = 99, fx1 = -1, fy0 = 99, fy1 = -1;
  for (int r = 0; r < a.n; ++r) {
    const int len = static_cast<int>(std::strlen(a.rows[r]));
    if (len > w) w = len;
    for (int c = 0; c < len; ++c)
      if (a.rows[r][c] == '#') {
        if (c < fx0) fx0 = c;
        if (c > fx1) fx1 = c;
        if (r < fy0) fy0 = r;
        if (r > fy1) fy1 = r;
      }
  }
  // Drawn at 2x: chunky pixel art, big enough to recognise on a 128x64 screen.
  constexpr int S = 2;
  const int x0 = 64 - w * S / 2, y0 = FrameBuffer::H - a.n * S;
  // First every pixel that shows is collected, then each one gets its black outline, then all
  // of them are drawn (so an outline never cuts into a neighbouring pixel of the dish).
  // One bit per pixel (internal RAM is tight): widest dish 24 cells (+1 for the soup's steam)
  // = 50 px + margins, 10 rows = 20 px + margins.
  constexpr int kMaskW = 60, kMaskH = 24;
  uint64_t mask[kMaskH] = {};
  const int mx0 = x0 - 2, my0 = y0 - 2;
  auto put = [&](int x, int y) {
    const int mx = x - mx0, my = y - my0;
    if (mx >= 0 && my >= 0 && mx < kMaskW && my < kMaskH) mask[my] |= uint64_t{1} << mx;
  };
  auto on = [&](int mx, int my) { return ((mask[my] >> mx) & 1u) != 0; };
  auto cell = [&](int x, int y) {
    for (int dy = 0; dy < S; ++dy)
      for (int dx = 0; dx < S; ++dx) put(x + dx, y + dy);
  };
  left = clampf(left, 0.0f, 1.0f);
  const int cut = fx0 + static_cast<int>(std::lround(left * (fx1 - fx0 + 1)));
  const int levelFrom = fy0 + static_cast<int>(std::lround((1.0f - left) * (fy1 - fy0 + 1)));
  static const int kNotch[5] = {0, 1, 2, 1, 0};  // bite marks
  const bool soup = dish == 7;
  for (int r = 0; r < a.n; ++r) {
    const int shift = soup && r < 3 ? static_cast<int>((now / 300u + static_cast<uint32_t>(r)) % 2u) : 0;
    for (int c = 0; a.rows[r][c]; ++c) {
      const char ch = a.rows[r][c];
      if (ch == '+') {
        cell(x0 + c * S, y0 + r * S);
      } else if (ch == '#') {
        bool show;
        if (a.level) show = r >= levelFrom;
        else show = left >= 0.999f || c < cut - kNotch[r % 5];
        if (show) cell(x0 + (c + shift) * S, y0 + r * S);
      }
    }
  }
  if (crumbs) {  // after the meal: a few crumbs next to the plate
    put(60, 61);
    put(66, 60);
    put(70, 61);
  }
  for (int my = 0; my < kMaskH; ++my)
    for (int mx = 0; mx < kMaskW; ++mx)
      if (on(mx, my)) fb.fillRect(mx0 + mx - 1, my0 + my - 1, 3, 3, false);
  for (int my = 0; my < kMaskH; ++my)
    for (int mx = 0; mx < kMaskW; ++mx)
      if (on(mx, my)) fb.setPixel(mx0 + mx, my0 + my);
}

// --------------------------------------------------------------- pictures ---
// Drawn stroke by stroke in a little notebook. Points on a 34 x 11 page; {-1,-1} lifts the pencil.
struct Pt {
  int8_t x, y;
};
constexpr Pt kUp{-1, -1};
const Pt kHouse[] = {{8, 5},  {16, 0}, {24, 5}, kUp, {9, 5}, {9, 10}, {23, 10}, {23, 5}, kUp,
                     {14, 10}, {14, 7}, {17, 7}, {17, 10}, kUp, {19, 6}, {21, 6}, {21, 8}, {19, 8}, {19, 6}};
const Pt kCat[] = {{13, 4},  {12, 0}, {15, 2}, {19, 2}, {22, 0}, {21, 4}, {22, 7}, {19, 10}, {15, 10},
                   {12, 7},  {13, 4}, kUp,     {15, 5}, {15, 5}, kUp,     {19, 5}, {19, 5},  kUp,
                   {17, 7},  {17, 7}, kUp,     {8, 6},  {13, 7}, kUp,     {8, 8},  {13, 8},  kUp,
                   {21, 7},  {26, 6}, kUp,     {21, 8}, {26, 8}};
const Pt kFlower[] = {{17, 10}, {17, 5}, kUp,     {17, 8}, {21, 6}, {17, 7}, kUp,     {17, 4}, {15, 5}, {14, 3},
                      {15, 1},  {17, 2}, {19, 1}, {20, 3}, {19, 5}, {17, 4}, kUp,     {17, 3}, {17, 3}};
const Pt kSun[] = {{15, 3}, {17, 2}, {19, 3}, {20, 5}, {19, 7}, {17, 8}, {15, 7}, {14, 5}, {15, 3}, kUp,
                   {17, 0}, {17, 0}, kUp,     {24, 5}, {22, 5}, kUp,     {10, 5}, {12, 5}, kUp,     {17, 10},
                   {17, 10}, kUp,    {12, 1}, {13, 2}, kUp,     {22, 1}, {21, 2}, kUp,     {12, 9}, {13, 8},
                   kUp,     {22, 9}, {21, 8}};
const Pt kHeart[] = {{17, 10}, {11, 4}, {11, 2}, {13, 0}, {15, 0}, {17, 2},
                     {19, 0},  {21, 0}, {23, 2}, {23, 4}, {17, 10}};
// itself: two eyes, coloured in
const Pt kSelf[] = {{10, 2}, {15, 2}, {15, 9}, {10, 9}, {10, 2}, kUp, {11, 3}, {11, 8}, kUp, {12, 3},
                    {12, 8}, kUp,     {13, 3}, {13, 8}, kUp,     {14, 3}, {14, 8}, kUp, {19, 2}, {24, 2},
                    {24, 9}, {19, 9}, {19, 2}, kUp,     {20, 3}, {20, 8}, kUp,     {21, 3}, {21, 8},
                    kUp,     {22, 3}, {22, 8}, kUp,     {23, 3}, {23, 8}};

// a car (update 26): body with a roof and windows, two wheels, a headlight
const Pt kCar[] = {{6, 8},   {6, 5},   {10, 5},  {13, 2},  {21, 2}, {24, 5}, {28, 5}, {28, 8}, {25, 8}, kUp,
                   {21, 8},  {13, 8},  kUp,      {9, 8},   {6, 8},  kUp,     {10, 5}, {24, 5}, kUp,
                   {17, 2},  {17, 5},  kUp,      {10, 8},  {12, 8}, {13, 9}, {12, 10}, {10, 10}, {9, 9},
                   {10, 8},  kUp,      {22, 8},  {24, 8},  {25, 9}, {24, 10}, {22, 10}, {21, 9}, {22, 8},
                   kUp,      {27, 6},  {27, 6}};

struct Picture {
  const Pt* pts;
  int n;
};
#define PIC(a) Picture{a, static_cast<int>(sizeof(a) / sizeof(a[0]))}
// The order is the one of FaceInput::soloVariant and of the "draw a ..." voice commands.
const Picture kPictures[cfg::kDrawPictureCount] = {PIC(kHouse), PIC(kCat),  PIC(kFlower), PIC(kSun),
                                          PIC(kHeart), PIC(kSelf), PIC(kCar)};
#undef PIC

constexpr float kPicSx = 1.5f, kPicSy = 1.4f;  // page coordinates → pixels

bool isUp(const Pt& p) { return p.x < 0; }

float segLen(const Pt& a, const Pt& b) {
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float l = std::sqrt(dx * dx + dy * dy);
  return l < 1.0f ? 1.0f : l;  // a dot still takes a moment
}

float pictureLength(const Picture& p) {
  float total = 0.0f;
  for (int i = 1; i < p.n; ++i)
    if (!isUp(p.pts[i]) && !isUp(p.pts[i - 1])) total += segLen(p.pts[i - 1], p.pts[i]);
  return total;
}

// Draws the strokes up to `progress` (0..1); returns the pencil tip.
void tracePicture(FrameBuffer* fb, int pic, float progress, int ox, int oy, int& tipX, int& tipY) {
  const Picture& p = kPictures[pic % cfg::kDrawPictureCount];
  float budget = clampf(progress, 0.0f, 1.0f) * pictureLength(p);
  tipX = static_cast<int>(std::lround(p.pts[0].x * kPicSx));
  tipY = static_cast<int>(std::lround(p.pts[0].y * kPicSy));
  for (int i = 1; i < p.n; ++i) {
    const Pt a = p.pts[i - 1], b = p.pts[i];
    if (isUp(a) || isUp(b)) continue;
    const float l = segLen(a, b);
    if (budget <= 0.0f) break;
    float f = budget >= l ? 1.0f : budget / l;
    budget -= l;
    const float ex = a.x + (b.x - a.x) * f, ey = a.y + (b.y - a.y) * f;
    const int x1 = static_cast<int>(std::lround(a.x * kPicSx)), y1 = static_cast<int>(std::lround(a.y * kPicSy));
    const int x2 = static_cast<int>(std::lround(ex * kPicSx)), y2 = static_cast<int>(std::lround(ey * kPicSy));
    if (fb) fb->line(ox + x1, oy + y1, ox + x2, oy + y2);
    tipX = x2;
    tipY = y2;
  }
}

// ------------------------------------------------------------------ bath ----
// XOR so drops show on the eyes too.
void xorPixel(FrameBuffer& fb, int x, int y) {
  if (x < 0 || y < 0 || x >= FrameBuffer::W || y >= FrameBuffer::H) return;
  fb.setPixel(x, y, !fb.getPixel(x, y));
}

void bubble(FrameBuffer& fb, int cx, int cy, int r) {
  fb.fillCircle(cx, cy, r, false);
  fb.circle(cx, cy, r);
  if (r >= 3) fb.setPixel(cx - 1, cy - 1);  // a little shine
}
}  // namespace

// ------------------------------------------------------- drawing hobby -----
void FaceRenderer::drawingState(uint32_t now, const FaceInput& in, int& pic, float& progress, bool& proud) {
  const uint32_t pictureMs = in.drawPictureMs ? in.drawPictureMs : cfg::kDrawPictureMs;
  const uint32_t cycle = pictureMs + cfg::kDrawProudMs;
  const uint32_t t = now - in.soloStart;
  pic = static_cast<int>((in.soloVariant + t / cycle) % static_cast<uint32_t>(cfg::kDrawPictureCount));
  const uint32_t local = t % cycle;
  proud = local >= pictureMs;
  progress = proud ? 1.0f : static_cast<float>(local) / pictureMs;
}

void FaceRenderer::pictureTip(int pic, float progress, int& x, int& y) {
  tracePicture(nullptr, pic, progress, 0, 0, x, y);
}

void FaceRenderer::drawDrawing(FrameBuffer& fb, uint32_t now, const FaceInput& in) {
  int pic = 0;
  float p = 0.0f;
  bool proud = false;
  drawingState(now, in, pic, p, proud);
  const int lift = proud ? 2 : 0;  // holds it up to show you
  const int nx = kPageX - 3, ny = kPageY - 3 - lift, nw = 58, nh = 22;
  fb.fillRect(nx - 1, ny - 2, nw + 2, nh + 2, false);
  fb.rect(nx, ny, nw, nh);
  for (int x = nx + 2; x < nx + nw - 1; x += 4) {  // spiral binding
    fb.setPixel(x, ny - 1);
    fb.setPixel(x, ny + 1);
  }
  int tx = 0, ty = 0;
  tracePicture(&fb, pic, p, kPageX, kPageY - lift, tx, ty);
  if (proud) {
    const int arm = ((now - in.soloStart) / 250u) % 2u ? 3 : 2;
    drawStar(fb, nx - 7, ny + 6, arm);
    drawStar(fb, nx + nw + 6, ny + 8, 5 - arm);
    return;
  }
  // the pencil: tip on the paper, wobbling a little while it draws
  const int px = kPageX + tx, py = kPageY + ty;
  const int wob = static_cast<int>((now / 120u) % 2u);
  fb.line(px + 1, py - 1, px + 7, py - 7 - wob);
  fb.line(px + 2, py - 1, px + 8, py - 7 - wob);
  fb.setPixel(px, py);
  fb.fillRect(px + 7, py - 9 - wob, 3, 2);  // eraser
}

// ---------------------------------------------------------- routine props ---
void FaceRenderer::drawRoutineProps(FrameBuffer& fb, uint32_t now, const FaceInput& in, int ox, int oy) const {
  (void)oy;
  const float p = clampf(in.routineProgress, 0.0f, 1.0f);
  const uint32_t t = now - in.routineStart;
  switch (in.routine) {
    case 1: drawFood(fb, now, in.dish, in.foodLeft); break;  // eating
    case 2:  // yum: the empty plate, a few crumbs
      drawFood(fb, now, in.dish, 0.0f, true);
      break;
    case 3: {  // burp: a little bubble pops out
      drawFood(fb, now, in.dish, 0.0f);
      if (p < 0.5f) {
        const float u = p / 0.5f;
        bubble(fb, 66, 50 - static_cast<int>(u * 14.0f), 2 + static_cast<int>(u * 2.0f));
      }
      break;
    }
    case 4: {  // brushing teeth
      const float sparkleFrom = 1.0f - static_cast<float>(cfg::kSparkleMs) / cfg::kBrushMs;
      if (p >= sparkleFrom) {
        const int arm = 1 + static_cast<int>((t / 120u) % 3u);
        fb.fillRect(54, 45, 21, 19, false);
        drawStar(fb, 64, 54, arm + 2);
        drawStar(fb, 48, 50, arm > 1 ? 2 : 1);
        drawStar(fb, 80, 51, arm == 2 ? 2 : 1);
        break;
      }
      // the toothbrush scrubbing left and right
      const int bx = 52 + static_cast<int>(std::lround(std::sin(now * (2.0f * kPi * 3.0f / 1000.0f)) * 7.0f));
      const int by = 55;
      fb.fillRect(bx - 2, by - 6, 48, 14, false);
      fb.fillRect(bx, by, 16, 4);                                      // head
      for (int x = bx + 1; x <= bx + 14; x += 3) fb.fillRect(x, by - 5, 2, 5);  // bristles
      fb.fillRect(bx + 16, by + 1, 26, 3);                             // handle
      fb.fillRect(bx + 36, by, 6, 5);
      // foam bubbles around the mouth
      static const int kBx[] = {50, 58, 66, 74, 54, 70, 62};
      static const int kBy[] = {47, 45, 46, 48, 51, 52, 50};
      for (int i = 0; i < 7; ++i) {
        const uint32_t ph = (t / 180u + static_cast<uint32_t>(i) * 3u) % 8u;
        if (ph < 6u) bubble(fb, kBx[i], kBy[i] - static_cast<int>(ph / 3u), 2 + static_cast<int>(ph % 2u));
      }
      break;
    }
    case 5: {  // the bath: shower head, drops, foam
      fb.fillRect(53, 0, 23, 6, false);
      fb.fillRect(62, 0, 5, 2);   // pipe
      fb.fillRect(55, 2, 19, 3);  // shower head
      for (int x = 56; x <= 72; x += 3) fb.setPixel(x, 5);
      for (int k = 0; k < 16; ++k) {
        const int x0 = 64 + (k - 8) * 7 + (k % 2 ? 2 : -1);
        const int y = static_cast<int>((t / 18u + static_cast<uint32_t>(k) * 29u) % 60u) + 6;
        const int x = x0 + (x0 - 64) * (y - 6) / 70;  // the spray spreads out a little
        for (int d = 0; d < 3; ++d) {
          xorPixel(fb, x, y + d);
          if (d == 1) xorPixel(fb, x + 1, y + d);
        }
      }
      for (int k = 0; k < 7; ++k) {  // a row of foam bubbles bobbing at the bottom
        const int cx = 6 + k * 19;
        const int r = 3 + static_cast<int>((k * 5u + t / 400u) % 3u);
        const int cy = 63 - static_cast<int>(std::lround(1.0f + std::sin(t / 500.0f + k) * 1.0f));
        bubble(fb, cx, cy, r);
      }
      for (int k = 0; k < 3; ++k) {  // a few rising
        const uint32_t ph = (t / 40u + static_cast<uint32_t>(k) * 37u) % 60u;
        bubble(fb, 20 + k * 44, 58 - static_cast<int>(ph), 1 + static_cast<int>(k % 2));
      }
      break;
    }
    case 6: {  // shaking dry: drops fly off both sides
      const float u = static_cast<float>(t % 500u) / 500.0f;
      for (int k = 0; k < 5; ++k) {
        const int dx = static_cast<int>(22.0f + u * 40.0f) + k * 3;
        const int y = 12 + k * 9 + static_cast<int>(u * 4.0f);
        xorPixel(fb, 64 - dx + ox, y);
        xorPixel(fb, 64 + dx + ox, y + 2);
      }
      break;
    }
    case 7: {  // clean! sparkles around it
      static const int kSx[] = {8, 120, 64, 20, 108, 64};
      static const int kSy[] = {8, 10, 3, 52, 54, 58};
      for (int i = 0; i < 6; ++i) {
        const float ph = std::sin(t / 160.0f + i * 1.7f);
        drawStar(fb, kSx[i], kSy[i], ph > 0.0f ? (ph > 0.6f ? 3 : 2) : 1);
      }
      break;
    }
    default: break;
  }
}

}  // namespace robot
