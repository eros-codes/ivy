// =============================================================================
// MusicDetector.h — «آهنگ کنار من پخش می‌شود؟» با DSP کلاسیک (بدون مدل) — آپدیت ۱۲
//
// دو سؤال جدا، هر نیم ثانیه، روی ۳ تا ۶ ثانیه‌ی اخیر:
//
// ۱) آیا آهنگ است؟ (اصول، نه اتاق خاص)
//    • نُت‌های پایدار: قله‌های طیف که دست‌کم ~۱۳۰ میلی‌ثانیه سر جایشان می‌مانند. ساز و آواز
//      این را دارند؛ جیرجیر تخت، قدم، تایپ، باد و پنکه ندارند.
//    • یا ضرب منظم چندباندی: ضرب بعدی سر وقت می‌آید (فاصله‌ی ۱ و ۲ ضرب) و در دست‌کم دو باند
//      (بم / وسط / زیر) هم‌زمان تکرار می‌شود. قدم زدن و تق‌تق این‌قدر منظم و چندباندی نیستند.
//    • و حرف زدن نیست: صدای حرف زدن زیر و بمش مدام سُر می‌خورد و تکه‌های صدادارش کوتاه است؛
//      آواز روی نُت می‌ایستد. (ویدیو با موسیقی متن = حرف زدنِ غالب → آهنگ حساب نمی‌شود.)
// ۲) آیا برای من است؟ (نزدیک و غالب)
//    • بلندی ۱ ثانیه‌ی اخیر دست‌کم ۱۵ dB بالای «صدای همیشگی اتاق» (که خودش یاد می‌گیرد)،
//      و خود صدا پیوسته و نه خیلی دور (کفش بالای ~۴۶ dB SPL).
//    • آهنگ همسایه از پشت دیوار، غرفه‌ی بغل در شلوغی، یا آهنگ آرامِ ته اتاق رد می‌شوند.
//
// در طول آهنگ، هر نیم ثانیه MusicTempo: سرعت فعلی (تغییر سرعت وسط آهنگ دنبال می‌شود) و
// لحظه‌ی آخرین ضرب، تا چشم‌ها دقیقاً روی ضرب پایین بیایند. dirX = ۱ یعنی «اوج آهنگ» (آپدیت ۱۴):
// طبل بین ضرب‌ها هم به همان قوت می‌کوبد و بخش آرام‌تر از میانگین خود آهنگ نیست → تکان دوبرابر.
//
// شروع: ~۲ ثانیه شواهد پیوسته (شواهد قوی سریع‌تر). پایان: ۲ ثانیه بدون آهنگ.
// صدای ناگهانی بلند (مشت روی میز، دست زدن) جدا تشخیص داده می‌شود: LoudSound.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

#include "audio/Fft.h"
#include "config/Config.h"
#include "events/Event.h"

namespace robot {

struct MusicFeatures {
  float levelDb = -120.0f;    // newest frame (dBFS)
  float gateDb = -120.0f;     // median level of the last second
  float floorDb = -120.0f;    // learned background level of the room
  float excessDb = 0.0f;      // gateDb - floorDb
  float bedDb = -120.0f;      // 20th percentile of the smoothed level (3 s): the sound's own "floor"
  float sustain = 0.0f;       // share of the last 3 s clearly above the room
  float dipDb = 0.0f;         // how deep the level drops for ~200 ms (pauses), 3 s
  float tonal = 0.0f;         // share of the energy in steady notes (0..1)
  float periodicity = 0.0f;   // beat strength (6 s), 0..1
  float regularity = 0.0f;    // the next beat comes on time too (min of 1 and 2 beats)
  float subdivision = 0.0f;   // something also happens halfway between beats (hi-hats, off-beats)
  int beatBands = 0;          // in how many of bass / middle / treble the beat repeats
  uint8_t beatBandMask = 0;   // which: bit 0 bass, 1 middle, 2 treble
  float bpm = 0.0f;           // tempo (folded into 60..180) right now
  float songBpm = 0.0f;       // the song's tempo as followed, folded into the bounce octave
  float drive = 0.0f;         // bass/middle hits between the beats vs on them (≈1: drums on every half beat)
  float sectionDb = 0.0f;     // loudness of the last 2 s relative to the song's own average (dB)
  float busy = 1.0f;          // hits (onsets) of the last 2 s relative to the song's own average (update 40)
  bool hype = false;          // the song is "pounding" now: bounce on every beat, not every other one
  uint32_t beatAtMs = 0;      // time of the latest beat heard (0 = none)
  float hfDb = 0.0f;          // treble (2..8 kHz) share of the energy, dB: walls and distance remove it
  float noteChange = 0.0f;    // how much the notes (pitch classes) change every 0.5 s: hums don't
  float inTune = 0.0f;        // do the steady notes share one tuning grid (semitones or quarter tones)? 0..1
  float noteAge = 0.0f;       // energy-weighted age of the steady notes (frames): hums/horns live long
  float noteBirths = 0.0f;    // new steady notes per second (with real energy)
  float bandCorr = 0.0f;      // how alike the onsets of bass / middle / treble are: one click = 1
  float glide = 0.0f;         // share of voiced frames whose pitch slides (talking)
  float voiced = 0.0f;        // share of frames with a clear pitch
  float voicedRun = 0.0f;     // mean length of voiced stretches (frames)
  bool speech = false;        // looks like someone talking
  bool salient = false;       // loud and close enough (question 2)
  float evidence = 0.0f;      // seconds of "music" evidence collected
  uint8_t mode = 0;           // 0 nothing, 1 music by notes, 2 music by beat (right now)
  float score = 0.0f;         // 0..1 for displays: evidence / needed
};

class MusicDetector {
 public:
  MusicDetector();
  void reset();

  // Feed mono 16 kHz PCM. Writes MusicStarted / MusicStopped / LoudSound events into out.
  int push(const int16_t* pcm, size_t n, uint32_t nowMs, Event* out, int maxOut);

  // Kept for the firmware (the old analogue microphone heard the camera's electrical tick).
  // The digital INMP441 doesn't, and a click track can't pass the new rules anyway: no-op.
  void roomRhythmChanged(const float* tickBpm, int n) {
    (void)tickBpm;
    (void)n;
  }

  // How old the newest samples already are when push() gets them (microphone DMA), so beat
  // times are real times. Firmware: a few tens of ms; tests / simulator: 0.
  void setInputLatencyMs(uint32_t ms) { latencyMs_ = ms; }
  // Update 51: how far the automatic microphone gain has turned the input down (dB, <= 0). The
  // absolute "loud enough" limits move with it, so a turned-down input isn't a deaf robot; the
  // limits relative to the room's own level need nothing (they move with the room).
  void setInputGainDb(float db) { gainDb_ = db > 0.0f ? 0.0f : db; }

  // Ignore audio until this time (robot is playing its own sound).
  void muteUntil(uint32_t ms) {
    muteUntil_ = ms;
    muted_ = true;
  }

  bool musicOn() const { return on_; }
  const MusicFeatures& features() const { return feat_; }

 private:
  static constexpr int kN = cfg::kMusicFrame;
  static constexpr int kHop = cfg::kMusicHop;
  static constexpr int kHalf = kN / 2;              // 512 bins: 0..8 kHz
  static constexpr int kTonLo = 6, kTonHi = 256;    // ~94 Hz .. 4 kHz
  static constexpr int kPitchBins = 128;            // pitch from the spectrum below 2 kHz
  static constexpr int kLagMin = 40, kLagMax = 200; // 80..400 Hz
  static constexpr int kBands = 3;                  // onset bands: bass, middle, treble
  static constexpr int kFloorN = cfg::kMusicFloorFrames;
  static constexpr int kWinN = cfg::kMusicWindowFrames;
  static constexpr int kBeatN = cfg::kMusicBeatFrames;

  void processFrame(uint32_t now, Event* out, int maxOut, int& count);
  void evaluate(uint32_t now, Event* out, int maxOut, int& count);
  void detectLoud(uint32_t now, float db, float peakDb, Event* out, int maxOut, int& count);
  float tonalFraction(float* chroma, float& age, float& births, float* tune);
  void pitch(float& f0, float& clarity);
  void beat(int frames, float& strength, float& regularity, int& bands, float& bpm);
  void speechStats(int frames);
  void updateFloor(float dtS);
  void followTempo(uint32_t now, Event* out, int maxOut, int& count);
  static float foldBpm(float bpm);
  float beatAgoFrames(float period, float expect);
  float driveAt(float period, float ago);
  void updateHype(float dtS, bool musicLike, Event* out, int maxOut, int& count);
  template <int R>
  struct Ring {
    float v[R];
    int head = 0;
    void push(float x) {
      v[head] = x;
      head = (head + 1) % R;
    }
    float back(int i) const {  // 0 = newest
      int k = head - 1 - i;
      while (k < 0) k += R;
      return v[k];
    }
  };

  // frame analysis
  float buf_[kN];
  int fill_ = 0;
  float window_[kN];
  float re_[kN];
  float im_[kN];
  float pow_[kHalf + 1];
  float logPow_[kHalf + 1];
  float prevLogMag_[kHalf + 1];
  bool havePrev_ = false;
  float cosTab_[kN];
  int16_t peakAge_[kTonHi + 2];
  int16_t peakOrigin_[kTonHi + 2];
  int16_t newAge_[kTonHi + 2];
  int16_t newOrigin_[kTonHi + 2];

  // history (one value per frame)
  Ring<kFloorN> level_;
  Ring<kFloorN> bgLevel_;   // the room without the song: frames heard while no music is on
  int bgCount_ = 0;
  uint32_t offAt_ = 0;      // when the last song ended (the floor waits a little before learning)
  uint32_t lastMusicAt_ = 0;  // last moment that clearly sounded like music (song breaks)
  Ring<kWinN> tonal_;
  Ring<kWinN> f0_;
  Ring<kWinN> clarity_;
  Ring<kWinN> hf_;       // treble power per frame
  Ring<kWinN> age_;      // energy-weighted age of the steady notes per frame
  Ring<kWinN> births_;   // new steady notes per frame
  Ring<kBeatN> tuneC_, tuneS_, tuneE_;  // tuning (6 s): weighted cos / sin of the semitone fraction
  Ring<kBeatN> tuneC2_, tuneS2_;        // the same on a quarter-tone grid (Persian / Arabic music)
  Ring<kWinN> all_;      // 100 Hz..8 kHz power per frame
  static constexpr int kChromaLag = cfg::kMusicEvalEvery;  // compare with 0.5 s ago
  float chroma_[kChromaLag + 1][12];  // ring of the steady notes' pitch classes
  int chromaHead_ = 0;
  float changeAcc_ = 0.0f;
  int changeN_ = 0;
  float changeRing_[6];  // last 6 evaluations (3 s)
  int changeHead_ = 0;
  Ring<kBeatN> onset_[kBands];
  Ring<cfg::kLoudRecentFrames> peak_;  // loudest 4 ms of each hop (sudden sounds)
  int count_ = 0;
  int framesSinceEval_ = 0;
  float work_[kFloorN > 2 * kBeatN ? kFloorN : 2 * kBeatN];
  float acf_[kBeatN];
  float bassAcf_[kBeatN];  // the bass band alone (update 40: which of related tempos the kick drum follows)

  // room
  bool floorInit_ = false;
  float floorDb_ = cfg::kMusicFloorInitDb;
  uint32_t lastEvalAt_ = 0;

  // decision
  bool on_ = false;
  float evidence_ = 0.0f;
  uint32_t lastGoodAt_ = 0;
  float songBpm_ = 0.0f;
  float pendingBpm_ = 0.0f;
  int pendingCount_ = 0;
  float songRefDb_ = -120.0f;  // the song's own average loudness (sections are compared to it)
  float onsetRef_ = -1.0f;      // the song's own average hits per frame (update 40: "busier" parts)
  float drive_ = 0.0f;         // smoothed drive (one value per evaluation)
  bool hype_ = false;
  float hypeAcc_ = 0.0f;       // seconds the other state has been winning (leaky)
  bool tempoSent_ = false;     // a MusicTempo went out in this evaluation
  uint32_t latencyMs_ = 0;
  float gainDb_ = 0.0f;  // update 51: see setInputGainDb
  bool anyLoud_ = false;
  uint32_t lastLoudAt_ = 0;
  uint32_t muteUntil_ = 0;
  bool muted_ = false;

  Fft fft_;
  MusicFeatures feat_;
};

}  // namespace robot
