#include "events/Event.h"

namespace robot {

const char* eventName(EventType t) {
  switch (t) {
    case EventType::None: return "None";
    case EventType::TouchMicro: return "TouchMicro";
    case EventType::Tap: return "Tap";
    case EventType::Pet: return "Pet";
    case EventType::GentleShake: return "GentleShake";
    case EventType::StrongShake: return "StrongShake";
    case EventType::LightHit: return "LightHit";
    case EventType::StrongHit: return "StrongHit";
    case EventType::PersonAppeared: return "PersonAppeared";
    case EventType::PersonMoved: return "PersonMoved";
    case EventType::PersonLeft: return "PersonLeft";
    case EventType::FaceSeen: return "FaceSeen";
    case EventType::MusicStarted: return "MusicStarted";
    case EventType::MusicStopped: return "MusicStopped";
    case EventType::Tossed: return "Tossed";
    case EventType::Dropped: return "Dropped";
    case EventType::Landed: return "Landed";
    case EventType::UpsideDown: return "UpsideDown";
    case EventType::Upright: return "Upright";
    case EventType::BatteryLow: return "BatteryLow";
    case EventType::BatteryCritical: return "BatteryCritical";
    case EventType::BatteryOk: return "BatteryOk";
    case EventType::Tickle: return "Tickle";
    case EventType::LoudSound: return "LoudSound";
    case EventType::MusicTempo: return "MusicTempo";
    case EventType::FacePose: return "FacePose";
    case EventType::Smile: return "Smile";
    case EventType::PeekHide: return "PeekHide";
    case EventType::PeekReveal: return "PeekReveal";
    case EventType::PeekGiveUp: return "PeekGiveUp";
    case EventType::VoiceWake: return "VoiceWake";
    case EventType::VoiceCommand: return "VoiceCommand";
    case EventType::VoiceUnheard: return "VoiceUnheard";
    case EventType::Blow: return "Blow";
    case EventType::VoiceClaps: return "VoiceClaps";
    case EventType::LaidOnBack: return "LaidOnBack";
    case EventType::StoodUp: return "StoodUp";
    case EventType::PersonTrack: return "PersonTrack";
    case EventType::PickedUp: return "PickedUp";
    case EventType::PutDown: return "PutDown";
    default: return "?";
  }
}

}  // namespace robot
