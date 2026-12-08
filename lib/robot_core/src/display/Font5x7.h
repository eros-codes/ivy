#pragma once
#include <cstdint>

namespace robot {
// Returns 5 column bytes (LSB = top row). Unknown chars map to space.
const uint8_t* font5x7Glyph(char c);
}
