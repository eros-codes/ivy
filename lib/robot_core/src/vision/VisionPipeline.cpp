#include "vision/VisionPipeline.h"

#include <cmath>
#include <cstring>

namespace robot {

namespace {

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline bool solve2(float a, float b, float d, float r0, float r1, float minDet, float& x0, float& x1) {
  const float det = a * d - b * b;
  if (det < minDet) return false;
  x0 = (d * r0 - b * r1) / det;
  x1 = (a * r1 - b * r0) / det;
  return true;
}

}  // namespace

VisionPipeline::VisionPipeline() { reset(); }

void VisionPipeline::reset() {
  havePrev_ = false;
  for (float& n : noise_) n = cfg::kVisionNoiseInit;
  std::memset(mask_, 0, sizeof(mask_));
  std::memset(flat_, 0, sizeof(flat_));
  nBlobs_ = 0;
  calmFrames_ = 0;
  warmup_ = cfg::kVisionWarmupFrames;
  haveMeas_ = false;
  dbg_ = VisionDebug();
  peek_.reset();
}

float VisionPipeline::gazeX(float imgX) {
  return clampf((cfg::kCameraMirror ? -imgX : imgX) * cfg::kVisionGazeGainX, -1.0f, 1.0f);
}
float VisionPipeline::gazeY(float imgY) { return clampf(imgY * cfg::kVisionGazeGainY, -1.0f, 1.0f); }

// ------------------------------------------------------------------ frames --
void VisionPipeline::prepare(const uint8_t* g) {
  cur_ = g;
  uint32_t sum = 0;
  uint64_t sq = 0;
  for (int i = 0; i < kW * kH; ++i) {
    sum += g[i];
    sq += static_cast<uint32_t>(g[i]) * g[i];
  }
  curMean_ = static_cast<float>(sum) / (kW * kH);
  float var = static_cast<float>(sq) / (kW * kH) - curMean_ * curMean_;
  curSd_ = std::sqrt(var > 0.0f ? var : 0.0f);
  if (curSd_ < cfg::kVisionMinSd) curSd_ = cfg::kVisionMinSd;  // dark / flat: don't blow up the sensor noise
  const float k = 1.0f / (4.0f * curSd_);
  for (int y = 0; y < kH2; ++y)
    for (int x = 0; x < kW2; ++x) {
      const uint8_t* p = g + (2 * y) * kW + 2 * x;
      half_[y * kW2 + x] = (p[0] + p[1] + p[kW] + p[kW + 1] - 4.0f * curMean_) * k;
    }
  for (int y = 0; y < kCH; ++y)
    for (int x = 0; x < kCW; ++x) {
      const float* p = half_ + (2 * y) * kW2 + 2 * x;
      cell_[y * kCW + x] = 0.25f * (p[0] + p[1] + p[kW2] + p[kW2 + 1]);
    }
}

// How far did the whole picture move since the last frame (cur(x) = prev(x - t))? A coarse
// search over whole cells, then sub-pixel Lucas–Kanade on 80x60. Residuals are weighted down
// when large, so a moving person can't drag the answer; then each quarter of the picture is
// asked on its own — only if most of them agree did the camera (not something in it) move.
// t in pixels of 160x120. Returns false if the picture has too little texture to tell.
bool VisionPipeline::registerFrames(float& tx, float& ty, int& agree, bool selfMoving) {
  constexpr int R = cfg::kVisionCoarseCells;
  tx = ty = 0.0f;
  agree = 0;
  // 0) Most of the time nothing at all happened: the picture is the same as before, down to
  // sensor noise. Then there is no camera movement to look for (the expensive part below).
  if (!selfMoving) {
    float c = 0.0f;
    for (int y = R; y < kCH - R; ++y)
      for (int x = R; x < kCW - R; ++x) {
        const float d = std::fabs(cell_[y * kCW + x] - prevCell_[y * kCW + x]);
        c += d < 1.0f ? d : 1.0f;
      }
    if (c < cfg::kVisionStillCost * (kCW - 2 * R) * (kCH - 2 * R)) return true;
  }
  // 1) coarse: whole cells (4 px), ±kVisionCoarseCells
  float best = 1e30f, cost0 = 0.0f;
  int bsx = 0, bsy = 0;
  for (int sy = -R; sy <= R; ++sy)
    for (int sx = -R; sx <= R; ++sx) {
      float c = 0.0f;
      for (int y = R; y < kCH - R; ++y)
        for (int x = R; x < kCW - R; ++x) {
          const float d = std::fabs(cell_[y * kCW + x] - prevCell_[(y - sy) * kCW + (x - sx)]);
          c += d < 1.0f ? d : 1.0f;
        }
      if (sx == 0 && sy == 0) cost0 = c;
      if (c < best - 1e-6f || (c <= best + 1e-6f && sx * sx + sy * sy < bsx * bsx + bsy * bsy)) {
        best = c;
        bsx = sx;
        bsy = sy;
      }
    }
  float t0 = 0.0f, t1 = 0.0f;  // in 80x60 pixels
  if ((bsx != 0 || bsy != 0) && best < cfg::kVisionCoarseGain * cost0) {
    t0 = 2.0f * bsx;
    t1 = 2.0f * bsy;
  }

  // 2) fine: robust Lucas–Kanade, a few steps (sums kept per ninth of the picture)
  constexpr int NQ = 9;
  float qa[NQ], qb[NQ], qd[NQ], qr0[NQ], qr1[NQ];
  bool ok = false;
  for (int it = 0; it < cfg::kVisionLkIters; ++it) {
    const int m = 2 + static_cast<int>(std::fabs(t0) > std::fabs(t1) ? std::fabs(t0) : std::fabs(t1));
    for (int q = 0; q < NQ; ++q) qa[q] = qb[q] = qd[q] = qr0[q] = qr1[q] = 0.0f;
    // the same sub-pixel shift for every pixel: the bilinear weights are computed once
    const int ox = static_cast<int>(std::floor(-t0)), oy = static_cast<int>(std::floor(-t1));
    const float fx = -t0 - ox, fy = -t1 - oy;
    const float w00 = (1 - fx) * (1 - fy), w01 = fx * (1 - fy), w10 = (1 - fx) * fy, w11 = fx * fy;
    for (int y = m; y < kH2 - m; ++y)
      for (int x = m; x < kW2 - m; ++x) {
        const float* pp = prevHalf_ + (y + oy) * kW2 + (x + ox);  // m keeps this inside the picture
        const float p = w00 * pp[0] + w01 * pp[1] + w10 * pp[kW2] + w11 * pp[kW2 + 1];
        // the gradient of this frame stands in for the moved last frame's (they line up once
        // aligned): one sample per pixel instead of five
        const int i = y * kW2 + x;
        const float gx = 0.5f * (half_[i + 1] - half_[i - 1]);
        const float gy = 0.5f * (half_[i + kW2] - half_[i - kW2]);
        const float r = half_[i] - p;
        const float u = r / cfg::kVisionRobustK;
        const float w = 1.0f / (1.0f + u * u);
        const int q = (x * 3) / kW2 + 3 * ((y * 3) / kH2);
        qa[q] += w * gx * gx;
        qb[q] += w * gx * gy;
        qd[q] += w * gy * gy;
        qr0[q] -= w * r * gx;
        qr1[q] -= w * r * gy;
      }
    float a = 0, b = 0, d = 0, r0 = 0, r1 = 0;
    for (int q = 0; q < NQ; ++q) {
      a += qa[q];
      b += qb[q];
      d += qd[q];
      r0 += qr0[q];
      r1 += qr1[q];
    }
    float d0, d1;
    ok = solve2(a, b, d, r0, r1, cfg::kVisionMinTexture * NQ, d0, d1);
    if (!ok) break;
    d0 = clampf(d0, -2.0f, 2.0f);
    d1 = clampf(d1, -2.0f, 2.0f);
    t0 += d0;
    t1 += d1;
    if (d0 * d0 + d1 * d1 < 0.0025f) break;
  }
  // Each ninth on its own, from the last step's sums (relative to the answer). A person, even
  // close up, rarely covers most of the picture; the room around them does.
  agree = 0;
  int textured = 0;
  if (ok) {
    const float tol = cfg::kVisionAgreeTol + cfg::kVisionAgreeRel * std::sqrt(t0 * t0 + t1 * t1);
    for (int q = 0; q < NQ; ++q) {
      float d0, d1;
      if (!solve2(qa[q], qb[q], qd[q], qr0[q], qr1[q], cfg::kVisionMinTexture / 4.0f, d0, d1)) continue;
      ++textured;
      if (d0 * d0 + d1 * d1 < tol * tol) ++agree;
    }
  }
  if (textured < cfg::kVisionEgoMinRegions || agree < cfg::kVisionEgoAgreeFrac * textured) agree = -agree;  // not enough
  tx = 2.0f * t0;
  ty = 2.0f * t1;
  return ok;
}

// Every 4x4 cell vs the same cell in the last frame (moved back by the camera's shift). The
// last frame's patch is fitted to this one with its own brightness and contrast: light makes
// patterns brighter or darker, moving things change the pattern. What's left over is compared
// with the cell's own noise plus what a small mis-alignment would leave on its edges.
void VisionPipeline::detectChanges(float tx, float ty, bool compensated) {
  const float kc = 1.0f / curSd_, kp = 1.0f / prevSd_;
  const float u = cfg::kVisionAlignErrPx + (compensated ? cfg::kVisionAlignErrRel * std::sqrt(tx * tx + ty * ty) : 0.0f);
  uint8_t s[kCells];
  int flatN = 0;
  // After the camera moved, the edge it moved away from shows things the last frame never saw.
  const int ex0 = compensated ? static_cast<int>(std::ceil(tx > 0 ? tx : 0.0f)) + 1 : 0;
  const int ex1 = compensated ? static_cast<int>(std::ceil(tx < 0 ? -tx : 0.0f)) + 1 : 0;
  const int ey0 = compensated ? static_cast<int>(std::ceil(ty > 0 ? ty : 0.0f)) + 1 : 0;
  const int ey1 = compensated ? static_cast<int>(std::ceil(ty < 0 ? -ty : 0.0f)) + 1 : 0;
  const int ox = static_cast<int>(std::floor(-tx)), oy = static_cast<int>(std::floor(-ty));
  const float fx = -tx - ox, fy = -ty - oy;
  const float w00 = (1 - fx) * (1 - fy), w01 = fx * (1 - fy), w10 = (1 - fx) * fy, w11 = fx * fy;
  for (int cy = 0; cy < kCH; ++cy)
    for (int cx = 0; cx < kCW; ++cx) {
      if (cx * 4 < ex0 || cx * 4 + 4 > kW - ex1 || cy * 4 < ey0 || cy * 4 + 4 > kH - ey1) {
        s[cy * kCW + cx] = 0;
        flat_[cy * kCW + cx] = 0;
        continue;
      }
      float mc, mp, vc, vp, cov, G;
      if (!compensated) {
        // The usual case (the camera didn't move): whole-number sums of the raw pixels, then the
        // brightness/contrast normalisation applied to the sums — the same numbers, much cheaper.
        int32_t Sc = 0, Sp = 0, Scc = 0, Spp = 0, Scp = 0, Gi = 0;
        for (int j = 0; j < 4; ++j) {
          const int y = cy * 4 + j;
          const uint8_t* rc = cur_ + y * kW + cx * 4;
          const uint8_t* rp = prev_ + y * kW + cx * 4;
          for (int i = 0; i < 4; ++i) {
            const int32_t c = rc[i], p = rp[i];
            Sc += c;
            Sp += p;
            Scc += c * c;
            Spp += p * p;
            Scp += c * p;
            const int x = cx * 4 + i;
            if (x + 1 < kW && y + 1 < kH) {
              const int32_t gx = rp[i + 1] - p, gy = rp[i + kW] - p;
              Gi += gx * gx + gy * gy;
            }
          }
        }
        const float ac = Sc / 16.0f, ap = Sp / 16.0f;
        mc = (ac - curMean_) * kc;
        mp = (ap - prevMean_) * kp;
        vc = (Scc / 16.0f - ac * ac) * kc * kc;
        vp = (Spp / 16.0f - ap * ap) * kp * kp;
        cov = (Scp / 16.0f - ac * ap) * kc * kp;
        G = Gi * kp * kp;
      } else {
        float Sc = 0, Sp = 0, Scc = 0, Spp = 0, Scp = 0;
        G = 0;
        for (int j = 0; j < 4; ++j)
          for (int i = 0; i < 4; ++i) {
            const int x = cx * 4 + i, y = cy * 4 + j;
            const float c = (cur_[y * kW + x] - curMean_) * kc;
            // (the cells near the edges were skipped above, so this stays inside the picture)
            const uint8_t* pp = prev_ + (y + oy) * kW + (x + ox);
            const float p = (w00 * pp[0] + w01 * pp[1] + w10 * pp[kW] + w11 * pp[kW + 1] - prevMean_) * kp;
            Sc += c;
            Sp += p;
            Scc += c * c;
            Spp += p * p;
            Scp += c * p;
            if (x + 1 < kW && y + 1 < kH) {
              const float gx = (prev_[y * kW + x + 1] - prev_[y * kW + x]) * kp;
              const float gy = (prev_[(y + 1) * kW + x] - prev_[y * kW + x]) * kp;
              G += gx * gx + gy * gy;
            }
          }
        mc = Sc / 16;
        mp = Sp / 16;
        vc = Scc / 16 - mc * mc;
        vp = Spp / 16 - mp * mp;
        cov = Scp / 16 - mc * mp;
      }
      float res;  // what the last patch can't explain with brightness + contrast of its own
      if (vp > cfg::kVisionFlatVar) {
        const float gain = cov / vp;
        res = vc - cov * gain;
        if (gain < cfg::kVisionGainMin || gain > cfg::kVisionGainMax) res = vc + vp;  // pattern gone / inverted
      } else {
        res = vc;  // the last patch was flat: anything with a pattern now is new
      }
      if (res < 0.0f) res = 0.0f;
      const int i = cy * kCW + cx;
      const float thr = cfg::kVisionChangeK * (noise_[i] + (G / 16) * u * u) + cfg::kVisionChangeMin;
      s[i] = res > thr ? 1 : 0;
      flat_[i] = !s[i] && std::fabs(mc - mp) > cfg::kVisionFlatDiff ? 1 : 0;
      flatN += flat_[i];
      if (warmup_ > 0 && !compensated) {  // just started / the light jumped: every cell teaches the grain
        noise_[i] += cfg::kVisionNoiseWarmRate * (res - noise_[i]);
        noise_[i] = clampf(noise_[i], cfg::kVisionNoiseMin, cfg::kVisionNoiseMax);
      } else if (!s[i] && !flat_[i] && !compensated) {  // learn the cell's noise while it's calm
        noise_[i] += cfg::kVisionNoiseRate * (res - noise_[i]);
        noise_[i] = clampf(noise_[i], cfg::kVisionNoiseMin, cfg::kVisionNoiseMax);
      }
    }
  // An isolated changed cell is noise; a changed cell next to another is a thing. Brightness-
  // only changes count where they touch a moving thing (the flat inside of a sleeve).
  int changed = 0;
  for (int cy = 0; cy < kCH; ++cy)
    for (int cx = 0; cx < kCW; ++cx) {
      const int i = cy * kCW + cx;
      mask_[i] = 0;
      if (!s[i]) continue;
      int nb = 0;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int x = cx + dx, y = cy + dy;
          if ((dx || dy) && x >= 0 && y >= 0 && x < kCW && y < kCH) nb += s[y * kCW + x];
        }
      if (nb >= 1) {
        mask_[i] = 1;
        ++changed;
      }
    }
  for (int cy = 0; cy < kCH; ++cy)
    for (int cx = 0; cx < kCW; ++cx) {
      const int i = cy * kCW + cx;
      if (!flat_[i] || mask_[i]) continue;
      bool touch = false;
      if (cx > 0 && mask_[i - 1] == 1) touch = true;
      if (cx + 1 < kCW && mask_[i + 1] == 1) touch = true;
      if (cy > 0 && mask_[i - kCW] == 1) touch = true;
      if (cy + 1 < kCH && mask_[i + kCW] == 1) touch = true;
      if (touch) {
        mask_[i] = 2;
        ++changed;
      }
    }
  for (uint8_t& m : mask_) m = m ? 1 : 0;
  dbg_.changedRatio = static_cast<float>(changed) / kCells;
  float grain = 0.0f;
  for (int i = 0; i < kCells; ++i) grain += noise_[i];
  dbg_.grain = grain / kCells;
  // The light changed (a lamp, the sun, the camera's exposure catching up): a lot of the
  // picture got brighter/darker, or the whole picture did at once.
  const float jump = std::fabs(curMean_ - prevMean_);
  dbg_.lighting = static_cast<float>(flatN) / kCells > cfg::kVisionLightRatio ||
                  jump > cfg::kVisionLightJumpRel * prevMean_ + cfg::kVisionLightJumpAbs;
}

// Connected groups of changed cells (8-neighbours), biggest first.
int VisionPipeline::findBlobs() {
  std::memset(label_, 0, sizeof(label_));
  nBlobs_ = 0;
  int next = 1;
  for (int start = 0; start < kCells; ++start) {
    if (!mask_[start] || label_[start]) continue;
    Blob b;
    b.x0 = b.x1 = start % kCW;
    b.y0 = b.y1 = start / kCW;
    int sp = 0;
    stack_[sp++] = static_cast<int16_t>(start);
    label_[start] = static_cast<uint8_t>(next > 255 ? 255 : next);
    float sx = 0, sy = 0;
    while (sp > 0) {
      const int i = stack_[--sp];
      const int x = i % kCW, y = i / kCW;
      ++b.area;
      sx += x;
      sy += y;
      b.x0 = x < b.x0 ? x : b.x0;
      b.x1 = x > b.x1 ? x : b.x1;
      b.y0 = y < b.y0 ? y : b.y0;
      b.y1 = y > b.y1 ? y : b.y1;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= kCW || ny >= kCH) continue;
          const int j = ny * kCW + nx;
          if (mask_[j] && !label_[j] && sp < kCells) {
            label_[j] = label_[start];
            stack_[sp++] = static_cast<int16_t>(j);
          }
        }
    }
    ++next;
    if (b.area < cfg::kVisionMinBlobCells) continue;
    b.cx = sx / b.area;
    b.cy = sy / b.area;
    // keep the biggest kMaxBlobs, sorted
    int pos = nBlobs_ < kMaxBlobs ? nBlobs_ : kMaxBlobs;
    while (pos > 0 && blobs_[pos - 1].area < b.area) {
      if (pos < kMaxBlobs) blobs_[pos] = blobs_[pos - 1];
      --pos;
    }
    if (pos < kMaxBlobs) {
      blobs_[pos] = b;
      if (nBlobs_ < kMaxBlobs) ++nBlobs_;
    }
  }
  return nBlobs_;
}

// Where a moving person's head probably is: the middle of the top part of the moving thing.
void VisionPipeline::blobHead(const Blob& b, float& x, float& y) const {
  const float hy = b.y0 + cfg::kHeadFromTop * (b.y1 - b.y0);
  x = (b.cx + 0.5f) / kCW * 2.0f - 1.0f;
  y = (hy + 0.5f) / kCH * 2.0f - 1.0f;
}

// The moving pieces that make one person with blob `seed`: everything within
// kVisionGroupGap of the group's box. Their head: the middle of the group (by area, so a
// waving hand doesn't pull far), the top part of the group's box.
void VisionPipeline::groupHead(int seed, float& x, float& y) const {
  bool in[kMaxBlobs] = {};
  in[seed] = true;
  int x0 = blobs_[seed].x0, x1 = blobs_[seed].x1, y0 = blobs_[seed].y0, y1 = blobs_[seed].y1;
  const int gapX = static_cast<int>(cfg::kVisionGroupGap * kCW / 2.0f + 0.5f);
  const int gapY = static_cast<int>(cfg::kVisionGroupGap * kCH / 2.0f + 0.5f);
  for (bool grew = true; grew;) {
    grew = false;
    for (int i = 0; i < nBlobs_; ++i) {
      if (in[i]) continue;
      const Blob& b = blobs_[i];
      if (b.x1 < x0 - gapX || b.x0 > x1 + gapX || b.y1 < y0 - gapY || b.y0 > y1 + gapY) continue;
      in[i] = true;
      grew = true;
      x0 = b.x0 < x0 ? b.x0 : x0;
      x1 = b.x1 > x1 ? b.x1 : x1;
      y0 = b.y0 < y0 ? b.y0 : y0;
      y1 = b.y1 > y1 ? b.y1 : y1;
    }
  }
  float sx = 0.0f, sa = 0.0f;
  for (int i = 0; i < nBlobs_; ++i)
    if (in[i]) {
      sx += blobs_[i].cx * blobs_[i].area;
      sa += blobs_[i].area;
    }
  const float cx = 0.0f * (sx / sa) + 1.0f * (0.5f * (x0 + x1));  // half by area, half the box
  const float hy = y0 + cfg::kHeadFromTop * (y1 - y0);
  x = (cx + 0.5f) / kCW * 2.0f - 1.0f;
  y = (hy + 0.5f) / kCH * 2.0f - 1.0f;
}

// ----------------------------------------------------------------- tracking --
int VisionPipeline::emitMoved(uint32_t now, bool big, Event* out, int maxOut, int count) {
  if (!anyMovedEvent_ || now - lastMovedEventAt_ >= cfg::kPersonMovedMinGapMs || big) {
    if (count < maxOut)
      out[count++] = makeEvent(EventType::PersonMoved, now, big ? 1.0f : 0.0f, gazeX(target_.x), gazeY(target_.y));
    movedX_ = target_.x;
    movedY_ = target_.y;
    lastMovedEventAt_ = now;
    anyMovedEvent_ = true;
  }
  return count;
}

int VisionPipeline::track(uint32_t now, bool suppressed, Event* out, int maxOut) {
  int count = 0;
  // The robot moved: the person didn't; where they are in the picture moved with the camera.
  if (target_.valid && dbg_.ego) {
    target_.x = clampf(target_.x + dbg_.shiftX / (kW / 2), -1.2f, 1.2f);
    target_.y = clampf(target_.y + dbg_.shiftY / (kH / 2), -1.2f, 1.2f);
    measX_ += dbg_.shiftX / (kW / 2);
    measY_ += dbg_.shiftY / (kH / 2);
  }
  if (target_.fromFace && now - lastFaceAt_ > cfg::kVisionFaceHoldMs) target_.fromFace = false;
  if (target_.valid && now - lastSeenAt_ > cfg::kVisionTargetHoldMs) target_.valid = false;
  if (suppressed || dbg_.lighting) return count;
  if (nBlobs_ == 0) {
    // Walked out of the picture: last seen moving at its edge, going out, and nothing since —
    // gone now, not three minutes from now (update 23).
    if (present_ && target_.valid && !target_.fromFace && haveMeas_ && now - lastMeasAt_ >= cfg::kVisionExitMs &&
        now - lastMeasAt_ <= cfg::kVisionExitMs + cfg::kVisionCatchUpMs && std::fabs(measX_) >= cfg::kVisionExitEdge &&
        vx_ * (measX_ > 0.0f ? 1.0f : -1.0f) >= cfg::kVisionExitSpeed) {
      present_ = false;
      target_.valid = false;
      haveMeas_ = false;
      if (count < maxOut) out[count++] = makeEvent(EventType::PersonLeft, now, 1.0f, gazeX(measX_), gazeY(measY_));
      return count;
    }
    // They just stopped: the eyes were following smoothly, a step behind. Finish the step to
    // where they were last seen moving instead of stopping halfway (update 23).
    if (target_.valid && !target_.fromFace && haveMeas_ && now - lastMeasAt_ <= cfg::kVisionCatchUpMs) {
      target_.x += cfg::kVisionMotionGain * (measX_ - target_.x);
      target_.y += cfg::kVisionMotionGain * (measY_ - target_.y);
      if (count < maxOut) out[count++] = makeEvent(EventType::PersonTrack, now, 0.0f, gazeX(target_.x), gazeY(target_.y));
      const float dx = target_.x - movedX_, dy = target_.y - movedY_;
      if (dx * dx + dy * dy > cfg::kVisionCatchUpEmit * cfg::kVisionCatchUpEmit)
        count = emitMoved(now, false, out, maxOut, count);
    }
    return count;
  }

  lastMotionAt_ = now;  // something real moved: someone is around
  const Blob& top = blobs_[0];
  const bool bigNow = static_cast<float>(top.area) / kCells >= cfg::kMotionBigRatio;
  if (!target_.valid) {
    if (top.area < cfg::kVisionAppearCells) return count;
    blobHead(top, target_.x, target_.y);
    haveMeas_ = false;
    target_.valid = true;
    target_.fromFace = false;
    target_.size = 0.0f;
    lastSeenAt_ = now;
    if (!present_) {
      present_ = true;
      if (count < maxOut)
        out[count++] = makeEvent(EventType::PersonAppeared, now, 1.0f, gazeX(target_.x), gazeY(target_.y));
      lastMovedEventAt_ = now;
      anyMovedEvent_ = true;
      return count;
    }
    return emitMoved(now, bigNow, out, maxOut, count);
  }
  // The moving thing nearest to the person we follow (a face known recently: only right there).
  const bool face = target_.fromFace;
  const float gate = cfg::kVisionTrackGate + (face ? target_.size : cfg::kVisionTrackGateNoFace);
  int near = -1;
  float nearD = 1e9f, nx = 0, ny = 0;
  for (int i = 0; i < nBlobs_; ++i) {
    float hx, hy;
    blobHead(blobs_[i], hx, hy);
    // distance to the box of the blob, not its centre: a waving arm next to the head counts
    const float bx0 = (blobs_[i].x0 + 0.0f) / kCW * 2 - 1, bx1 = (blobs_[i].x1 + 1.0f) / kCW * 2 - 1;
    const float by0 = (blobs_[i].y0 + 0.0f) / kCH * 2 - 1, by1 = (blobs_[i].y1 + 1.0f) / kCH * 2 - 1;
    const float dx = target_.x < bx0 ? bx0 - target_.x : (target_.x > bx1 ? target_.x - bx1 : 0.0f);
    const float dy = target_.y < by0 ? by0 - target_.y : (target_.y > by1 ? target_.y - by1 : 0.0f);
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d < nearD) {
      nearD = d;
      near = i;
      nx = hx;
      ny = hy;
    }
  }
  if (near >= 0 && nearD <= gate) {
    // One person moving makes several pieces: a plain shirt changes only at its two edges, an
    // arm swings apart from the head. Without a face, every piece close to that one belongs to
    // the same person: aim at the top middle of all of them together (update 23).
    if (!face) groupHead(near, nx, ny);
    // a face is better than "the top of a moving thing": motion only nudges it between faces
    const float g = face ? cfg::kVisionMotionGainFace : cfg::kVisionMotionGain;
    target_.x += g * (nx - target_.x);
    target_.y += g * (ny - target_.y);
    // how fast the moving person goes sideways (image widths per second, smoothed)
    if (haveMeas_ && now - lastMeasAt_ > 0 && now - lastMeasAt_ <= cfg::kVisionCatchUpMs) {
      const float v = (nx - measX_) * 1000.0f / static_cast<float>(now - lastMeasAt_);
      vx_ += cfg::kVisionSpeedGain * (v - vx_);
    } else {
      vx_ = 0.0f;
    }
    measX_ = nx;
    measY_ = ny;
    lastMeasAt_ = now;
    haveMeas_ = true;
    lastSeenAt_ = now;
    const bool big = static_cast<float>(blobs_[near].area) / kCells >= cfg::kMotionBigRatio;
    // update 51: every frame, for the eyes already on this person (PersonMoved stays 2 a second)
    if (count < maxOut) out[count++] = makeEvent(EventType::PersonTrack, now, 0.0f, gazeX(target_.x), gazeY(target_.y));
    return emitMoved(now, big, out, maxOut, count);
  }
  // Movement elsewhere only takes over when the one we followed has been quiet for a while.
  if (top.area >= cfg::kVisionSwitchCells && now - lastSeenAt_ >= cfg::kVisionSwitchMs) {
    blobHead(top, target_.x, target_.y);
    haveMeas_ = false;
    target_.fromFace = false;
    target_.size = 0.0f;
    lastSeenAt_ = now;
    return emitMoved(now, bigNow, out, maxOut, count);
  }
  // Hands waving, someone behind: things are happening (the robot gets livelier), but the eyes
  // stay on the person.
  return emitMoved(now, bigNow, out, maxOut, count);
}

int VisionPipeline::processFrame(const uint8_t* gray, uint32_t now, bool selfMoving, Event* out, int maxOut) {
  prepare(gray);
  dbg_.shiftX = dbg_.shiftY = 0.0f;
  dbg_.ego = dbg_.suppressed = dbg_.lighting = false;
  dbg_.agree = 0;
  dbg_.changedRatio = 0.0f;
  dbg_.blobs = 0;
  dbg_.biggest = 0.0f;
  int count = 0;
  if (havePrev_) {
    float tx = 0, ty = 0;
    int agree = 0;
    // Without a word from the motion sensor (and if it is trusted over the picture), the camera
    // is still: no need to look for its movement.
    const bool look = selfMoving || imageEgo_;
    const bool textured = look ? registerFrames(tx, ty, agree, selfMoving) : true;
    const float mag = std::sqrt(tx * tx + ty * ty);
    dbg_.agree = agree;
    // The camera moved if the whole picture moved together — or the robot says so itself.
    const bool moved = (textured && mag >= cfg::kVisionEgoMinPx && agree > 0) || selfMoving;
    if (moved && textured) {
      dbg_.shiftX = tx;
      dbg_.shiftY = ty;
    }
    dbg_.ego = moved;
    const bool big = selfMoving || (moved && mag >= cfg::kVisionEgoSuppressPx);
    calmFrames_ = big ? 0 : (calmFrames_ < 1000 ? calmFrames_ + 1 : calmFrames_);
    detectChanges(dbg_.shiftX, dbg_.shiftY, dbg_.ego && textured);
    // Changes all over the picture at once (light, blur, the camera shaking) are not a person.
    const bool scrambled = dbg_.changedRatio > cfg::kVisionScrambledRatio;
    // The lights switched on / off (the whole picture a lot brighter or darker at once — far more
    // than someone stepping in): the grain of the picture changes with it, learn it again.
    if (std::fabs(curMean_ - prevMean_) > cfg::kVisionRewarmJumpRel * prevMean_ && warmup_ < cfg::kVisionRewarmFrames)
      warmup_ = cfg::kVisionRewarmFrames;
    // Too dark to see anyone: what changes there is the sensor's grain (update 33).
    const bool tooDark = curMean_ < cfg::kVisionDarkMean;
    dbg_.suppressed = big || scrambled || calmFrames_ < cfg::kVisionSettleFrames || warmup_ > 0 || tooDark;
    if (warmup_ > 0 && !big) --warmup_;
    if (!dbg_.suppressed && !dbg_.lighting) {
      findBlobs();
      dbg_.blobs = nBlobs_;
      dbg_.biggest = nBlobs_ ? static_cast<float>(blobs_[0].area) / kCells : 0.0f;
    } else {
      nBlobs_ = 0;
      std::memset(mask_, 0, sizeof(mask_));
    }
    count = track(now, dbg_.suppressed, out, maxOut);
    // Peekaboo: hidden behind the hands? back again?
    // "still": nothing moving at all (the picture to compare with is taken only then)
    const bool still = !dbg_.suppressed && nBlobs_ == 0 && dbg_.changedRatio < cfg::kPeekRefCalmRatio;
    const int k = peek_.frame(cell_, curMean_, still, selfMoving, present_, target_.x, target_.y, now,
                              out + count, maxOut - count);
    for (int i = count; i < count + k; ++i) {
      out[i].dirX = gazeX(out[i].dirX);
      out[i].dirY = gazeY(out[i].dirY);
    }
    count += k;
  }
  std::memcpy(prev_, gray, sizeof(prev_));
  std::memcpy(prevHalf_, half_, sizeof(prevHalf_));
  std::memcpy(prevCell_, cell_, sizeof(prevCell_));
  prevMean_ = curMean_;
  prevSd_ = curSd_;
  havePrev_ = true;
  cur_ = nullptr;
  return count;
}

int VisionPipeline::onFaces(const FaceObs* faces, int n, uint32_t now, Event* out, int maxOut) {
  if (n <= 0 || !faces) {
    peek_.noFace();
    return mimic_.noFace(now, out, maxOut);
  }
  int count = 0;
  const bool recent = target_.valid && target_.fromFace && now - lastFaceAt_ <= cfg::kVisionFaceHoldMs;
  // The face we were following, if it's still there; otherwise the clearest one.
  int pick = -1;
  if (recent) {
    float bd = 1e9f;
    for (int i = 0; i < n; ++i) {
      const float dx = faces[i].cx - target_.x, dy = faces[i].cy - target_.y;
      const float d = std::sqrt(dx * dx + dy * dy);
      if (d < bd && d <= cfg::kVisionFaceGate + target_.size) {
        bd = d;
        pick = i;
      }
    }
    if (pick < 0) return 0;  // another face, while ours was here a moment ago: stay
  } else {
    for (int i = 0; i < n; ++i)
      if (pick < 0 || faces[i].score * faces[i].size > faces[pick].score * faces[pick].size) pick = i;
  }
  const FaceObs& f = faces[pick];
  if (target_.valid && recent) {
    target_.x += cfg::kVisionFaceGain * (f.cx - target_.x);
    target_.y += cfg::kVisionFaceGain * (f.cy - target_.y);
  } else {
    target_.x = f.cx;
    target_.y = f.cy;
  }
  target_.valid = true;
  target_.fromFace = true;
  target_.size = f.size;
  lastFaceAt_ = lastSeenAt_ = now;
  if (!present_) {
    present_ = true;
    if (count < maxOut)
      out[count++] = makeEvent(EventType::PersonAppeared, now, 1.0f, gazeX(target_.x), gazeY(target_.y));
  }
  if (!anyFaceEvent_ || now - lastFaceEventAt_ >= cfg::kFaceEventMinGapMs) {
    if (count < maxOut) out[count++] = makeEvent(EventType::FaceSeen, now, f.size, gazeX(target_.x), gazeY(target_.y));
    lastFaceEventAt_ = now;
    anyFaceEvent_ = true;
  }
  // The same face, copied (its 5 points), and maybe back from hiding.
  count += mimic_.onFace(f, now, out + count, maxOut - count);
  const int k = peek_.onFace(f, now, out + count, maxOut - count);
  for (int i = count; i < count + k; ++i) {
    out[i].dirX = gazeX(out[i].dirX);
    out[i].dirY = gazeY(out[i].dirY);
  }
  count += k;
  return count;
}

int VisionPipeline::update(uint32_t now, Event* out, int maxOut) {
  const uint32_t last = static_cast<int32_t>(lastSeenAt_ - lastMotionAt_) > 0 ? lastSeenAt_ : lastMotionAt_;
  if (present_ && now - last >= cfg::kPresenceTimeoutMs) {
    present_ = false;
    target_.valid = false;
    if (maxOut > 0) {
      out[0] = makeEvent(EventType::PersonLeft, now);
      return 1;
    }
  }
  return 0;
}

}  // namespace robot
