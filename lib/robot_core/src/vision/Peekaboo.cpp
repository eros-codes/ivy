#include "vision/Peekaboo.h"

#include <cmath>
#include <cstring>

#include "vision/VisionPipeline.h"

namespace robot {

namespace {
constexpr int kCW = cfg::kCamW / cfg::kCamBlock, kCH = cfg::kCamH / cfg::kCamBlock;

// Share of the cells (inside the box) that look clearly different from the picture before.
float changed(const float* a, const float* b, int x0, int x1, int y0, int y1) {
  int n = 0, d = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      ++n;
      d += std::fabs(a[y * kCW + x] - b[y * kCW + x]) > cfg::kPeekCellDiff;
    }
  return n ? static_cast<float>(d) / n : 0.0f;
}
}  // namespace

void Peekaboo::reset() {
  const float room = room_;
  *this = Peekaboo();
  room_ = room;
}

int Peekaboo::end(EventType type, float intensity, uint32_t now, Event* out, int maxOut) {
  st_ = State::Watching;
  revealFrames_ = 0;
  if (maxOut <= 0) return 0;
  out[0] = makeEvent(type, now, intensity, refX_, refY_);
  return 1;
}

int Peekaboo::frame(const float* cells, float mean, bool still, bool selfMoving, bool present, float px,
                    float py, uint32_t now, Event* out, int maxOut) {
  // The robot itself moved: the view is a different one now. A game in progress is called off.
  if (selfMoving) {
    haveRef_ = false;
    calm_ = false;
    if (st_ == State::Hidden) return end(EventType::PeekGiveUp, 0.0f, now, out, maxOut);
    st_ = State::Watching;
    return 0;
  }
  const bool roomDark = room_ >= 0.0f && refRoom_ > 0.0f && room_ < cfg::kPeekRoomDarkFrac * refRoom_;
  const bool dark = haveRef_ && refMean_ > 20.0f && mean < cfg::kPeekDarkFrac * refMean_;
  diff_ = haveRef_ ? changed(cells, ref_, rx0_, rx1_, ry0_, ry1_) : 0.0f;
  // Hands over the face only counts when the face detector has been finding this face: then
  // "no face for a while" tells hiding from sitting differently. Without it, only a hand on the
  // camera itself (dark, the room light still on) is hiding — that one is never wrong.
  const bool faceNow = faceLast_ && now - lastFaceAt_ <= cfg::kPeekFaceGoneMs;
  // a face was in view a moment ago (but not right now): don't take the picture yet
  const bool faceRecent = anyFace_ && now - lastFaceAt_ <= cfg::kPeekFaceRecentMs;
  // Where the person (the moving thing) is now, compared with where they were.
  const bool moved = haveRef_ && std::sqrt((px - refX_) * (px - refX_) + (py - refY_) * (py - refY_)) > cfg::kPeekMoveGate;
  const bool covered = haveRef_ && !roomDark && (dark || (refFaceMode_ && diff_ >= cfg::kPeekCoverFrac));

  switch (st_) {
    case State::Watching: {
      if (roomDark) {  // the lights went off: not a game; start again with the new light
        haveRef_ = false;
        calm_ = false;
        return 0;
      }
      const bool fresh = haveRef_ && now - refAt_ <= 3000;
      // Remember how it looks while someone is here, nothing moves (and the face is seen, if the
      // detector works) — not while it looks covered, unless that is just how it looks now.
      const bool calmNow = present && still && !dark && (faceNow || !faceRecent);
      if (calmNow && !calm_) calmSince_ = now;
      calm_ = calmNow;
      if (calm_ && now - calmSince_ >= 300 && (!haveRef_ || now - refAt_ >= cfg::kPeekRefEveryMs) &&
          (!covered || accept_ || !fresh)) {
        std::memcpy(ref_, cells, sizeof(ref_));
        haveRef_ = true;
        accept_ = false;
        refMean_ = mean;
        refRoom_ = room_;
        refAt_ = now;
        refX_ = px;
        refY_ = py;
        refFaceMode_ = faceNow;
        // The part of the picture that is compared: around the face — or all of it.
        rx0_ = ry0_ = 0;
        rx1_ = kCW;
        ry1_ = kCH;
        if (faceNow && refFace_ > 0.0f) {
          const float cx = (px + 1.0f) * 0.5f * kCW, cy = (py + 1.0f) * 0.5f * kCH;
          const float half = std::fmax(6.0f, refFace_ * kCW * 0.6f);
          const int x0 = static_cast<int>(std::fmax(0.0f, cx - half));
          const int x1 = static_cast<int>(std::fmin(static_cast<float>(kCW), cx + half));
          const int y0 = static_cast<int>(std::fmax(0.0f, cy - 1.1f * half));
          const int y1 = static_cast<int>(std::fmin(static_cast<float>(kCH), cy + 1.1f * half));
          if ((x1 - x0) * (y1 - y0) >= 48) {
            rx0_ = x0;
            rx1_ = x1;
            ry0_ = y0;
            ry1_ = y1;
          }
        }
        return 0;
      }
      const bool coolDown = gaveUp_ && now - gaveUpAt_ < cfg::kPeekAgainAfterGiveUpMs;
      if (fresh && present && covered && !accept_ && !coolDown) {
        st_ = State::Covered;
        coveredSince_ = now;
      }
      return 0;
    }
    case State::Covered:
      if (!covered) {  // a hand passing by
        st_ = State::Watching;
        return 0;
      }
      // (a hand on the camera: the dark picture's "movement" says nothing about where anyone is)
      if (moved && !dark) {  // the person is walking off / moved over: not hiding
        st_ = State::Watching;
        accept_ = true;
        return 0;
      }
      if (anyFace_ && static_cast<int32_t>(lastFaceAt_ - coveredSince_) >= 0) {
        st_ = State::Watching;  // the face is still there: it only looks different (moved, turned)
        accept_ = true;
        return 0;
      }
      if (now - coveredSince_ >= cfg::kPeekHideMs) {
        st_ = State::Hidden;
        hiddenSince_ = now;
        hiddenDark_ = dark;  // a hand on the camera itself (not over the face)
        revealFrames_ = 0;
        if (maxOut > 0) {
          out[0] = makeEvent(EventType::PeekHide, now, 1.0f, refX_, refY_);
          return 1;
        }
      }
      return 0;
    case State::Hidden:
      if (moved && !hiddenDark_) {  // walked away after all: not a game, nothing to say
        // (with a hand on the camera "where you are" is only the hand)
        haveRef_ = false;
        return end(EventType::PeekGiveUp, 0.0f, now, out, maxOut);
      }
      if (roomDark) {
        haveRef_ = false;
        return end(EventType::PeekGiveUp, 0.0f, now, out, maxOut);
      }
      // There you are! A hand on the camera: as soon as it is light again (the room light never
      // changed, so the hand is gone — wherever you sit now). Hands over the face: the same view
      // as before (or the face, in onFace()).
      {
        const bool bright = refMean_ > 20.0f && mean >= cfg::kPeekBrightFrac * refMean_;
        const bool back = hiddenDark_ ? bright : (!dark && diff_ <= cfg::kPeekRevealFrac);
        revealFrames_ = back ? revealFrames_ + 1 : 0;
      }
      if (revealFrames_ >= 2) {
        refAt_ = now;
        gaveUp_ = false;
        return end(EventType::PeekReveal, 1.0f, now, out, maxOut);
      }
      if (now - hiddenSince_ >= cfg::kPeekGiveUpMs) {
        haveRef_ = false;
        gaveUp_ = true;
        gaveUpAt_ = now;
        return end(EventType::PeekGiveUp, 1.0f, now, out, maxOut);
      }
      return 0;
  }
  return 0;
}

void Peekaboo::noFace() { faceLast_ = false; }

int Peekaboo::onFace(const FaceObs& f, uint32_t now, Event* out, int maxOut) {
  anyFace_ = true;
  faceLast_ = true;
  lastFaceAt_ = now;
  if (st_ == State::Watching) {
    refFace_ = f.size;
    return 0;
  }
  if (st_ != State::Hidden) return 0;  // Covered: frame() sees the face and calls it off
  const float dx = f.cx - refX_, dy = f.cy - refY_;
  const bool near = std::sqrt(dx * dx + dy * dy) <= 0.35f + refFace_;
  const bool bigEnough = refFace_ <= 0.0f || f.size >= cfg::kPeekRevealFaceSize * refFace_;
  if (near && bigEnough) {
    refAt_ = now;
    gaveUp_ = false;
    return end(EventType::PeekReveal, 1.0f, now, out, maxOut);
  }
  return 0;
}

}  // namespace robot
