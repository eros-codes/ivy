// =============================================================================
// Persistence.h — ذخیره‌ی حافظه‌ی ربات (صمیمیت، روزها، ...) در فلش (NVS)
// تا با خاموش و روشن شدن پاک نشود. حداکثر هر ۱۰ دقیقه یک‌بار نوشته می‌شود
// (و موقع رفتن به خواب) تا فلش فرسوده نشود.
// =============================================================================
#pragma once
#include "behavior/Memory.h"

namespace app {

class Persistence {
 public:
  bool load(robot::PersistentState& out);
  bool save(const robot::PersistentState& s);
  bool erase();
};

}  // namespace app
