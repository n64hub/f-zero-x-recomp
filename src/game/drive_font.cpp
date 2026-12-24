// Letters in place of the font in the 64DD drive's ROM. The Expansion Kit draws its messages with that font: it copies
// each character's glyph, 16x16 pixels of 4-bit intensity, from the drive's ROM as it draws it. There is no drive here
// and its ROM isn't the player's disk or cartridge, so these are drawn for the project instead: each character is a few
// straight strokes on a grid, drawn as a line with a soft edge at the size asked for. The game skips a number of
// columns each side of a glyph so that its letters sit close, more for an i than for an M, so a letter is stretched to
// what is left between them.
#include "drive_font.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace {

// Strokes for the characters from ' ' to '~': each a run of points, a column 0-8 and a row a-p (a the top of a
// capital, e of a small letter, m the line they stand on, p the foot of a p), with a space between strokes.
constexpr std::string_view strokes[] = {
    "",                                          // space
    "4a4i 4l4m",                                 // !
    "2a2d 6a6d",                                 // "
    "3a1m 7a5m 0e8e 0i8i",                       // #
    "8c6b2b0c0e2f6g8i8k6l2l0k 4a4m",             // $
    "8a0m 1a3a3d1d1a 5j7j7m5m5j",                // %
    "8m1e1c3a5a6c6d0i0k2m5m8i",                  // &
    "4a3d",                                      // '
    "7a2d2j7m",                                  // (
    "1a6d6j1m",                                  // )
    "4c4i 1d7h 7d1h",                            // *
    "4d4l 0h8h",                                 // +
    "4l4m2o",                                    // ,
    "0h8h",                                      // -
    "4l4m",                                      // .
    "8a0m",                                      // /
    "2a6a8c8k6m2m0k0c2a",                        // 0
    "1c4a4m 1m7m",                               // 1
    "0c2a6a8c8e0m8m",                            // 2
    "0b2a6a8c8e6f3f 6f8h8k6m2m0l",               // 3
    "6m6a0i8i",                                  // 4
    "8a1a0f2e6e8g8k6m2m0l",                      // 5
    "7a4b1e0h0k2m6m8k8h6f2f0h",                  // 6
    "0a8a3m",                                    // 7
    "2a6a8c8d6f2f0d0c2a 2f0h0k2m6m8k8h6f",       // 8
    "8f6h2h0f0c2a6a8c8f7i4m1m",                  // 9
    "4e4f 4l4m",                                 // :
    "4e4f 4l4m2o",                               // ;
    "8b0g8l",                                    // <
    "0f8f 0j8j",                                 // =
    "0b8g0l",                                    // >
    "0c2a6a8c8e4h4i 4l4m",                       // ?
    "6i3i3e6e6j8j8c6a2a0c0k2m7m",                // @
    "0m4a8m 1i7i",                               // A
    "0a5a7b7e5f0f 5f8h8k6m0m0a",                 // B
    "8c6a2a0c0k2m6m8k",                          // C
    "0a5a8d8j5m0m0a",                            // D
    "8a0a0m8m 0f6f",                             // E
    "8a0a0m 0f6f",                               // F
    "8c6a2a0c0k2m6m8k8g5g",                      // G
    "0a0m 8a8m 0f8f",                            // H
    "4a4m",                                      // I
    "7a7k5m2m0k",                                // J
    "0a0m 8a0h 3f8m",                            // K
    "0a0m8m",                                    // L
    "0m0a4h8a8m",                                // M
    "0m0a8m8a",                                  // N
    "2a6a8c8k6m2m0k0c2a",                        // O
    "0m0a6a8c8f6h0h",                            // P
    "2a6a8c8k6m2m0k0c2a 5j8n",                   // Q
    "0m0a6a8c8f6h0h 4h8m",                       // R
    "8c6a2a0c0e2f6g8i8k6m2m0k",                  // S
    "0a8a 4a4m",                                 // T
    "0a0k2m6m8k8a",                              // U
    "0a4m8a",                                    // V
    "0a2m4c6m8a",                                // W
    "0a8m 8a0m",                                 // X
    "0a4g8a 4g4m",                               // Y
    "0a8a0m8m",                                  // Z
    "7a3a3m7m",                                  // [
    "0a8m",                                      // backslash
    "1a5a5m1m",                                  // ]
    "0d4a8d",                                    // ^
    "0o8o",                                      // _
    "2a5c",                                      // `
    "1f3e6e7f7m 7h2h0j0l1m5m7k",                 // a
    "0a0m 0g2e6e8g8k6m2m0k",                     // b
    "8f6e2e0g0k2m6m8l",                          // c
    "8a8m 8g6e2e0g0k2m6m8k",                     // d
    "0i8i8g6e2e0g0k2m6m8l",                      // e
    "7a5a3c3m 0e6e",                             // f
    "8e8n6p2p0o 8g6e2e0g0j2l6l8j",               // g
    "0a0m 0g2e6e8g8m",                           // h
    "4e4m 4a4b",                                 // i
    "5e5n3p1p 5a5b",                             // j
    "0a0m 7e0j 3h8m",                            // k
    "4a4m",                                      // l
    "0e0m 0g1e3e4g4m 4g5e7e8g8m",                // m
    "0e0m 0g2e6e8g8m",                           // n
    "2e6e8g8k6m2m0k0g2e",                        // o
    "0e0p 0g2e6e8g8k6m2m0k",                     // p
    "8e8p 8g6e2e0g0k2m6m8k",                     // q
    "1e1m 1h3e7e",                               // r
    "8f6e2e0f0g2h6i8j8l6m2m0l",                  // s
    "3b3k5m7l 0e7e",                             // t
    "0e0k2m6m8k 8e8m",                           // u
    "0e4m8e",                                    // v
    "0e2m4f6m8e",                                // w
    "0e8m 8e0m",                                 // x
    "0e4m 8e3p1p",                               // y
    "0e8e0m8m",                                  // z
    "7a5b5e3g5i5l7m",                            // {
    "4a4p",                                      // |
    "1a3b3e5g3i3l1m",                            // }
    "0h2f6i8g",                                  // ~
};
static_assert(sizeof(strokes) / sizeof(strokes[0]) == '~' - ' ' + 1);

constexpr float stroke_radius = 0.7f; // half a line's width, in pixels
constexpr float top = 1.5f;           // row a's middle
constexpr float row_height = 0.89f;

float distance(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float length = dx * dx + dy * dy;
    float t = length == 0.0f ? 0.0f : std::clamp(((px - ax) * dx + (py - ay) * dy) / length, 0.0f, 1.0f);
    return std::hypot(px - ax - t * dx, py - ay - t * dy);
}

} // namespace

std::array<uint8_t, drive_font::glyph_bytes> drive_font::draw(char c, int left, int right) {
    std::array<uint8_t, glyph_bytes> glyph{};
    if (c < ' ' || c > '~') {
        return glyph;
    }
    std::string_view s = strokes[c - ' '];
    // The disk moves on by one column after a ) or a ', closer than they are wide.
    if (glyph_size - left - right < 4) {
        right = std::max(glyph_size - left - 5, 0);
    }
    // A line's width inside the columns kept, and a pixel more on the right: the space to the next letter.
    float x0 = left + stroke_radius;
    float x_scale = std::max(glyph_size - right - 1.0f - stroke_radius - x0, 0.0f) / 8.0f;
    auto x = [&](size_t i) { return x0 + (s[i] - '0') * x_scale; };
    auto y = [&](size_t i) { return top + (s[i + 1] - 'a') * row_height; };

    for (int row = 0; row < glyph_size; row++) {
        for (int column = 0; column < glyph_size; column++) {
            float nearest = glyph_size;
            for (size_t i = 0; i + 3 < s.size();) {
                if (s[i + 2] == ' ') { // the stroke's last point
                    i += 3;
                    continue;
                }
                nearest = std::min(nearest, distance(column + 0.5f, row + 0.5f, x(i), y(i), x(i + 2), y(i + 2)));
                i += 2;
            }
            float ink = std::clamp(stroke_radius + 0.5f - nearest, 0.0f, 1.0f);
            uint8_t level = (uint8_t)std::lround(ink * 15.0f);
            glyph[(row * glyph_size + column) / 2] |= column % 2 == 0 ? level << 4 : level;
        }
    }
    return glyph;
}
