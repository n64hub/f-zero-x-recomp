// Letters in place of the font in the 64DD drive's ROM (src/game/drive_font.cpp).
#pragma once

#include <array>
#include <cstdint>

namespace drive_font {

constexpr int glyph_size = 16;                               // pixels a side
constexpr int glyph_bytes = glyph_size * glyph_size / 2;     // 4-bit intensity, the first pixel in the high bits

// The glyph for an ASCII character, drawn between the columns left and 16 - right. Blank for one it hasn't.
std::array<uint8_t, glyph_bytes> draw(char c, int left, int right);

} // namespace drive_font
