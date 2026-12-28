#ifndef __DEPTH_CLEAR_H__
#define __DEPTH_CLEAR_H__

#include "patches.h"

// A screen's first list, given a clear of the whole depth buffer (depth_clear.c).
void DepthClear_Whole(Gfx* list);

// The same for the USA game's lists that the frame's commands from start to end call.
void DepthClear_WholeInFrame(Gfx* start, Gfx* end);

#endif
