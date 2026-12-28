// The depth buffer cleared whole, not only inside the frame a race is drawn in.
//
// A race's first list, and Records' and the GP's ending's, clears the depth inside the game's scissor (12, 16 to 308,
// 224 with one player, 12, 8 to 308, 232 otherwise), the border a console shows. A race drawn to the picture's edges
// (widescreen.c's Camera_Draw) kept the last frames' depth beside that, and it hid what is tested against it: a
// building by the track was cut off along a straight line 16 lines from the picture's top and as far from its sides,
// the sky showing past it, while the road and the sky, drawn untested, reached them.
//
// The list's own clear is made to cover the picture. A second one after it cost a quarter of the presents at 4K in
// Chrome and set off a crash in RT64's render to RAM on the web.
//
// The USA game's two lists are in segment 3 (machine_custom_gfx), which it loads from the ROM again as a mode starts,
// so each frame that calls one is looked at as it is sent (interpolation.c's Gfx_FullSync); a list done already costs a
// few reads. The Expansion Kit's are in its own data (ek/depth_buffer.c).

#include "depth_clear.h"

// The commands in a list, the longer of the two games' (the USA game's 29, the Kit's 26).
#define CLEAR_LIST_LENGTH 29

extern Gfx D_303A810[]; // Two players and more, Records and the GP's ending,
extern Gfx D_303A8F8[]; // and one player: segmented addresses.

// The clear made whole, the list's own scissor set again after it, for what is drawn next. The list does nothing in one
// place, a gsDPNoOp before the clear, which makes room for that: what follows it moves up one.
void DepthClear_Whole(Gfx* list) {
    Gfx* end = list + CLEAR_LIST_LENGTH;
    Gfx* gfx = list;
    Gfx* clear;
    Gfx scissor;

    while (((gfx->words.w0 >> 24) != G_NOOP) || (gfx->words.w1 != 0)) {
        // Done already at the clear; past the end, not the list.
        if (((gfx->words.w0 >> 24) == G_FILLRECT) || (++gfx >= end)) {
            return;
        }
    }
    for (clear = gfx; (clear->words.w0 >> 24) != G_FILLRECT; clear++) {
        if (clear + 1 >= end) {
            return;
        }
    }
    // Up to the clear by its command, not by its address, which clang would make a memmove, and there is none here.
    for (; (gfx[1].words.w0 >> 24) != G_FILLRECT; gfx++) {
        *gfx = gfx[1];
    }
    // gfx[-1] is the scissor, gfx[0] its old place and gfx[1] the clear.
    scissor = gfx[-1];
    gDPSetScissor(&gfx[-1], G_SC_NON_INTERLACE, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    gDPFillRectangle(gfx, 0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1);
    gfx[1] = scissor;
}

void DepthClear_WholeInFrame(Gfx* start, Gfx* end) {
    Gfx* gfx;

    for (gfx = start; gfx < end; gfx++) {
        if (((gfx->words.w0 >> 24) == G_DL) &&
            ((gfx->words.w1 == (u32) D_303A810) || (gfx->words.w1 == (u32) D_303A8F8))) {
            DepthClear_Whole((Gfx*) Segment_SegmentedToVirtual(gfx->words.w1));
        }
    }
}
