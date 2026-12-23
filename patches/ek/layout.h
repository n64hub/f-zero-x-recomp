#ifndef __EK_LAYOUT_H__
#define __EK_LAYOUT_H__

#include "patches.h"

// The Kit's own screens laid out across a picture wider than 4:3 (layout.c).

// The zones a screen's panels are placed from: the picture's middle, its left or right edge, and the grid of the
// creator's parts, spread between them. src/game/ek_layout.cpp has them too.
#define LAYOUT_CENTRE 0
#define LAYOUT_LEFT 1
#define LAYOUT_RIGHT 2
#define LAYOUT_GRID 3

// A tag, the zone of the commands after it: G_NOOP's opcode with a number of its own, which nothing acts on.
#define LAYOUT_TAG_W0 0xE0000000
#define LAYOUT_TAG_W1 0x465A5800

// Whether a game mode is one of these screens, and so not in the frame widescreen.c scales.
bool Layout_IsLaidOut(s32 mode);
// Around such a screen's drawing in a picture wider than 4:3: Layout_Begin at its start, and Layout_End, which lays out
// the commands from start to gfx. Both return the display list pointer past what they write.
Gfx* Layout_Begin(Gfx* gfx);
Gfx* Layout_End(Gfx* start, Gfx* gfx, s32 mode);

#endif
