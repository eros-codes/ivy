#include "display/BirthdayParty.h"

#include <cmath>

#include "config/Config.h"
#include "display/FaceRenderer.h"

namespace robot {

uint32_t BirthdayParty::kAppearMs() { return cfg::kPartyAppearMs; }

void BirthdayParty::start(uint32_t now, uint32_t songMs) {
  active_ = true;
  start_ = now;
  songMs_ = songMs;
  blowAt_ = 0;
  blownBySomeone_ = false;
  endAt_ = 0;
  lastPoll_ = now;
  polled_ = false;
}

void BirthdayParty::skip(uint32_t now) {
  if (active_ && endAt_ == 0) endAt_ = now;
}

bool BirthdayParty::waitingForBlow(uint32_t now) const {
  if (!active_ || endAt_ != 0 || blowAt_ != 0) return false;
  const uint32_t songEnd = songAt() + songMs_;
  return static_cast<int32_t>(now - songEnd) >= 0 && now - songEnd < cfg::kPartyBlowWaitMs;
}

void BirthdayParty::blow(uint32_t now) {
  if (!waitingForBlow(now)) return;
  blowAt_ = now;
  blownBySomeone_ = true;
}

uint32_t BirthdayParty::outAt() const {
  if (blowAt_ != 0) return blowAt_;
  return songAt() + songMs_ + cfg::kPartyBlowWaitMs;  // nobody did: it blows them out itself
}

uint32_t BirthdayParty::cheerAt() const { return outAt() + cfg::kPartyCandles * cfg::kPartyCandleStepMs + 400; }

int BirthdayParty::candlesLit(uint32_t now) const {
  if (!active_) return 0;
  const int32_t since = static_cast<int32_t>(now - outAt());
  if (since < 0) return cfg::kPartyCandles;
  const int out = 1 + since / static_cast<int32_t>(cfg::kPartyCandleStepMs);
  return out >= cfg::kPartyCandles ? 0 : cfg::kPartyCandles - out;
}

int BirthdayParty::poll(uint32_t now, PartyCue* out, int maxOut) {
  if (!active_) return 0;
  int n = 0;
  auto emit = [&](PartyCue c) {
    if (n < maxOut) out[n++] = c;
  };
  // A moment is due when it falls in (last poll, now] — the very first poll also takes "now".
  auto due = [&](uint32_t at) {
    const bool afterLast = !polled_ ? static_cast<int32_t>(at - lastPoll_) >= 0 : static_cast<int32_t>(at - lastPoll_) > 0;
    return afterLast && static_cast<int32_t>(now - at) >= 0;
  };
  if (endAt_ != 0) {
    active_ = false;
    emit(PartyCue::Done);
    return n;
  }
  if (due(start_)) emit(PartyCue::Appear);
  if (due(songAt())) emit(PartyCue::Song);
  const uint32_t o = outAt();
  for (int i = 0; i < cfg::kPartyCandles; ++i)
    if (due(o + i * cfg::kPartyCandleStepMs)) emit(PartyCue::CandleOut);
  if (due(cheerAt())) emit(PartyCue::Cheer);
  lastPoll_ = now;
  polled_ = true;
  if (static_cast<int32_t>(now - (cheerAt() + cfg::kPartyCheerMs)) >= 0) {
    active_ = false;
    emit(PartyCue::Done);
  }
  return n;
}

namespace {
void drawFlame(FrameBuffer& fb, int x, int top, int sway) {
  // a little drop of fire, 4 px wide, swaying at the tip
  fb.setPixel(x + sway + (sway < 0 ? 1 : 0), top);
  fb.hLine(x, x + 1, top + 1);
  fb.hLine(x - 1, x + 2, top + 2);
  fb.hLine(x - 1, x + 2, top + 3);
  fb.hLine(x, x + 1, top + 4);
}
}  // namespace

void BirthdayParty::drawCake(FrameBuffer& fb, int cx, int baseY, int lit, uint32_t now, bool small) {
  if (small) {
    fb.hLine(cx - 15, cx + 15, baseY);                // plate
    fb.fillRect(cx - 12, baseY - 9, 24, 8);           // the cake
    for (int x = cx - 11; x <= cx + 11; x += 3) fb.setPixel(x, baseY - 7, false);  // frosting dots
    fb.hLine(cx - 11, cx + 11, baseY - 4, false);     // the layer
    for (int i = 0; i < 3; ++i) {
      const int x = cx - 6 + i * 6;
      fb.fillRect(x, baseY - 14, 1, 5);               // candle
      if (i < lit) {
        const int sway = static_cast<int>((now / 130u + i * 2u) % 3u) - 1;
        fb.setPixel(x + (sway > 0 ? 1 : 0), baseY - 17);
        fb.fillRect(x - (sway < 0 ? 1 : 0), baseY - 16, 2, 1);
      }
    }
    return;
  }
  fb.hLine(cx - 30, cx + 30, baseY);  // plate
  fb.hLine(cx - 28, cx + 28, baseY - 1);
  fb.fillRect(cx - 24, baseY - 17, 48, 16);  // the cake
  // frosting dripping down the top edge, a cream layer, little dots
  for (int x = cx - 23; x <= cx + 23; ++x) {
    const int drip = static_cast<int>(std::lround(1.5f + 1.5f * std::sin(x * 0.9f)));
    fb.setPixel(x, baseY - 13 + drip, false);
  }
  fb.hLine(cx - 23, cx + 23, baseY - 7, false);
  for (int x = cx - 21; x <= cx + 21; x += 4) fb.setPixel(x, baseY - 4, false);
  for (int i = 0; i < cfg::kPartyCandles; ++i) {
    const int x = cx - 17 + i * 8;
    fb.fillRect(x, baseY - 25, 2, 8);  // candle
    fb.setPixel(x, baseY - 22, false);  // a stripe
    fb.setPixel(x + 1, baseY - 20, false);
    if (i < lit) {
      const int sway = static_cast<int>((now / 110u + static_cast<uint32_t>(i) * 3u) % 3u) - 1;
      drawFlame(fb, x, baseY - 31, sway);
    }
  }
}

void BirthdayParty::render(uint32_t now, FrameBuffer& fb) const {
  fb.clear();
  if (!active_) return;
  const uint32_t age = now - start_;
  int baseY = 63;
  if (age < cfg::kPartyAppearMs) {  // slides up, easing out
    const float u = static_cast<float>(age) / cfg::kPartyAppearMs;
    baseY += static_cast<int>(std::lround(44.0f * (1.0f - u) * (1.0f - u)));
  }
  const int cx = 64;
  // Candles in the order they go out: from the left. Lit ones are the first `lit`.
  const int lit = candlesLit(now);
  drawCake(fb, cx, baseY, 0, now, false);
  for (int i = 0; i < cfg::kPartyCandles; ++i) {
    const int x = cx - 17 + i * 8;
    const int goneIndex = i;  // candle i goes out i-th
    const bool on = goneIndex >= cfg::kPartyCandles - lit;
    if (on) {
      const int sway = static_cast<int>((now / 110u + static_cast<uint32_t>(i) * 3u) % 3u) - 1;
      drawFlame(fb, x, baseY - 31, sway);
    } else {
      // smoke for a little while after it went out
      const uint32_t outT = outAt() + static_cast<uint32_t>(i) * cfg::kPartyCandleStepMs;
      const int32_t since = static_cast<int32_t>(now - outT);
      if (since >= 0 && since < 1200) {
        for (int k = 0; k < 3; ++k) {
          const int y = baseY - 28 - since / 70 - k * 3;
          const int dx = static_cast<int>(std::lround(1.5f * std::sin(since / 120.0f + k)));
          if (y > 12) fb.setPixel(x + dx, y);
        }
      }
    }
  }

  const uint32_t songStart = songAt();
  const uint32_t songEnd = songStart + songMs_;
  if (static_cast<int32_t>(now - cheerAt()) >= 0) {
    const char* yay = "YAY!";
    fb.drawText((FrameBuffer::W - FrameBuffer::textWidth(yay, 2)) / 2, 0, yay, 2);
    const uint32_t c = now - cheerAt();
    for (int k = 0; k < 4; ++k) {  // hearts floating up from the cake, stars around
      const uint32_t t = (c + k * 700u) % 2800u;
      const int hx = (k % 2 == 0 ? 18 : 102) + (k / 2) * 6;
      const int hy = 44 - static_cast<int>(t / 90u);
      if (hy > -6) FaceRenderer::drawHeart(fb, hx, hy);
    }
    if ((c / 300u) % 2u == 0u) {
      FaceRenderer::drawStar(fb, 8, 8, 2);
      FaceRenderer::drawStar(fb, 119, 10, 2);
    } else {
      FaceRenderer::drawStar(fb, 14, 20, 1);
      FaceRenderer::drawStar(fb, 113, 22, 1);
    }
  } else if (lit < cfg::kPartyCandles || static_cast<int32_t>(now - outAt()) >= 0) {
    const char* t = blownBySomeone_ ? "WOW!" : "PFFF";
    fb.drawText((FrameBuffer::W - FrameBuffer::textWidth(t, 2)) / 2, 0, t, 2);
  } else if (static_cast<int32_t>(now - songEnd) >= 0) {
    if ((now / 400u) % 3u != 2u) {
      const char* t = "BLOW!";
      fb.drawText((FrameBuffer::W - FrameBuffer::textWidth(t, 2)) / 2, 0, t, 2);
    }
  } else if (static_cast<int32_t>(now - songStart) >= 0) {
    const char* t = "HAPPY BIRTHDAY";
    // the letters hop one after the other, with the song
    const int w = FrameBuffer::textWidth(t, 1);
    int x = (FrameBuffer::W - w) / 2;
    const uint32_t s = now - songStart;
    for (int i = 0; t[i]; ++i) {
      const int hop = (static_cast<int>(s / 120u) % 14) == i ? 2 : 0;
      fb.drawChar(x, 4 - hop, t[i], 1);
      x += 6;
    }
  }
}

}  // namespace robot
