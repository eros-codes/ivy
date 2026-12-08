#include "audio/ClapDetector.h"

#include <cmath>

namespace robot {

void ClapDetector::reset() {
  state_ = State::Idle;
  sumSq_ = 0.0;
  sumDiff_ = 0.0;
  prevS_ = 0;
  inFrame_ = 0;
  frames_ = 0;
  warm_ = 0;
  room_ = -90.0f;
  prev1_ = prev2_ = -120.0f;
  peak_ = -120.0f;
  burstFrames_ = 0;
  haveFirst_ = false;
  pending_ = false;
  pendingVoiced_ = 0;
  voiced_ = 0;
  claps_ = 0;
}

const char* ClapDetector::verdictName(Verdict v) {
  switch (v) {
    case Verdict::Clap: return "clap";
    case Verdict::NotSharp: return "not-sharp";
    case Verdict::Swelled: return "swelled";
    case Verdict::TooLong: return "too-long";
    case Verdict::Pair: return "PAIR";
    case Verdict::Cancelled: return "cancelled";
    case Verdict::Speech: return "speech";
  }
  return "?";
}

void ClapDetector::verdict(Verdict v, uint32_t frames) {
  last_.peakDb = peak_;
  last_.roomDb = room_;
  last_.hf = onsetHf_;
  last_.frames = frames;
  last_.verdict = v;
  ++candidates_;
}

bool ClapDetector::push(const int16_t* s, size_t n) {
  bool hit = false;
  for (size_t i = 0; i < n; ++i) hit = pushSample(s[i]) || hit;
  return hit;
}

bool ClapDetector::pushSample(int16_t s) {
  sumSq_ += static_cast<double>(s) * s;
  const double d = static_cast<double>(s) - prevS_;
  sumDiff_ += d * d;
  prevS_ = s;
  if (++inFrame_ < kFrame) return false;
  const double rms = std::sqrt(sumSq_ / kFrame);
  // white noise (a crack) ≈ 2, a 200 Hz vowel ≈ 0.01: share of the change against the level
  const float hf = sumSq_ > 1.0 ? static_cast<float>(sumDiff_ / sumSq_) : 0.0f;
  sumSq_ = 0.0;
  sumDiff_ = 0.0;
  inFrame_ = 0;
  const float db = rms > 0.5 ? 20.0f * static_cast<float>(std::log10(rms / 32768.0)) : -100.0f;
  return frame(db, hf);
}

bool ClapDetector::frame(float db, float hf) {
  const uint32_t f = frames_++;
  bool pair = false;
  const uint32_t frameMs = kFrame * 1000u / kRate;
  if (haveFirst_ && (f - firstClap_) * frameMs > kMaxGapMs) haveFirst_ = false;  // its partner never came

  // Speech (update 47): loud frames with little high-frequency content are vowels.
  const bool voicedFrame = warm_ >= 20 && db >= kMinDb + gainDb_ && db >= room_ + 10.0f && hf < kVoicedHf;
  if (voicedFrame) ++voiced_;
  const float before = prev1_ < prev2_ ? prev1_ : prev2_;
  const bool onset = warm_ >= 20 && db >= kMinDb + gainDb_ && db >= room_ + kAboveRoomDb && db - before >= kJumpDb;

  // After the second clap: quiet for a while. A new sound (another onset) or talking cancels it;
  // the clap's own echo doesn't.
  if (pending_) {
    if (voicedFrame) ++pendingVoiced_;
    if (onset || pendingVoiced_ >= 4 || speechHeard()) {
      pending_ = false;
      haveFirst_ = false;
      verdict(speechHeard() || pendingVoiced_ >= 4 ? Verdict::Speech : Verdict::Cancelled, 0);
    } else if (static_cast<int32_t>(f - confirmUntil_) >= 0) {
      pending_ = false;
      pair = true;
      verdict(Verdict::Pair, 0);
    }
  }

  switch (state_) {
    case State::Idle: {
      // The room: settles fast at first, then slowly (and faster downwards: a noise that stopped).
      if (warm_ < 20) {
        room_ = warm_ == 0 ? db : room_ + 0.3f * (db - room_);
        ++warm_;
      } else if (db < room_ + 10.0f) {
        room_ += (db < room_ ? 0.10f : 0.02f) * (db - room_);
      }
      if (onset) {
        peak_ = db;
        onsetHf_ = hf;
        if (hf < kMinHf) {  // a loud start without the crack: a vowel
          verdict(Verdict::NotSharp, 1);
          state_ = State::WaitQuiet;
          break;
        }
        state_ = State::InBurst;
        burstFrames_ = 1;
        onsetFrame_ = f;
      }
      break;
    }
    case State::InBurst:
      ++burstFrames_;
      if (db > peak_) {
        peak_ = db;
        if (burstFrames_ > kPeakFrames) {  // still getting louder: a syllable swelling, not a crack
          verdict(Verdict::Swelled, burstFrames_);
          haveFirst_ = false;
          state_ = State::WaitQuiet;
          break;
        }
      }
      if (db <= peak_ - kDecayDb) {  // it died away quickly: a clap
        ++claps_;
        verdict(Verdict::Clap, burstFrames_);
        if (speechHeard()) {
          haveFirst_ = false;
        } else if (haveFirst_) {
          const uint32_t gapMs = (onsetFrame_ - firstClap_) * frameMs;
          if (gapMs >= kMinGapMs && gapMs <= kMaxGapMs) {
            pending_ = true;  // the pair counts once the quiet after it is heard
            confirmUntil_ = f + kConfirmMs / frameMs;
            pendingVoiced_ = 0;
            haveFirst_ = false;
          } else {
            firstClap_ = onsetFrame_;  // too close or too far: this one starts a new pair
          }
        } else {
          haveFirst_ = true;
          firstClap_ = onsetFrame_;
        }
        state_ = State::WaitQuiet;
      } else if (burstFrames_ > kMaxFrames) {  // stayed loud: speech, music, a long noise
        verdict(Verdict::TooLong, burstFrames_);
        haveFirst_ = false;
        state_ = State::WaitQuiet;
      }
      break;
    case State::WaitQuiet:  // the tail (the room's echo) must fade before the next clap counts
      if (db < room_ + kAboveRoomDb - 5.0f || db < kMinDb + gainDb_) state_ = State::Idle;
      break;
  }
  prev2_ = prev1_;
  prev1_ = db;
  return pair;
}

}  // namespace robot
