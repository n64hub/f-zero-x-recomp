// The Expansion Kit's own screens, the course editor and the machine creator, laid out across a picture wider than 4:3
// (RT64's Aspect Ratio Expand). Unlike the menus (../screen.c) neither is scaled: the editor's 3D view and the
// creator's backdrop fill the picture, and each panel keeps its size and is placed from the picture's left edge, its
// right edge or its middle, a zone.
//
// The hooks on the functions that draw the panels (ek.toml, src/game/ek_layout.cpp) leave a tag in the display list
// where a zone's commands start. widescreen.c's func_80069698 draws the screen between Layout_Begin and Layout_End, and
// Layout_End walks what it drew (Screen_WalkFrame), where:
// - a tag calls a list that sets RT64's extended origins for the zone (gEXSetRectAlign, and in the creator, whose
//   models stand in its panels, gEXSetViewportAlign), so the rectangles after it need no change of their own. RT64
//   moves those as far as HUD Placement says, recomp_get_hud_shift's columns;
// - a scissor as wide as the game's frame, 12 to 308, reaches the picture's edges, and its top and bottom with them,
//   and a narrower one, round a panel, is placed with its zone;
// - a rectangle as wide as the frame spans the picture, the creator's backdrop keeping its texture's shape, and a shade
//   as wide as the menu bar in a side's zone reaches from one side's panels to the other's;
// - a rectangle in the middle's zone placed past 4:3's sides, where the editor's cursor and the marks over its course
//   go, is drawn there. The game's corners are 12 bits, so one left of 0 comes round to the far right, and one wholly
//   past 4:3's right edge is out of the game's screen: a fill rectangle is given its corners as RT64's signed offsets,
//   and a texture rectangle, which samples wrongly outside the scissor's columns, is given where it is once the 320 are
//   stretched across the picture (G_EX_ASPECT_STRETCH);
// - in the creator's grid of parts, seven columns from 24 to 296, each part's cell is spread to its share of the
//   width between the side panels' edges: a cell's box is widened, and what is in it moved with its middle.

#include "patches.h"
#include "fzx_game.h"
#include "rt64_extended_gbi.h"
#include "ek/layout.h"

#define Screen_WalkFrame ek_Screen_WalkFrame
#define Screen_Alloc ek_Screen_Alloc
#define Screen_Resolve ek_Screen_Resolve
#define Screen_Round ek_Screen_Round
#include "screen.h"

// The frame's sides and lines, as far in from the screen's as the game draws (its rectangles stop a pixel short).
#define FRAME_LEFT 12.0f
#define FRAME_RIGHT 307.0f
#define FRAME_TOP 8.0f
#define FRAME_BOTTOM 231.0f
// The menu bar's sides.
#define BAR_LEFT 24.0f
#define BAR_RIGHT 295.0f
#define CENTRE_X (SCREEN_WIDTH / 2.0f)
// Half the grid of parts' width, a cell's width, and the line its cells end above, over the weight and OK.
#define GRID_HALF 136.0f
#define GRID_CELL 39.0f
#define GRID_BOTTOM 152.0f
// A corner past this is one left of the screen, come round: a corner is 0 to 1023.75.
#define CORNER_WRAP 672.0f
// The creator's backdrop is a texture this many texels wide, repeated.
#define BACKDROP_WIDTH 64.0f

static s32 sLayoutZone;
static bool sLayoutCreator;
// The picture's width over 4:3's, and the columns a side's panels are moved out.
static f32 sLayoutWiden;
static f32 sLayoutShift;

bool Layout_IsLaidOut(s32 mode) {
    return (mode == GAMEMODE_COURSE_EDIT) || (mode == GAMEMODE_CREATE_MACHINE);
}

// RT64's origins for a zone: from the right edge a rectangle's x is less 4:3's width.
static Gfx* Layout_SetRectAlign(Gfx* gfx, s32 zone) {
    switch (zone) {
        case LAYOUT_LEFT:
            gEXSetRectAlign(gfx++, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_LEFT, 0, 0, 0, 0);
            break;
        case LAYOUT_RIGHT:
            gEXSetRectAlign(gfx++, G_EX_ORIGIN_RIGHT, G_EX_ORIGIN_RIGHT, -SCREEN_WIDTH * 4, 0, -SCREEN_WIDTH * 4, 0);
            break;
        default:
            gEXSetRectAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
            break;
    }
    return gfx;
}

static Gfx* Layout_SetViewportAlign(Gfx* gfx, s32 zone) {
    switch (zone) {
        case LAYOUT_LEFT:
            gEXSetViewportAlign(gfx++, G_EX_ORIGIN_LEFT, 0, 0);
            break;
        case LAYOUT_RIGHT:
            gEXSetViewportAlign(gfx++, G_EX_ORIGIN_RIGHT, -SCREEN_WIDTH * 4, 0);
            break;
        default:
            gEXSetViewportAlign(gfx++, G_EX_ORIGIN_CENTER, -(SCREEN_WIDTH / 2) * 4, 0);
            break;
    }
    return gfx;
}

static bool Layout_Tag(Gfx* gfx, bool change) {
    Gfx* list;
    Gfx* cmd;

    if ((gfx->words.w0 != LAYOUT_TAG_W0) || ((gfx->words.w1 & 0xFFFFFF00) != LAYOUT_TAG_W1)) {
        return false;
    }
    sLayoutZone = gfx->words.w1 & 0xFF;
    if (change) {
        cmd = list = Screen_Alloc(5);
        if (list != NULL) {
            cmd = Layout_SetRectAlign(cmd, sLayoutZone);
            if (sLayoutCreator) {
                cmd = Layout_SetViewportAlign(cmd, sLayoutZone);
            }
            gSPEndDisplayList(cmd++);
            gSPDisplayList(gfx, list);
        }
    }
    return true;
}

static f32 Layout_Corner(f32 v) {
    return (v > CORNER_WRAP) ? (v - 1024.0f) : v;
}

static void Layout_Scissor(Gfx* gfx) {
    u32 w0 = gfx->words.w0;
    u32 w1 = gfx->words.w1;
    s32 mode = (w1 >> 24) & 3;
    s32 ulx = RECT_ULX(w0);
    s32 uly = RECT_ULY(w0);
    s32 lrx = RECT_LRX(w1);
    s32 lry = RECT_LRY(w1);
    Gfx* list;
    Gfx* cmd;

    if ((ulx > FRAME_LEFT || lrx < FRAME_RIGHT) && (sLayoutZone != LAYOUT_LEFT) && (sLayoutZone != LAYOUT_RIGHT)) {
        return;
    }
    cmd = list = Screen_Alloc(3);
    if (list == NULL) {
        return;
    }
    if ((ulx <= FRAME_LEFT) && (lrx >= FRAME_RIGHT)) {
        uly = (uly <= FRAME_TOP) ? 0 : uly;
        lry = (lry >= FRAME_BOTTOM) ? SCREEN_HEIGHT : lry;
        gEXSetScissor(cmd++, mode, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, uly, 0, lry);
    } else if (sLayoutZone == LAYOUT_LEFT) {
        gEXSetScissor(cmd++, mode, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_LEFT, ulx, uly, lrx, lry);
    } else {
        gEXSetScissor(cmd++, mode, G_EX_ORIGIN_RIGHT, G_EX_ORIGIN_RIGHT, ulx - SCREEN_WIDTH, uly, lrx - SCREEN_WIDTH,
                      lry);
    }
    // gEXSetScissor is two commands in one macro.
    cmd = list + 2;
    gSPEndDisplayList(cmd++);
    gSPDisplayList(gfx, list);
}

// Where the grid spreads a column to.
static f32 Layout_SpreadX(f32 x) {
    return CENTRE_X + (x - CENTRE_X) * (GRID_HALF + sLayoutShift) / GRID_HALF;
}

// How far what stands about x is moved by its cell's middle.
static f32 Layout_CellShift(f32 x) {
    s32 cell = (s32) ((x - (CENTRE_X - GRID_HALF)) / GRID_CELL);
    f32 middle;

    cell = (cell < 0) ? 0 : ((cell > 6) ? 6 : cell);
    // The first cell's box is from 23 to 62.
    middle = CENTRE_X - GRID_HALF - 1.0f + (cell + 0.5f) * GRID_CELL;
    return Screen_Round(Layout_SpreadX(middle) - middle);
}

static void Layout_Viewport(Gfx* gfx) {
    Vp* vp;
    Vp* copy;

    if (sLayoutZone != LAYOUT_GRID) {
        return;
    }
    vp = Screen_Resolve(gfx->words.w1);
    copy = (Vp*) Screen_Alloc(2);
    if ((vp == NULL) || (copy == NULL)) {
        return;
    }
    *copy = *vp;
    copy->vp.vtrans[0] = vp->vp.vtrans[0] + (s32) Layout_CellShift(vp->vp.vtrans[0] / 4.0f) * 4;
    gfx->words.w1 = (u32) copy;
}

// A fill rectangle's command with its corners, in quarter pixels, given by RT64's signed offsets.
static Gfx* Layout_OffsetFill(Gfx* cmd, u32 w0, s32 x0, s32 y0, s32 x1, s32 y1) {
    gEXSetRectAlign(cmd++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, x0, y0, x1, y1);
    cmd->words.w0 = w0 & 0xFF000000;
    cmd->words.w1 = 0;
    return cmd + 1;
}

static void Layout_FillRect(Gfx* gfx, bool inclusive) {
    u32 w0 = gfx->words.w0;
    u32 w1 = gfx->words.w1;
    f32 last = inclusive ? 1.0f : 0.0f;
    // Its corners, the lower right one as the cycle type has it.
    f32 x0 = Layout_Corner(RECT_ULX(w1));
    f32 y0 = RECT_ULY(w1);
    f32 x1 = Layout_Corner(RECT_LRX(w0));
    f32 y1 = RECT_LRY(w0);
    f32 shift;
    Gfx* list;
    Gfx* cmd;

    if ((x0 <= FRAME_LEFT) && (x0 >= 0.0f) && (x1 >= FRAME_RIGHT) && (x1 <= SCREEN_WIDTH)) {
        // The whole picture's width, which RT64 stretches across the window as its scissor.
        cmd = list = Screen_Alloc(6);
        if (list == NULL) {
            return;
        }
        x1 = SCREEN_WIDTH - last;
        y0 = (y0 <= FRAME_TOP) ? 0.0f : y0;
        y1 = (y1 >= FRAME_BOTTOM) ? (SCREEN_HEIGHT - last) : y1;
        cmd = Layout_SetRectAlign(cmd, LAYOUT_CENTRE);
        cmd->words.w0 = (w0 & 0xFF000000) | ((u32) (x1 * 4.0f) << 12) | (u32) (y1 * 4.0f);
        cmd->words.w1 = (u32) (y0 * 4.0f);
        cmd++;
    } else if ((sLayoutZone == LAYOUT_LEFT) || (sLayoutZone == LAYOUT_RIGHT)) {
        if ((x0 > BAR_LEFT) || (x1 < BAR_RIGHT)) {
            return;
        }
        // From the left panels' edge to the right's.
        cmd = list = Screen_Alloc(6);
        if (list == NULL) {
            return;
        }
        gEXSetRectAlign(cmd++, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, -SCREEN_WIDTH * 4, 0);
        cmd = list + 2;
        *cmd++ = *gfx;
    } else {
        if ((sLayoutZone == LAYOUT_GRID) && (y0 < GRID_BOTTOM)) {
            if (x1 + last - x0 > 4.0f) {
                x0 = Screen_Round(Layout_SpreadX(x0));
                x1 = Screen_Round(Layout_SpreadX(x1 + last)) - last;
            } else {
                // A border's side, moved with the edge of the cell it is at.
                shift = Screen_Round(Layout_SpreadX(x0) - x0);
                x0 += shift;
                x1 += shift;
            }
        } else if ((x0 >= 0.0f) && (x1 + last <= SCREEN_WIDTH)) {
            return;
        }
        cmd = list = Screen_Alloc(6);
        if (list == NULL) {
            return;
        }
        Layout_OffsetFill(cmd, w0, Screen_Round(x0 * 4.0f), Screen_Round(y0 * 4.0f), Screen_Round(x1 * 4.0f),
                          Screen_Round(y1 * 4.0f));
        cmd = list + 3;
    }
    cmd = Layout_SetRectAlign(cmd, sLayoutZone);
    gSPEndDisplayList(cmd++);
    gSPDisplayList(gfx, list);
}

static f32 Layout_Ceil(f32 v) {
    s32 i = (s32) v;

    return (i < v) ? (i + 1) : i;
}

// The texture rectangle at gfx, its three commands, drawn from x0, y0 to x1, y1 (its last pixels' far edges) in the
// picture's columns, by a list it calls in its place: where those are once the picture's 320 are stretched across it.
static void Layout_StretchRect(Gfx* gfx, bool inclusive, f32 x0, f32 y0, f32 x1, f32 y1) {
    Gfx* list = Screen_Alloc(10);
    Gfx* cmd = list;
    u32 d = gfx[2].words.w1;
    f32 dsdx = (s16) (d >> 16);
    // In the copy cycle type RT64 takes its lower right corner to be three quarters of a pixel on.
    s32 last = inclusive ? 3 : 0;
    s32 left = Screen_Round((CENTRE_X + (x0 - CENTRE_X) / sLayoutWiden) * 4.0f);
    s32 right = Screen_Round((CENTRE_X + (x1 - CENTRE_X) / sLayoutWiden) * 4.0f);
    f32 columns = Layout_Ceil(right / 4.0f) - Layout_Ceil(left / 4.0f);

    if (list == NULL) {
        return;
    }
    if (columns > 0.0f) {
        dsdx = dsdx * (x1 - x0) / columns;
    }
    gEXSetRectAspect(cmd++, G_EX_ASPECT_STRETCH);
    gEXSetRectAlign(cmd++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left, Screen_Round(y0 * 4.0f), right - last,
                    Screen_Round(y1 * 4.0f) - last);
    cmd = list + 3;
    cmd[0].words.w0 = gfx[0].words.w0 & 0xFF000000;
    cmd[0].words.w1 = gfx[0].words.w1 & 0xFF000000;
    cmd[1] = gfx[1];
    cmd[2].words.w0 = gfx[2].words.w0;
    cmd[2].words.w1 = ((u32) Screen_Round(dsdx) << 16) | (d & 0xFFFF);
    cmd += 3;
    cmd = Layout_SetRectAlign(cmd, sLayoutZone);
    gEXSetRectAspect(cmd++, G_EX_ASPECT_AUTO);
    gSPEndDisplayList(cmd++);
    gSPDisplayList(&gfx[0], list);
    gSPNoOp(&gfx[1]);
    gSPNoOp(&gfx[2]);
}

// The creator's backdrop, strips as wide as the frame of a texture repeated along them: across the picture and to its
// top and bottom, each texel as big as before.
static void Layout_Backdrop(Gfx* gfx, bool inclusive, f32 y0, f32 y1) {
    f32 last = inclusive ? 1.0f : 0.0f;
    f32 texels = inclusive ? 4096.0f : 1024.0f;
    u32 st = gfx[1].words.w1;
    u32 d = gfx[2].words.w1;
    f32 dsdx = (s16) (d >> 16);
    f32 s = (s16) (st >> 16) / 32.0f;
    f32 t = (s16) (st & 0xFFFF) / 32.0f;

    // The texture's column at the picture's left edge.
    s -= (RECT_ULX(gfx[0].words.w1) + CENTRE_X * (sLayoutWiden - 1.0f)) * dsdx / texels;
    while (s < 0.0f) {
        s += BACKDROP_WIDTH;
    }
    if (y0 <= FRAME_TOP) {
        t -= y0 * (s16) (d & 0xFFFF) / 1024.0f;
        y0 = 0.0f;
    }
    if (y1 >= FRAME_BOTTOM) {
        y1 = SCREEN_HEIGHT - last;
    }
    gfx[0].words.w0 = (gfx[0].words.w0 & 0xFF000000) | ((u32) ((SCREEN_WIDTH - last) * 4.0f) << 12) | (u32) (y1 * 4.0f);
    gfx[0].words.w1 = (gfx[0].words.w1 & 0xFF000000) | (u32) (y0 * 4.0f);
    gfx[1].words.w1 = ((u32) Screen_Round(s * 32.0f) << 16) | ((u32) Screen_Round(t * 32.0f) & 0xFFFF);
    gfx[2].words.w1 = ((u32) Screen_Round(dsdx * sLayoutWiden) << 16) | (d & 0xFFFF);
}

// The texture rectangle at gfx across the picture, from its left edge to its right, which RT64 stretches as it is as
// wide as its scissor. One as wide as the frame is only a colour outside the creator.
static void Layout_WideRect(Gfx* gfx, bool inclusive, f32 y0, f32 y1) {
    Gfx* list = Screen_Alloc(8);
    Gfx* cmd = list;
    f32 last = inclusive ? 1.0f : 0.0f;

    if (list == NULL) {
        return;
    }
    y0 = (y0 <= FRAME_TOP) ? 0.0f : y0;
    y1 = (y1 >= FRAME_BOTTOM) ? (SCREEN_HEIGHT - last) : y1;
    cmd = Layout_SetRectAlign(cmd, LAYOUT_CENTRE);
    cmd[0].words.w0 = (gfx[0].words.w0 & 0xFF000000) | ((u32) ((SCREEN_WIDTH - last) * 4.0f) << 12) | (u32) (y1 * 4.0f);
    cmd[0].words.w1 = (gfx[0].words.w1 & 0xFF000000) | (u32) (y0 * 4.0f);
    cmd[1] = gfx[1];
    cmd[2] = gfx[2];
    cmd = Layout_SetRectAlign(cmd + 3, sLayoutZone);
    gSPEndDisplayList(cmd++);
    gSPDisplayList(&gfx[0], list);
    gSPNoOp(&gfx[1]);
    gSPNoOp(&gfx[2]);
}

static void Layout_TexRect(Gfx* gfx, bool inclusive) {
    u32 w0 = gfx[0].words.w0;
    u32 w1 = gfx[0].words.w1;
    f32 last = inclusive ? 1.0f : 0.0f;
    f32 x0 = Layout_Corner(RECT_ULX(w1));
    f32 y0 = RECT_ULY(w1);
    f32 x1 = Layout_Corner(RECT_LRX(w0)) + last;
    f32 y1 = RECT_LRY(w0) + last;
    f32 shift = 0.0f;

    if ((x0 <= FRAME_LEFT) && (x0 >= 0.0f) && (x1 >= FRAME_RIGHT) && (x1 <= SCREEN_WIDTH)) {
        if (!sLayoutCreator) {
            Layout_WideRect(gfx, inclusive, y0, y1 - last);
            return;
        }
        if (sLayoutZone == LAYOUT_CENTRE) {
            Layout_Backdrop(gfx, inclusive, y0, y1 - last);
            return;
        }
    }
    if ((sLayoutZone == LAYOUT_LEFT) || (sLayoutZone == LAYOUT_RIGHT)) {
        return;
    }
    if (sLayoutZone == LAYOUT_GRID) {
        if (y0 < GRID_BOTTOM) {
            shift = Layout_CellShift((x0 + x1) / 2.0f);
        } else if (x0 > CENTRE_X + GRID_HALF / 2.0f) {
            // OK, under the last column.
            shift = Screen_Round(sLayoutShift);
        }
    } else if ((x0 >= 0.0f) && (x1 <= SCREEN_WIDTH)) {
        return;
    }
    if (shift != 0.0f || (x0 < 0.0f) || (x1 > SCREEN_WIDTH)) {
        Layout_StretchRect(gfx, inclusive, x0 + shift, y0, x1 + shift, y1);
    }
}

static const ScreenOps sLayoutOps = {
    Layout_Scissor, Layout_Viewport, Layout_FillRect, Layout_TexRect, Layout_Tag, &sLayoutZone,
};

Gfx* Layout_Begin(Gfx* gfx) {
    gfx->words.w0 = LAYOUT_TAG_W0;
    gfx->words.w1 = LAYOUT_TAG_W1 | LAYOUT_CENTRE;
    return gfx + 1;
}

Gfx* Layout_End(Gfx* start, Gfx* gfx, s32 mode) {
    sLayoutZone = LAYOUT_CENTRE;
    sLayoutCreator = mode == GAMEMODE_CREATE_MACHINE;
    sLayoutWiden = recomp_get_aspect_ratio(4.0f / 3.0f) / (4.0f / 3.0f);
    sLayoutShift = recomp_get_hud_shift();
    Screen_WalkFrame(start, gfx, &sLayoutOps);
    gfx = Layout_SetRectAlign(gfx, LAYOUT_CENTRE);
    gEXSetViewportAlign(gfx++, G_EX_ORIGIN_NONE, 0, 0);
    return gfx;
}
