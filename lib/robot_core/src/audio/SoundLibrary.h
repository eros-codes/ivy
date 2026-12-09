// =============================================================================
// SoundLibrary.h — صداهای کوتاه «موجودِ کوچک»؛ با سنتز ساخته می‌شوند
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class SoundId : uint8_t {
  None,
  Happy,
  Sad,
  Surprise,
  Confused,
  Dizzy,
  Angry,
  Yawn,
  Trill,
  Wake,
  Whee,   // rising "wheee!" while flying
  Oof,    // short thud-sound after a fall
  Giggle, // tickled: quick bubbly laugh
  Hic,    // hiccup
  Purr,   // soft content "mrrr" when a long petting ends
  Chomp,  // one bite
  Yum,    // "mmm!" after a meal
  Burp,   // a small burp (and a giggle)
  Scrub,  // brushing teeth
  Sing,   // a little song in the bath
  Sparkle,// clean and shiny
  Hmph,   // a short grumpy "hm-pf" (woken up badly, sulking)
  Huh,    // "woo-ee?" — heard its name: "yes?" (voice commands, update 24)
  BirthdaySong,  // "Happy Birthday" (the melody is public domain), ~10 s (update 38)
  Song,          // a recorded clip, not a synth (audio/SongClip.h): "Hey Ivy" + two claps (update 44)
  Kiss,          // "mwah!" (update 52.3)
  Victory,       // "we won!": 23 s of fanfare and fireworks (update 52.3)
  Count
};

enum class Wave : uint8_t { Sine, Triangle, Square, Silence };

struct ToneSeg {
  float f0;        // start frequency (Hz)
  float f1;        // end frequency (Hz)
  uint16_t ms;     // duration
  Wave wave;
  float vibHz;     // vibrato rate
  float vibDepth;  // vibrato depth (Hz)
  float amp;       // 0..1
};

struct SoundSpec {
  const ToneSeg* segs;
  uint8_t count;
};

struct SoundRequest {
  SoundId id = SoundId::None;
  float pitch = 1.0f;   // multiplier (random ±10%)
  float volume = 1.0f;  // 0..1
};

const SoundSpec& soundSpec(SoundId id);
uint32_t soundDurationMs(SoundId id);
const char* soundName(SoundId id);

}  // namespace robot
