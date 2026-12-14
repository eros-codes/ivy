// =============================================================================
// Event.h — رویدادهایی که ماژول‌های حسی تولید می‌کنند و موتور رفتار مصرف می‌کند
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class EventType : uint8_t {
  None = 0,
  // touch (from GestureRecognizer → UiController)
  TouchMicro,   // first quick tap: tiny blink reaction
  Tap,
  Pet,
  // IMU
  GentleShake,
  StrongShake,
  LightHit,
  StrongHit,
  // vision
  PersonAppeared,
  PersonMoved,   // intensity: 1 = big motion, 0 = small
  PersonLeft,
  FaceSeen,      // a face (not WHO, only WHERE): dirX/dirY = its centre, intensity = size
  // audio
  MusicStarted,  // intensity: estimated BPM
  MusicStopped,
  // being handled (IMU)
  Tossed,        // free fall right after a push upwards
  Dropped,       // free fall without a push
  Landed,        // intensity: airtime in seconds
  UpsideDown,
  Upright,
  // battery
  BatteryLow,
  BatteryCritical,
  BatteryOk,
  // added later (kept at the end so stored numbers don't shift)
  Tickle,        // head ↔ back touched in quick alternation
  LoudSound,     // sudden loud noise (clap, bang): intensity = dB jump
  MusicTempo,    // while music plays, every ~0.5 s: intensity = BPM now, t = time of a recent beat (ms), dirX = 1 at the song's high points
  // update 19: copying the face, and peekaboo
  FacePose,      // head pose of the person, as the user sees it in a mirror: intensity = tilt, dirX = turn, dirY = up/down (-1..1 each)
  Smile,         // intensity 1 = started smiling, 0 = stopped
  PeekHide,      // the person hid (hands over the face / over the camera): dirX/dirY = where they were
  PeekReveal,    // ...and showed up again: peekaboo!
  PeekGiveUp,    // ...or didn't come back in time
  // update 24: voice commands ("Hi ESP" + an English command, recognised on the robot itself)
  VoiceWake,     // heard its name: listening for a command
  VoiceCommand,  // intensity = VoiceCommand (voice/VoiceCommands.h); dirX = how sure (0..1)
  VoiceUnheard,  // listened, but understood no command
  // update 38
  Blow,          // someone blew on the microphone (the birthday candles)
  // update 44
  VoiceClaps,    // "Hey Ivy" and then two claps instead of a command: the song
  LaidOnBack,    // update 46: lying on its back (face up), still, for a few seconds: a nap
  StoodUp,       // update 46: standing again after lying on its back
  PersonTrack,   // update 51: where the followed person is, every camera frame that saw them move
                 // (dirX/dirY); no reaction, no mood - only the eyes already on them follow at once
  // update 55: lifted off the table by hand (not thrown, not knocked), and set down again
  PickedUp,
  PutDown,
  Count
};

struct Event {
  EventType type = EventType::None;
  float intensity = 0.0f;
  float dirX = 0.0f;   // -1..1 in screen/gaze coordinates
  float dirY = 0.0f;   // -1 (up) .. 1 (down)
  uint32_t t = 0;
};

inline Event makeEvent(EventType type, uint32_t t, float intensity = 0.0f, float dirX = 0.0f,
                       float dirY = 0.0f) {
  Event e;
  e.type = type;
  e.intensity = intensity;
  e.dirX = dirX;
  e.dirY = dirY;
  e.t = t;
  return e;
}

const char* eventName(EventType t);

// Interaction = something the user physically did (touch / IMU).
inline bool isInteraction(EventType t) {
  switch (t) {
    case EventType::TouchMicro:
    case EventType::Tap:
    case EventType::Pet:
    case EventType::GentleShake:
    case EventType::StrongShake:
    case EventType::LightHit:
    case EventType::StrongHit:
    case EventType::Tossed:
    case EventType::Dropped:
    case EventType::Landed:
    case EventType::UpsideDown:
    case EventType::Tickle:
    case EventType::VoiceWake:  // spoken to (update 24): someone is doing something with it
    case EventType::VoiceCommand:
    case EventType::VoiceUnheard:
    case EventType::VoiceClaps:
      return true;
    default:
      return false;
  }
}

// Positive attention = what counts as "someone cared about me" (memory).
inline bool isPositiveAttention(EventType t) {
  return t == EventType::Tap || t == EventType::Pet || t == EventType::Tickle || t == EventType::VoiceCommand ||
         t == EventType::VoiceClaps || t == EventType::PickedUp;  // update 55
}

// Stimulus = anything that should make the robot "engaged".
inline bool isStimulus(EventType t) {
  if (isInteraction(t)) return true;
  switch (t) {
    case EventType::PersonAppeared:
    case EventType::PersonMoved:
    case EventType::MusicStarted:
      return true;
    default:
      return false;
  }
}

}  // namespace robot
