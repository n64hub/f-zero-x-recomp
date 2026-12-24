// The course editor's cursor, and the marks over its course, past 4:3's sides in a wider picture (RT64's Aspect Ratio
// Expand). layout.c lays the editor's panels out and its 3D view fills the picture, but the game keeps its cursor from
// 24 to 295 and counts a point of the course as off the screen past 0 and 320, so the course at a wide picture's sides
// could be seen but not pointed at. Here both reach as far out from the picture's sides as they do from 4:3's.
//
// The functions are the decomp's (src/overlays/course_edit: 1A0B50.c, 188850.c, 191080.c) with the columns on either
// side as Course_GetSideColumns has them, none in a 4:3 picture. A point's column is in the game's 320 all the while,
// less than 0 to the left of them, and what is drawn there is layout.c's to place.

#include "patches.h"
#include "fzx_game.h"
#include "fzx_camera.h"
#include "fzx_expansion_kit.h"
#include "sfx.h"

extern Camera ek_gCameras[];
extern Controller ek_gControllers[];
extern s32 ek_gPlayerControlPorts[];
extern Controller* ek_sCourseEditController;
extern s32 ek_gCourseEditOptions[];
extern f32 ek_sCourseEditCursorSpeedScales[];
extern f32 ek_D_xk2_800F6834;
extern s32 ek_gCourseEditInfoControlPoint;
extern s32 ek_gCourseEditCursorXPos;
extern s32 ek_gCourseEditCursorYPos;
extern f32 ek_sMouseClickTopOffset;
s32 ek_Math_Round(f32 num);
void ek_Audio_TriggerSystemSE(u8 sfxId);

// How many of the game's columns the picture has on either side of its 320.
static s32 Course_GetSideColumns(void) {
    return (s32) ((SCREEN_WIDTH / 2) * (recomp_get_aspect_ratio(4.0f / 3.0f) / (4.0f / 3.0f) - 1.0f) + 0.5f);
}

// Where a point of the course is on the screen, false off it.
static bool Course_Project(Vec3f pos, s32* x, s32* y) {
    MtxF* mtx = &ek_gCameras[0].projectionViewMtx;
    s32 side = Course_GetSideColumns();
    f32 depth = (mtx->m[0][2] * pos.x) + (mtx->m[1][2] * pos.y) + (mtx->m[2][2] * pos.z) + mtx->m[3][2];
    f32 scale;
    f32 screenY;

    if ((depth < 0.0f) || (depth > 65536.0f)) {
        return false;
    }
    scale = 1.0f / ((mtx->m[0][3] * pos.x) + (mtx->m[1][3] * pos.y) + (mtx->m[2][3] * pos.z) + mtx->m[3][3]);
    screenY = ((mtx->m[0][1] * pos.x) + (mtx->m[1][1] * pos.y) + (mtx->m[2][1] * pos.z) + mtx->m[3][1]) * scale;
    *x = ek_Math_Round(
        (SCREEN_WIDTH / 2) * ((mtx->m[0][0] * pos.x) + (mtx->m[1][0] * pos.y) + (mtx->m[2][0] * pos.z) + mtx->m[3][0]) *
            scale +
        (SCREEN_WIDTH / 2));
    *y = ek_Math_Round(-(SCREEN_HEIGHT / 2) * screenY + (SCREEN_HEIGHT / 2));
    return (*x >= -side) && (*x < SCREEN_WIDTH + side) && (*y >= 0) && (*y < SCREEN_HEIGHT);
}

RECOMP_PATCH s32 ek_CourseEdit_GetScreenPosition(Vec3f pos, s32* screenXPosPtr, s32* screenYPosPtr) {
    s32 x;
    s32 y;

    if (!Course_Project(pos, &x, &y)) {
        return -1;
    }
    *screenXPosPtr = x;
    *screenYPosPtr = y;
    return 0;
}

RECOMP_PATCH s32 ek_CourseEdit_CheckPositionOnScreen(Vec3f pos) {
    s32 x;
    s32 y;

    return Course_Project(pos, &x, &y) ? 0 : -1;
}

// The cursor kept 24 columns inside the picture's sides, and in the lines given.
static void Course_ClampCursor(s32 top) {
    s32 side = Course_GetSideColumns();

    if (ek_gCourseEditCursorXPos < 24 - side) {
        ek_gCourseEditCursorXPos = 24 - side;
    }
    if (ek_gCourseEditCursorXPos > 295 + side) {
        ek_gCourseEditCursorXPos = 295 + side;
    }
    if (ek_gCourseEditCursorYPos < top) {
        ek_gCourseEditCursorYPos = top + 1;
    }
    if (ek_gCourseEditCursorYPos > 212) {
        ek_gCourseEditCursorYPos = 212;
    }
}

// The cursor moved by the stick.
RECOMP_PATCH void ek_func_xk2_800D934C(void) {
    f32 cursorSpeed;
    s32 cursorSpeedOption;
    s32 lastCursorYPos;
    s32 stickX;
    s32 stickY;

    ek_sCourseEditController = &ek_gControllers[ek_gPlayerControlPorts[0]];

    stickX = ek_sCourseEditController->stickX;
    stickY = ek_sCourseEditController->stickY;
    if ((SQ(stickX) + SQ(stickY)) != 0) {
        ek_gCourseEditInfoControlPoint = -1;
    }

    cursorSpeedOption = ek_gCourseEditOptions[COURSE_EDIT_OPTION_CURSOR_SPEED];
    if ((cursorSpeedOption < 0) || (cursorSpeedOption >= 9)) {
        ek_gCourseEditOptions[COURSE_EDIT_OPTION_CURSOR_SPEED] = cursorSpeedOption = 4;
    }
    cursorSpeed = ek_sCourseEditCursorSpeedScales[cursorSpeedOption] * ek_D_xk2_800F6834;
    lastCursorYPos = ek_gCourseEditCursorYPos;
    ek_gCourseEditCursorXPos += (cursorSpeed * stickX) / 2;
    ek_gCourseEditCursorYPos -= (cursorSpeed * stickY) / 2;
    if ((lastCursorYPos >= 36) && (ek_gCourseEditCursorYPos < 36)) {
        ek_Audio_TriggerSystemSE(NA_SE_35);
    }
    Course_ClampCursor(20);
}

// The same while something is held or a box is drawn.
RECOMP_PATCH void ek_func_xk2_800D950C(void) {
    f32 cursorSpeed;
    s32 stickX = ek_sCourseEditController->stickX;
    s32 stickY = ek_sCourseEditController->stickY;

    if ((SQ(stickX) + SQ(stickY)) < 100) {
        return;
    }
    stickX = (stickX < 0) ? -stickX * stickX : stickX * stickX;
    stickY = (stickY < 0) ? -stickY * stickY : stickY * stickY;
    cursorSpeed = ek_sCourseEditCursorSpeedScales[ek_gCourseEditOptions[COURSE_EDIT_OPTION_CURSOR_SPEED]] *
                  ek_D_xk2_800F6834;
    ek_gCourseEditCursorXPos += (cursorSpeed * stickX) / 128;
    ek_gCourseEditCursorYPos -= (cursorSpeed * stickY) / 128;
    Course_ClampCursor(56);
}

// The mark that bounces over a point.
RECOMP_PATCH void ek_CourseEdit_DrawMouseClick(Gfx** gfxP, s32 left, s32 top) {
    s32 side = Course_GetSideColumns();
    Gfx* gfx;

    left -= 8;
    top = ((s32) (ek_sMouseClickTopOffset + 0.5f) + top) - 28;
    if ((left >= -side) && (left < SCREEN_WIDTH + side) && (top >= 40) && (top < SCREEN_HEIGHT)) {
        gfx = *gfxP;

        gSPTextureRectangle(gfx++, left << 2, top << 2, (left + 16) << 2, (top + 16) << 2, 0, 0, 0, 1 << 10, 1 << 10);

        *gfxP = gfx;
    }
}
