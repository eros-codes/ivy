// =============================================================================
// MessageCard.h — update 48: SAY: text on the screen (English, from the page or the serial line)
// Short text big (2x), longer text small and word-wrapped; text taller than the screen scrolls up
// slowly. Afterwards the face comes back by itself; a touch on a pad ends it early.
// =============================================================================
#pragma once
#include <cstdint>

#include "display/FrameBuffer.h"

namespace robot {

class MessageCard {
 public:
  static constexpr int kMaxChars = 160;
  static constexpr int kMaxLines = 24;

  // Copies the text (printable ASCII; anything else becomes '?'), lays it out and starts showing it.
  // Empty text ends a message that is showing.
  void show(const char* text, uint32_t now);
  void stop() { until_ = 0; }
  bool active(uint32_t now) const { return until_ != 0 && static_cast<int32_t>(until_ - now) > 0; }
  void render(uint32_t now, FrameBuffer& fb) const;

  // For tests: how it was laid out.
  int lineCount() const { return lines_; }
  int scale() const { return scale_; }
  const char* line(int i) const { return (i >= 0 && i < lines_) ? text_[i] : ""; }
  uint32_t durationMs() const { return durationMs_; }

 private:
  int wrap(const char* s, int width);  // lines needed at this many characters per line (fills text_)

  char text_[kMaxLines][22] = {};
  int lines_ = 0;
  int scale_ = 1;
  int pitch_ = 9;          // pixels from one line to the next
  int overflowPx_ = 0;     // how much taller than the screen (0 = no scrolling)
  uint32_t start_ = 0;
  uint32_t until_ = 0;
  uint32_t durationMs_ = 0;
};

}  // namespace robot
