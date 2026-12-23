// The Expansion Kit's depth buffer, moved out of the Kit's memory into the patches', whole.
//
// The Kit's is at 0x803DBC00, 320x240, and reaches past what the Kit leaves for it at both ends: its first 8 lines are
// also the end of the arena a transition takes its work memory from (0x803DD000, src/sys/segment.c), and its last 8 are
// the start of the audio's heap (0x80400000). On a console nothing shows it, since the Kit clears and draws depth only
// in its frame, lines 8 to 232. A picture drawn to the window's edges (widescreen.c, screen.c) uses every line: the
// cleared depth then lay in a transition's list of tiles, which never finished, and in the sound's memory. The USA
// game's arena ends below its depth buffer and nothing lies above it, so its stays where it is.
//
// A race's two lists also clear it whole, not only inside the frame (12, 16 to 308, 224 with one player): beside that
// the last frames' depth stayed, and hid what is tested against it, a building by the track cut off 16 lines from the
// picture's top and as far from its sides, while the road and the sky, drawn untested, reached them.
//
// The buffer's address is in four of the Kit's lists, machine create's in its overlay, and in the course editor's own
// commands (CourseEdit_DrawSetup) in the frame's list. Each is changed as the frame is sent (../interpolation.c's
// Gfx_FullSync), which costs nothing where it is done already.

#include "patches.h"
#include "depth_buffer.h"

#define KIT_DEPTH_BUFFER 0x003DBC00

extern Gfx ek_D_8076CAF8[];     // Clears the frame's depth: TextureUtils_LoadFramebufferTexture's,
extern Gfx ek_D_8076CE28[];     // and the two a screen starts with (src/game/194E0.c).
extern Gfx ek_D_8076CF10[];
extern Gfx ek_D_xk3_80137460[]; // Machine create's.

static u16 __attribute__((aligned(64))) sDepthBuffer[SCREEN_HEIGHT][SCREEN_WIDTH];

// The commands from start to end that name the Kit's depth buffer, as the depth image or as the colour image a clear
// fills.
static void DepthBuffer_MoveIn(Gfx* start, Gfx* end) {
    Gfx* gfx;

    for (gfx = start; gfx < end; gfx++) {
        u32 op = gfx->words.w0 >> 24;

        if (((op == G_SETZIMG) || (op == G_SETCIMG)) && (gfx->words.w1 == KIT_DEPTH_BUFFER)) {
            gfx->words.w1 = OS_K0_TO_PHYSICAL(sDepthBuffer);
        }
    }
}

// A screen's first list clearing the whole depth buffer, its own scissor set again after, for what is drawn next. The
// list does nothing in one place, a gsDPNoOp before the clear, which makes room for that: what follows it moves up one.
static void DepthBuffer_ClearWhole(Gfx* list) {
    Gfx* gfx = list;
    Gfx scissor;

    while (((gfx->words.w0 >> 24) != G_NOOP) || (gfx->words.w1 != 0)) {
        if ((gfx->words.w0 >> 24) == G_FILLRECT) {
            return; // Done already.
        }
        gfx++;
    }
    for (; (gfx[1].words.w0 >> 24) != G_FILLRECT; gfx++) {
        *gfx = gfx[1];
    }
    // gfx[-1] is the scissor, gfx[0] its old place and gfx[1] the clear.
    scissor = gfx[-1];
    gDPSetScissor(&gfx[-1], G_SC_NON_INTERLACE, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    gDPFillRectangle(gfx, 0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1);
    gfx[1] = scissor;
}

void DepthBuffer_Move(Gfx* start, Gfx* end) {
    DepthBuffer_MoveIn(ek_D_8076CAF8, ek_D_8076CAF8 + 9);
    DepthBuffer_MoveIn(ek_D_8076CE28, ek_D_8076CE28 + 26);
    DepthBuffer_MoveIn(ek_D_8076CF10, ek_D_8076CF10 + 26);
    DepthBuffer_ClearWhole(ek_D_8076CE28);
    DepthBuffer_ClearWhole(ek_D_8076CF10);
    DepthBuffer_MoveIn(ek_D_xk3_80137460, ek_D_xk3_80137460 + 9);
    DepthBuffer_MoveIn(start, end);
}
