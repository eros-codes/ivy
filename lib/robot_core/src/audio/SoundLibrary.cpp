#include "audio/SoundLibrary.h"

#include "audio/SongClip.h"

namespace robot {

namespace {
// f0, f1, ms, wave, vibHz, vibDepth, amp
const ToneSeg kHappy[] = {
  {700, 1200, 90, Wave::Sine, 0, 0, 0.9f},
  {1200, 1500, 70, Wave::Sine, 0, 0, 0.8f},
};
const ToneSeg kSad[] = {
  {600, 350, 320, Wave::Triangle, 5, 15, 0.8f},
};
const ToneSeg kSurprise[] = {
  {500, 1400, 70, Wave::Triangle, 0, 0, 0.9f},
  {1400, 1300, 40, Wave::Sine, 0, 0, 0.6f},
};
const ToneSeg kConfused[] = {
  {600, 650, 300, Wave::Sine, 8, 150, 0.8f},
  {700, 500, 120, Wave::Sine, 0, 0, 0.7f},
};
const ToneSeg kDizzy[] = {
  {900, 500, 450, Wave::Triangle, 12, 250, 0.8f},
};
const ToneSeg kAngry[] = {
  {220, 180, 140, Wave::Square, 0, 0, 0.45f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {200, 160, 160, Wave::Square, 0, 0, 0.45f},
};
const ToneSeg kYawn[] = {
  {500, 300, 450, Wave::Sine, 3, 20, 0.6f},
  {300, 260, 200, Wave::Sine, 0, 0, 0.4f},
};
const ToneSeg kTrill[] = {
  {1000, 1000, 50, Wave::Sine, 0, 0, 0.8f},
  {1300, 1300, 50, Wave::Sine, 0, 0, 0.8f},
  {1000, 1000, 50, Wave::Sine, 0, 0, 0.8f},
  {1500, 1600, 80, Wave::Sine, 0, 0, 0.8f},
};
const ToneSeg kWake[] = {
  {400, 900, 300, Wave::Sine, 0, 0, 0.8f},
  {900, 1100, 100, Wave::Sine, 0, 0, 0.8f},
};

const ToneSeg kWhee[] = {
  {500, 1800, 450, Wave::Sine, 6, 40, 0.9f},
  {1800, 1900, 120, Wave::Sine, 0, 0, 0.7f},
};
const ToneSeg kOof[] = {
  {700, 250, 150, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {300, 220, 120, Wave::Triangle, 0, 0, 0.6f},
};

const ToneSeg kGiggle[] = {
  {1100, 1500, 45, Wave::Sine, 0, 0, 0.8f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1200, 1650, 45, Wave::Sine, 0, 0, 0.8f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1300, 1800, 45, Wave::Sine, 0, 0, 0.8f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1500, 1200, 90, Wave::Sine, 0, 0, 0.7f},
};
const ToneSeg kHic[] = {
  {700, 1500, 35, Wave::Triangle, 0, 0, 0.9f},
  {1500, 1300, 25, Wave::Sine, 0, 0, 0.5f},
};
const ToneSeg kPurrSnd[] = {
  {300, 340, 250, Wave::Triangle, 22, 30, 0.6f},
  {340, 280, 250, Wave::Triangle, 22, 30, 0.5f},
};

const ToneSeg kChomp[] = {
  {420, 260, 55, Wave::Triangle, 0, 0, 0.8f},
  {0, 0, 45, Wave::Silence, 0, 0, 0},
  {380, 240, 55, Wave::Triangle, 0, 0, 0.7f},
};
const ToneSeg kYum[] = {
  {480, 560, 200, Wave::Sine, 6, 15, 0.7f},
  {560, 500, 120, Wave::Sine, 0, 0, 0.6f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {700, 1100, 150, Wave::Sine, 0, 0, 0.8f},
};
const ToneSeg kBurp[] = {
  {170, 115, 230, Wave::Square, 28, 25, 0.5f},
  {0, 0, 120, Wave::Silence, 0, 0, 0},
  {1100, 1450, 50, Wave::Sine, 0, 0, 0.7f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1200, 1550, 50, Wave::Sine, 0, 0, 0.7f},
};
const ToneSeg kScrub[] = {
  {2100, 2500, 70, Wave::Square, 45, 450, 0.25f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {2500, 2100, 70, Wave::Square, 45, 450, 0.25f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {2100, 2500, 70, Wave::Square, 45, 450, 0.25f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {2500, 2100, 70, Wave::Square, 45, 450, 0.25f},
};
const ToneSeg kSing[] = {
  {1046, 1046, 170, Wave::Sine, 6, 10, 0.7f},
  {1318, 1318, 170, Wave::Sine, 6, 10, 0.7f},
  {1568, 1568, 230, Wave::Sine, 6, 12, 0.7f},
  {1318, 1318, 150, Wave::Sine, 6, 10, 0.65f},
  {1760, 1760, 320, Wave::Sine, 6, 18, 0.7f},
};
const ToneSeg kSparkle[] = {
  {2000, 2600, 50, Wave::Sine, 0, 0, 0.6f},
  {2600, 3200, 50, Wave::Sine, 0, 0, 0.6f},
  {3200, 3000, 110, Wave::Sine, 0, 0, 0.5f},
};

#define SPEC(arr) SoundSpec{arr, static_cast<uint8_t>(sizeof(arr) / sizeof(arr[0]))}
const SoundSpec kNone{nullptr, 0};
const ToneSeg kHmph[] = {
  {170, 150, 110, Wave::Triangle, 8, 6, 0.45f},
  {0, 0, 35, Wave::Silence, 0, 0, 0},
  {230, 140, 80, Wave::Triangle, 0, 0, 0.3f},
};
// "woo-ee?": a low "woo" sliding up into a questioning "ee?" — like "yes? I'm listening".
const ToneSeg kHuh[] = {
  {380, 470, 120, Wave::Sine, 0, 0, 0.75f},
  {470, 560, 40, Wave::Sine, 0, 0, 0.6f},
  {620, 1250, 190, Wave::Sine, 5, 12, 0.85f},
};
// "Happy Birthday" — a public-domain melody; 3/4, a beat = 380 ms, every note a little
// apart (repeated notes stay two notes) and the long ones with a soft vibrato.
const ToneSeg kBirthdaySong[] = {
  {392, 392, 245, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {392, 392, 55, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {440, 440, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {392, 392, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {523.3, 523.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {493.9, 493.9, 700, Wave::Triangle, 5, 6, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {392, 392, 245, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {392, 392, 55, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {440, 440, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {392, 392, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {587.3, 587.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {523.3, 523.3, 700, Wave::Triangle, 5, 6, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {392, 392, 245, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {392, 392, 55, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {784, 784, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {659.3, 659.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {523.3, 523.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {493.9, 493.9, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {440, 440, 700, Wave::Triangle, 5, 6, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {698.5, 698.5, 245, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {698.5, 698.5, 55, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {659.3, 659.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {523.3, 523.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {587.3, 587.3, 320, Wave::Triangle, 0, 0, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {523.3, 523.3, 1080, Wave::Triangle, 5, 6, 0.9f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
};
// "mwah!": a soft "mm", the pop of the lips, a little rising "ah" (update 52.3).
const ToneSeg kKiss[] = {
  {260, 300, 90, Wave::Sine, 0, 0, 0.35f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1900, 700, 45, Wave::Square, 0, 0, 0.5f},
  {620, 980, 150, Wave::Triangle, 6, 15, 0.6f},
};
// "We won!" (update 52.3): 23 s, in step with VictoryShow — a gasp, "we won?!", two fireworks,
// an original fanfare (not a known tune), the four IEEE chimes, sparkles, a giggle, a purr,
// "thank you" and a long happy note. The times are in VictoryShow.h (kVic*).
const ToneSeg kVictory[] = {
  {0, 0, 100, Wave::Silence, 0, 0, 0},
  {350, 1300, 260, Wave::Sine, 0, 0, 0.8f},
  {1300, 1250, 140, Wave::Sine, 6, 30, 0.7f},
  {0, 0, 200, Wave::Silence, 0, 0, 0},
  {700, 1700, 120, Wave::Triangle, 0, 0, 0.8f},
  {1700, 1900, 380, Wave::Sine, 8, 60, 0.75f},
  {900, 1400, 90, Wave::Sine, 0, 0, 0.75f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {1000, 1600, 90, Wave::Sine, 0, 0, 0.75f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {1100, 1800, 90, Wave::Sine, 0, 0, 0.75f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {1200, 2000, 90, Wave::Sine, 0, 0, 0.75f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {1400, 2200, 260, Wave::Triangle, 10, 40, 0.8f},
  {0, 0, 100, Wave::Silence, 0, 0, 0},
  {1600, 2400, 200, Wave::Sine, 0, 0, 0.8f},
  {2400, 2300, 300, Wave::Sine, 12, 80, 0.7f},
  {700, 2600, 480, Wave::Triangle, 0, 0, 0.45f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {180, 90, 70, Wave::Square, 0, 0, 0.7f},
  {2600, 2600, 25, Wave::Square, 0, 0, 0.25f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {3100, 3100, 25, Wave::Square, 0, 0, 0.2f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {2300, 2300, 25, Wave::Square, 0, 0, 0.2f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {0, 0, 5, Wave::Silence, 0, 0, 0},
  {800, 2700, 430, Wave::Triangle, 0, 0, 0.45f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {180, 90, 70, Wave::Square, 0, 0, 0.7f},
  {2600, 2600, 25, Wave::Square, 0, 0, 0.25f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {3100, 3100, 25, Wave::Square, 0, 0, 0.2f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {2300, 2300, 25, Wave::Square, 0, 0, 0.2f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {2800, 2800, 25, Wave::Square, 0, 0, 0.18f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {3300, 3300, 25, Wave::Square, 0, 0, 0.15f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {2500, 2500, 25, Wave::Square, 0, 0, 0.12f},
  {0, 0, 190, Wave::Silence, 0, 0, 0},
  {659, 659, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {784, 784, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {1047, 1047, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {988, 988, 380, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {784, 784, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {880, 880, 380, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {1047, 1047, 780, Wave::Triangle, 6, 12, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {200, 100, 60, Wave::Square, 0, 0, 0.6f},
  {2700, 2700, 25, Wave::Square, 0, 0, 0.2f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {3000, 3000, 25, Wave::Square, 0, 0, 0.18f},
  {0, 0, 150, Wave::Silence, 0, 0, 0},
  {200, 100, 60, Wave::Square, 0, 0, 0.6f},
  {2700, 2700, 25, Wave::Square, 0, 0, 0.2f},
  {0, 0, 40, Wave::Silence, 0, 0, 0},
  {3000, 3000, 25, Wave::Square, 0, 0, 0.18f},
  {0, 0, 150, Wave::Silence, 0, 0, 0},
  {1175, 1175, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {1047, 1047, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {988, 988, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {880, 880, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {784, 784, 380, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {659, 659, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {784, 784, 180, Wave::Triangle, 5, 4, 0.8f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {1047, 1047, 600, Wave::Triangle, 5, 4, 0.8f},
  {1047, 1047, 580, Wave::Triangle, 6, 16, 0.85f},
  {0, 0, 20, Wave::Silence, 0, 0, 0},
  {1047, 1047, 90, Wave::Triangle, 0, 0, 0.8f},
  {0, 0, 10, Wave::Silence, 0, 0, 0},
  {1319, 1319, 90, Wave::Triangle, 0, 0, 0.8f},
  {0, 0, 10, Wave::Silence, 0, 0, 0},
  {1568, 1568, 90, Wave::Triangle, 0, 0, 0.8f},
  {0, 0, 10, Wave::Silence, 0, 0, 0},
  {2093, 2093, 90, Wave::Triangle, 0, 0, 0.8f},
  {0, 0, 10, Wave::Silence, 0, 0, 0},
  {2093, 2093, 400, Wave::Sine, 7, 30, 0.75f},
  {0, 0, 400, Wave::Silence, 0, 0, 0},
  {784, 784, 60, Wave::Sine, 0, 0, 0.85f},
  {784, 784, 240, Wave::Sine, 5, 8, 0.5f},
  {0, 0, 300, Wave::Silence, 0, 0, 0},
  {1047, 1047, 60, Wave::Sine, 0, 0, 0.85f},
  {1047, 1047, 240, Wave::Sine, 5, 8, 0.5f},
  {0, 0, 300, Wave::Silence, 0, 0, 0},
  {1319, 1319, 60, Wave::Sine, 0, 0, 0.85f},
  {1319, 1319, 240, Wave::Sine, 5, 8, 0.5f},
  {0, 0, 300, Wave::Silence, 0, 0, 0},
  {1568, 1568, 60, Wave::Sine, 0, 0, 0.85f},
  {1568, 1568, 240, Wave::Sine, 5, 8, 0.5f},
  {0, 0, 300, Wave::Silence, 0, 0, 0},
  {2093, 2093, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1568, 1568, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1319, 1319, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1047, 1047, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 270, Wave::Silence, 0, 0, 0},
  {2093, 2093, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1568, 1568, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1319, 1319, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1047, 1047, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 270, Wave::Silence, 0, 0, 0},
  {2093, 2093, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1568, 1568, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1319, 1319, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 30, Wave::Silence, 0, 0, 0},
  {1047, 1047, 60, Wave::Sine, 0, 0, 0.5f},
  {0, 0, 270, Wave::Silence, 0, 0, 0},
  {800, 1600, 250, Wave::Triangle, 0, 0, 0.8f},
  {1600, 1500, 350, Wave::Sine, 10, 40, 0.7f},
  {0, 0, 200, Wave::Silence, 0, 0, 0},
  {1300, 1700, 60, Wave::Sine, 0, 0, 0.6f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {1300, 1700, 60, Wave::Sine, 0, 0, 0.6f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {1300, 1700, 60, Wave::Sine, 0, 0, 0.6f},
  {0, 0, 60, Wave::Silence, 0, 0, 0},
  {0, 0, 640, Wave::Silence, 0, 0, 0},
  {1100, 1500, 45, Wave::Sine, 0, 0, 0.8f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1200, 1650, 45, Wave::Sine, 0, 0, 0.8f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1300, 1800, 45, Wave::Sine, 0, 0, 0.8f},
  {0, 0, 25, Wave::Silence, 0, 0, 0},
  {1500, 1200, 90, Wave::Sine, 0, 0, 0.7f},
  {0, 0, 500, Wave::Silence, 0, 0, 0},
  {300, 340, 500, Wave::Triangle, 22, 30, 0.5f},
  {340, 280, 500, Wave::Triangle, 22, 30, 0.4f},
  {0, 0, 400, Wave::Silence, 0, 0, 0},
  {1319, 1319, 250, Wave::Sine, 6, 10, 0.75f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {1047, 1047, 450, Wave::Sine, 6, 10, 0.75f},
  {0, 0, 300, Wave::Silence, 0, 0, 0},
  {1000, 2000, 400, Wave::Sine, 0, 0, 0.8f},
  {2000, 2100, 150, Wave::Sine, 0, 0, 0.7f},
  {0, 0, 50, Wave::Silence, 0, 0, 0},
  {2000, 2600, 50, Wave::Sine, 0, 0, 0.6f},
  {1568, 1568, 900, Wave::Sine, 5, 12, 0.6f},
  {1568, 1500, 400, Wave::Sine, 5, 12, 0.3f},
  {0, 0, 400, Wave::Silence, 0, 0, 0},
};
const SoundSpec kSpecs[static_cast<int>(SoundId::Count)] = {
  kNone,           SPEC(kHappy),      SPEC(kSad),  SPEC(kSurprise), SPEC(kConfused), SPEC(kDizzy),
  SPEC(kAngry),    SPEC(kYawn),       SPEC(kTrill), SPEC(kWake),
  SPEC(kWhee),     SPEC(kOof),        SPEC(kGiggle), SPEC(kHic),   SPEC(kPurrSnd),
  SPEC(kChomp),    SPEC(kYum),        SPEC(kBurp), SPEC(kScrub),    SPEC(kSing),     SPEC(kSparkle),
  SPEC(kHmph),     SPEC(kHuh),        SPEC(kBirthdaySong),
  kNone,  // Song: recorded samples, SoundPlayer plays them (update 44)
  SPEC(kKiss),
  SPEC(kVictory),
};
#undef SPEC
}  // namespace

const SoundSpec& soundSpec(SoundId id) {
  const int i = static_cast<int>(id);
  return (i > 0 && i < static_cast<int>(SoundId::Count)) ? kSpecs[i] : kNone;
}

uint32_t soundDurationMs(SoundId id) {
  if (id == SoundId::Song) return kSongClipSamples * 1000u / kSongClipRate;
  const SoundSpec& s = soundSpec(id);
  uint32_t total = 0;
  for (uint8_t i = 0; i < s.count; ++i) total += s.segs[i].ms;
  return total;
}

const char* soundName(SoundId id) {
  switch (id) {
    case SoundId::None: return "None";
    case SoundId::Kiss: return "Kiss";
    case SoundId::Victory: return "Victory";
    case SoundId::Happy: return "Happy";
    case SoundId::Sad: return "Sad";
    case SoundId::Surprise: return "Surprise";
    case SoundId::Confused: return "Confused";
    case SoundId::Dizzy: return "Dizzy";
    case SoundId::Angry: return "Angry";
    case SoundId::Yawn: return "Yawn";
    case SoundId::Trill: return "Trill";
    case SoundId::Wake: return "Wake";
    case SoundId::Whee: return "Whee";
    case SoundId::Oof: return "Oof";
    case SoundId::Giggle: return "Giggle";
    case SoundId::Hic: return "Hic";
    case SoundId::Purr: return "Purr";
    case SoundId::Chomp: return "Chomp";
    case SoundId::Yum: return "Yum";
    case SoundId::Burp: return "Burp";
    case SoundId::Scrub: return "Scrub";
    case SoundId::Sing: return "Sing";
    case SoundId::Sparkle: return "Sparkle";
    case SoundId::Hmph: return "Hmph";
    case SoundId::Huh: return "Huh";
    case SoundId::BirthdaySong: return "BirthdaySong";
    case SoundId::Song: return "Song";
    default: return "?";
  }
}

}  // namespace robot
