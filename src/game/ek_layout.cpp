// The Expansion Kit's own screens, the course editor and the machine creator, laid out across a picture wider than
// 4:3: which part of the picture each of their panels is placed from, and the editor's cursor among the panels.
//
// Neither screen is scaled: a panel keeps its size and is placed from the picture's left edge, its right edge or its
// middle, a zone. ek.toml's hooks call the fzx_ek_zone functions where the functions that draw a panel start, and each
// writes one command, a tag, naming the zone of what follows. A tag is an RDP no-op (G_NOOP's opcode with a number of
// its own), so in a 4:3 picture it does nothing; in a wider one patches/ek/layout.c turns it into RT64's extended
// alignment when it lays the frame's commands out.
//
// The editor's cursor moves over the whole picture, its x still from 4:3's left edge (so below 0 left of 4:3's). The
// panels it presses are moved out by recomp_get_hud_shift's columns (recomp_api.cpp), so the hooks on the tests of its
// x against a right panel's move it back by as many, and the ones where the cursor becomes the menu's (EKWidget's) move
// it to where the game has the menu.

#include "recomp.h"

float fzx_get_aspect_ratio(float original);
int32_t fzx_get_hud_shift();

namespace {
    // The zones, and the tag's words, as patches/ek/layout.h has them.
    constexpr int zone_centre = 0;
    constexpr int zone_left = 1;
    constexpr int zone_right = 2;
    constexpr int zone_grid = 3;
    constexpr uint32_t tag_w0 = 0xE0000000u;
    constexpr uint32_t tag_w1 = 0x465A5800u;

    constexpr gpr game_mode = (gpr)(int32_t)0x8079A4B4;            // ek_gGameMode
    constexpr gpr works_machine_mode = (gpr)(int32_t)0x80136820;   // ek_gWorksMachineMode
    constexpr gpr editor_state = (gpr)(int32_t)0x800D6CA8;         // ek_gCourseEditContext.state
    constexpr gpr cursor_x = (gpr)(int32_t)0x800F6824;             // ek_gCourseEditCursorXPos
    constexpr gpr menu_cursor_x = (gpr)(int32_t)0x8003A550;        // ek_gCourseEditMenuCursorXPos
    constexpr int32_t game_mode_mask = 0x1F;
    constexpr int32_t mode_create_machine = 0x10;                  // GAMEMODE_CREATE_MACHINE
    constexpr int32_t machine_mode_parts = 17;                     // MACHINE_MODE_PARTS
    constexpr int32_t state_in_menu = 1;                           // COURSE_EDIT_IN_MENU

    // The editor's menu bar: its menus end, and its OPTION and EXIT at the right start, at this column.
    constexpr int32_t menu_right = 264;
    // A column of the menu's cursor that no part of the menu bar is at.
    constexpr int32_t menu_nowhere = 320;

    int32_t s32_of(gpr value) {
        return (int32_t)(uint32_t)value;
    }
}

// The tag of a zone written at *gfx, a function's display list pointer, moved past it.
extern "C" void fzx_ek_zone(uint8_t* rdram, gpr* gfx, int zone) {
    MEM_W(0, *gfx) = (int32_t)tag_w0;
    MEM_W(4, *gfx) = (int32_t)(tag_w1 | (uint32_t)zone);
    *gfx = (gpr)(int32_t)((uint32_t)*gfx + 8);
}

// The same with the display list pointer in the game's memory, at address.
extern "C" void fzx_ek_zone_at(uint8_t* rdram, gpr address, int zone) {
    gpr gfx = MEM_W(0, address);
    fzx_ek_zone(rdram, &gfx, zone);
    MEM_W(0, address) = s32_of(gfx);
}

// CourseEdit_DrawControlPointInfo's panel: the game has it at the left with the cursor at the right, past column 224.
extern "C" void fzx_ek_zone_control_point(uint8_t* rdram, gpr address) {
    fzx_ek_zone_at(rdram, address, (MEM_W(0, cursor_x) > 224) ? zone_left : zone_right);
}

// The editor's cursor: over the picture, or in the menu, at the left or at OPTION and EXIT at the right.
extern "C" void fzx_ek_zone_cursor(uint8_t* rdram, gpr* gfx) {
    int zone = zone_centre;
    if (MEM_W(0, editor_state) == state_in_menu) {
        zone = (MEM_W(0, menu_cursor_x) < menu_right) ? zone_left : zone_right;
    }
    fzx_ek_zone(rdram, gfx, zone);
}

// BorderedBox_Draw, which the options and Records call too: the creator's colour box is among its right panels.
extern "C" void fzx_ek_zone_box(uint8_t* rdram, gpr* gfx) {
    if ((MEM_W(0, game_mode) & game_mode_mask) == mode_create_machine) {
        fzx_ek_zone(rdram, gfx, zone_right);
    }
}

// MachineCreate_DrawColorGradientRectangle, by its left column: 25 is behind the machine, at the left, 24 behind a row
// of the parts, and 12 the whole of the entry's screen.
extern "C" void fzx_ek_zone_gradient(uint8_t* rdram, gpr* gfx, gpr left) {
    int32_t column = s32_of(left) & 0xFFFF;
    fzx_ek_zone(rdram, gfx, (column == 25) ? zone_left : ((column == 24) ? zone_grid : zone_centre));
}

// MachineCreate_DrawMachine: in its box at the left, or under the parts in the middle.
extern "C" void fzx_ek_zone_machine(uint8_t* rdram, gpr* gfx) {
    fzx_ek_zone(rdram, gfx, (MEM_W(0, works_machine_mode) == machine_mode_parts) ? zone_centre : zone_left);
}

// The cursor's x in a register, moved by the right panels' shift: with sign -1 to test it against a right panel's
// columns, with 1 back.
extern "C" void fzx_ek_right_x(gpr* x, int sign) {
    *x = (gpr)(int32_t)(s32_of(*x) + sign * fzx_get_hud_shift());
}

// The cursor's x in a register made the menu's.
extern "C" void fzx_ek_menu_x(gpr* x) {
    int32_t shift = fzx_get_hud_shift();
    int32_t left = s32_of(*x) + shift;
    int32_t right = s32_of(*x) - shift;
    *x = (gpr)(int32_t)((left < menu_right) ? left : ((right >= menu_right) ? right : menu_nowhere));
}

// func_xk2_800DEA20, the cursor stepping along the menu bar with the stick: its x in a register put over the menu's
// item, the last of which are at the right.
extern "C" void fzx_ek_menu_step_x(gpr* x) {
    int32_t shift = fzx_get_hud_shift();
    *x = (gpr)(int32_t)(s32_of(*x) + ((s32_of(*x) < menu_right) ? -shift : shift));
}

// An info box beside a control point, whose left column the game keeps at 1 or more: in a wider picture its own, from
// where the game stored it before.
extern "C" void fzx_ek_box_left(uint8_t* rdram, gpr* left, gpr stored) {
    if (fzx_get_aspect_ratio(4.0f / 3.0f) > 4.0f / 3.0f) {
        *left = MEM_W(0, stored);
    }
}
