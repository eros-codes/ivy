// =============================================================================
// Memory.h — حافظه‌ی بلندمدت ربات: صمیمیت، تعامل‌های امروز، سلام صبحگاهی
// این ساختار عیناً در فلش (NVS) یا فایل شبیه‌ساز ذخیره می‌شود.
// =============================================================================
#pragma once
#include <cstdint>
#include <cstring>

#include "config/Config.h"

namespace robot {

struct PersistentState {
  static constexpr uint32_t kMagic = 0x52424F54u;  // "RBOT"
  static constexpr uint16_t kVersion = 1;

  uint32_t magic = kMagic;
  uint16_t version = kVersion;
  uint16_t interactionsToday = 0;
  float affection = cfg::kAffectionInitial;  // 0..1, grows with care; may fall after harmful handling
  float gainedToday = 0.0f;                  // daily gain is capped
  uint32_t dayIndex = 0;                     // days the robot has lived through
  uint32_t totalPets = 0;
  uint8_t greetedToday = 0;
  uint8_t bathDay = 0;  // low byte of dayIndex of the last bath (was a reserved byte)
  // Update 28 (were 2 reserved bytes, so older saves still load): the calendar date it last
  // lived through, days since 2000-01-01; 0 = not known. A robot switched off overnight still
  // knows the next morning that it's a new day (greeting, bath days, the daily affection cap).
  uint16_t calendarDay = 0;
  // ---- update 38 (appended: a 28-byte save from before loads with these at 0 — see load())
  uint8_t birthdayMonth = 0;  // Persian calendar, 1..12; 0 = not known
  uint8_t birthdayDay = 0;    // 1..31
  uint8_t birthdayFlags = 0;  // bit 0: asked already (answered, skipped or nobody answered)
  uint8_t reserved38 = 0;
  uint16_t partyDay = 0;      // calendar day (as calendarDay) of the last birthday party
  uint16_t reserved38b = 0;
  // ---- update 54 (appended: older saves load with these at 0): the emotion engine's grudge
  float hurt = 0.0f;          // 0..1, the grudge now (it fades by itself, down to the scar)
  float scar = 0.0f;          // what deep grudges left (fades over days, never quite to nothing)

  static constexpr uint8_t kBirthdayAsked = 1;
  static constexpr size_t kSizeUpdate28 = 28;  // the saves before update 38
  static constexpr size_t kSizeUpdate38 = 36;  // the saves before update 54

  // A stored blob of this size or of the older one → out (the newer fields stay 0).
  static bool load(const void* data, size_t size, PersistentState& out) {
    if (size != sizeof(PersistentState) && size != kSizeUpdate28 && size != kSizeUpdate38) return false;
    PersistentState s;
    std::memcpy(&s, data, size);
    if (!s.valid()) return false;
    out = s;
    return true;
  }

  bool valid() const {
    return magic == kMagic && version == kVersion && affection >= 0.0f && affection <= 1.0f && hurt >= 0.0f &&
           hurt <= 1.0f && scar >= 0.0f && scar <= 1.0f;
  }
};

}  // namespace robot
