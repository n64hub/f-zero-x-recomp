// The natives the patches call (patches/syms.ld gives each a dummy address that N64Recomp turns into a call by name).

#include "recomp.h"
#include "librecomp/overlays.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/game.hpp"
#include "ultramodern/config.hpp"
#include "recompui/recompui.h"

#include <algorithm>

// recomp_load_overlays(rom, ram, size): the code sections in that stretch of ROM are now at ram (patches/overlays.c).
extern "C" void recomp_load_overlays(uint8_t* rdram, recomp_context* ctx) {
    u32 rom = _arg<0, u32>(rdram, ctx);
    PTR(void) ram = _arg<1, PTR(void)>(rdram, ctx);
    u32 size = _arg<2, u32>(rdram, ctx);

    load_overlays(rom, ram, size);
}

// recomp_rom_read(offset): the ROM's big-endian word at that offset, as the game's ROM_READ reads it from the cartridge
// (patches/rom_reads.c).
extern "C" void recomp_rom_read(uint8_t* rdram, recomp_context* ctx) {
    u32 offset = _arg<0, u32>(rdram, ctx) & ~3u;
    std::span<const uint8_t> rom = recomp::get_rom();
    if (offset + 4 > rom.size()) {
        _return<u32>(ctx, 0);
        return;
    }
    _return<u32>(ctx, (u32(rom[offset]) << 24) | (u32(rom[offset + 1]) << 16) | (u32(rom[offset + 2]) << 8) |
                          u32(rom[offset + 3]));
}

// The picture's aspect ratio, the window's with Aspect Ratio Expand (never narrower than original), else original.
float fzx_get_aspect_ratio(float original) {
    int width, height;
    recompui::get_window_size(width, height);
    if (ultramodern::renderer::get_graphics_config().ar_option != ultramodern::renderer::AspectRatio::Expand ||
        height <= 0) {
        return original;
    }
    return std::max(static_cast<float>(width) / height, original);
}

// How many of the game's columns RT64 moves what is placed from the picture's left or right edge out from 4:3's
// (rt64_extended_gbi.h's origins): with HUD Placement 16:9 as far as a 16:9 picture's edges, with Expand the window's,
// with Original none.
int32_t fzx_get_hud_shift() {
    constexpr float original = 4.0f / 3.0f;
    float aspect = fzx_get_aspect_ratio(original);
    switch (ultramodern::renderer::get_graphics_config().hr_option) {
        case ultramodern::renderer::HUDRatioMode::Original:
            return 0;
        case ultramodern::renderer::HUDRatioMode::Clamp16x9:
            aspect = std::min(aspect, 16.0f / 9.0f);
            break;
        default:
            break;
    }
    return static_cast<int32_t>(160.0f * (aspect / original - 1.0f) + 0.5f);
}

// recomp_get_aspect_ratio(original): the picture's aspect ratio (patches/widescreen.c).
extern "C" void recomp_get_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    float original = _arg<0, float>(rdram, ctx);
    _return(ctx, fzx_get_aspect_ratio(original));
}

// recomp_get_hud_shift(): how far the panels at the picture's sides are moved out (patches/ek/layout.c).
extern "C" void recomp_get_hud_shift(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, fzx_get_hud_shift());
}
