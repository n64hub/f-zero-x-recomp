#ifndef __SCREEN_H__
#define __SCREEN_H__

#include "patches.h"

// A framed screen at the picture's full height, and the walk over a screen's commands it is done with (screen.c).

// How much a framed screen of that game mode is scaled now, 0 with Aspect Ratio Original, and the line its picture's
// middle is.
f32 Screen_GetFill(s32 mode, f32* centreY);
// The commands from start to end, a framed screen's, scaled by fill about centreY.
void Screen_Fill(Gfx* start, Gfx* end, f32 fill, f32 centreY);

// What a walk over a screen's commands does to each kind, and what else Screen_Walk needs: every command changed is one
// of the frame's own or of a copied list. inclusive is whether a rectangle's lower right corner is its last pixel, as
// in the copy and fill cycle types.
typedef struct {
    void (*scissor)(Gfx* gfx);
    void (*viewport)(Gfx* gfx);
    void (*fillRect)(Gfx* gfx, bool inclusive);
    // Its three commands.
    void (*texRect)(Gfx* gfx, bool inclusive);
    // Called with every other command, and with change false when it is only read: whether it is one to change. May be
    // NULL, and state with it, a value of its own that a list is walked with twice, read and then changed.
    bool (*other)(Gfx* gfx, bool change);
    s32* state;
} ScreenOps;

// The commands from start to end walked with ops, the lists they call copied where they hold any to change.
void Screen_WalkFrame(Gfx* start, Gfx* end, const ScreenOps* ops);
// Room for count commands until this frame has been shown, or NULL with none left.
Gfx* Screen_Alloc(s32 count);
// Where a segmented address is at this point of the walk, or NULL past RAM.
void* Screen_Resolve(u32 addr);
s32 Screen_Round(f32 v);

// The corners in pixels of a texture or fill rectangle, from its command's two words. A scissor's are the other way
// about: its upper left corner is in w0.
#define RECT_ULX(w1) ((((w1) >> 12) & 0xFFF) / 4.0f)
#define RECT_ULY(w1) (((w1) & 0xFFF) / 4.0f)
#define RECT_LRX(w0) ((((w0) >> 12) & 0xFFF) / 4.0f)
#define RECT_LRY(w0) (((w0) & 0xFFF) / 4.0f)

#endif
