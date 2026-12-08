#include "app/Persistence.h"

#include <Preferences.h>

namespace app {

namespace {
constexpr const char* kNamespace = "robot";
constexpr const char* kKey = "memory";
}  // namespace

bool Persistence::load(robot::PersistentState& out) {
  Preferences p;
  if (!p.begin(kNamespace, true)) return false;
  bool ok = false;
  // update 38: the memory grew (the birthday); a save from before it is shorter and still loads
  const size_t len = p.getBytesLength(kKey);
  if (len == sizeof(robot::PersistentState) || len == robot::PersistentState::kSizeUpdate28) {
    uint8_t blob[sizeof(robot::PersistentState)];
    p.getBytes(kKey, blob, len);
    ok = robot::PersistentState::load(blob, len, out);
  }
  p.end();
  return ok;
}

bool Persistence::save(const robot::PersistentState& s) {
  Preferences p;
  if (!p.begin(kNamespace, false)) return false;
  const bool ok = p.putBytes(kKey, &s, sizeof(s)) == sizeof(s);
  p.end();
  return ok;
}

bool Persistence::erase() {
  Preferences p;
  if (!p.begin(kNamespace, false)) return false;
  const bool ok = p.remove(kKey);
  p.end();
  return ok;
}

}  // namespace app
