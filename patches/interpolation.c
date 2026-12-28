// What RT64 needs to interpolate the game's frames to the display's rate: each camera's projection and view as two
// matrices, and an id for each camera and each racer's matrices, so a frame's are paired with the frame before's by who
// they are.
//
// The game loads each camera as one matrix, its projection times its view (Camera_UpdateProjectionViewMtx, unk_20208
// [camera id] in the gfx pool), and RT64 splits such a matrix in two by assuming a frustum centred on the screen. The
// game's isn't (its frustum has a centre, camera->frustrumCenterX/Y), so the view RT64 found was turned, and the
// frames between two of the game's drew whatever was near the camera, the player's machine most of all, turned away
// and back each game frame. Here each camera's load is its projection and then its view, in floats (gEXMatrixFloat),
// from the camera's own (camera->projectionMtx and viewMtx, whose product the game loads): the same matrix, which RT64
// keeps as the two it is.
//
// Untagged, RT64 pairs a frame's matrices with the frame before's by their draw calls and how close the matrices are,
// and the machines, all drawn from a few models, were paired with each other. Racer_Draw (src/game/racer.c, not matched
// C in the decomp) draws every racer, its shadow and its attack highlight with matrices at fixed places in the gfx pool,
// indexed by the racer's id (unk_20308, unk_20A88 and unk_21208).
//
// So rather than copies of Racer_Draw and the other functions that draw a camera's view, each frame's finished list
// (Gfx_FullSync) is read for the matrix loads from those places, and each one is replaced by a call to a list of a few
// commands: the group with its id, the load (a camera's in two), and the end. A group stays on until the next is set,
// so the first other matrix the list loads after a tagged one is wrapped the same way with RT64's own untagged group.
// The lists are this file's, a set for each of the game's two gfx pools, written while the game builds a frame in one
// pool and RT64 may still read the other's.
//
// The machines' boosters (their exhaust glow) are drawn after aSetupBoosterDL with an identity model matrix, their
// vertices put in world space each frame from the racer's matrix and the camera's axes, one load of the effects buffer
// per racer drawn (Racer_Draw's loop, from the last racer to the first, those with no boosters or crashed or spinning
// out left out). Untagged they kept the place of the game frame they were drawn in while the machine around them was
// interpolated, a frame ahead of it at speed. Each load gets the racer's id, with the view, and an identity load of
// its own, so RT64 has a transform for it and blends its vertices from the frame before's (G_EX_COMPONENT_INTERPOLATE
// for the vertices). RT64 takes the group current at a transform's first vertex, so what is drawn after the boosters
// (the time trial's ghosts' boosters, the list after them) is given its own untagged transform the same way.
//
// A machine that comes into view, a rival passing the camera most of all, was a frame ahead of the camera in the frames
// between: RT64 had no matrix of the frame before to blend it from, and in its second frame took its whole speed for a
// jump, having seen it stand still. So the racers a view leaves out have their matrices loaded too, after the view's
// machines, each for one vertex no triangle uses (write_unseen), and whether a racer jumped is said here, from how far
// it moved since the last frame, not left to RT64.
//
// The transitions that turn the last screen's picture over in tiles (Transition_TiledDraw) have a camera of their own,
// and in their first frame RT64 blended it from the camera of the screen before, the whole picture tilted for a frame.
// Their camera and tiles have ids too, so the first frame has nothing to be blended from and is drawn as it is.

#include "patches.h"
#include "depth_clear.h"
#include "fzx_camera.h"
#include "fzx_racer.h"
#include "rt64_extended_gbi.h"

// src/sys/sys_gfx.c's, which no header declares.
extern GfxPool* gGfxPool;
extern Gfx* gMasterDisp;
extern s32 D_800DCCFC;

// "FZ", the kind of matrix and the racer's or camera's index.
#define FZX_ID(kind, index) (0x465A0000u | ((kind) << 8) | (index))
#define KIND_MACHINE 1
#define KIND_SHADOW 2
#define KIND_HIGHLIGHT 3
#define KIND_CAMERA 4
#define KIND_BOOSTER 5
#define KIND_TILE_CAMERA 6
#define KIND_TILE 7

// A racer's boosters are drawn once for each player's view, so their id has the view too.
#define FZX_VIEW_ID(kind, view, index) (FZX_ID(kind, index) | ((u32) (view) << 12))

// A gfx pool member's segmented address: the game loads them through segment 1, set to the pool being built.
#define POOL_ADDRESS(member) (0x01000000u + (u32) __builtin_offsetof(GfxPool, member))

#define CAMERA_COUNT 4
#define RACER_COUNT 30
#define TILE_COUNT 64

#define TAG_LIST_COUNT 512
#define TAG_LIST_LENGTH 8

static Gfx sTagLists[2][TAG_LIST_COUNT][TAG_LIST_LENGTH];
static MtxF sCameraMatrices[2][CAMERA_COUNT][2];
static Gfx* sListStart;

// The matrices of the racers a view leaves out, the machine's and the shadow's, and each view's list that loads them.
#define UNSEEN_LIST_LENGTH (RACER_COUNT * 2 * TAG_LIST_LENGTH + TAG_LIST_LENGTH)

static MtxF sUnseenMatrices[2][RACER_COUNT][2];
static Gfx sUnseenLists[2][CAMERA_COUNT][UNSEEN_LIST_LENGTH];
static Vtx sUnseenVertex;

// Where each racer was in the last frame, and whether it moved here from there. The fastest machine moves about 150
// units a frame; one put back on the track or on the grid is farther.
#define RACER_MAX_STEP 300.0f

static Vec3f sLastPositions[RACER_COUNT];
static bool sRacerMoved[RACER_COUNT];

// The model matrix the game's effects are drawn with: their vertices are in world space.
static MtxF sIdentity = { { { 1.0f, 0.0f, 0.0f, 0.0f },
                            { 0.0f, 1.0f, 0.0f, 0.0f },
                            { 0.0f, 0.0f, 1.0f, 0.0f },
                            { 0.0f, 0.0f, 0.0f, 1.0f } } };

// src/game/racer.c's.
extern Racer* sLastRacer;
extern Gfx aSetupBoosterDL[];
extern f32 D_800CE748;
extern f32 D_800CE74C;
extern f32 D_800CE750;

// The index of a matrix in the gfx pool's array at start, of count, or -1.
static s32 pool_index(u32 address, u32 start, s32 count) {
    if ((address < start) || (address >= start + count * sizeof(Mtx)) || (((address - start) % sizeof(Mtx)) != 0)) {
        return -1;
    }

    return (address - start) / sizeof(Mtx);
}

// The id of a matrix in one of the arrays a racer's matrices are kept in, or 0.
static u32 racer_matrix_id(u32 address) {
    static const struct {
        u32 start;
        u32 kind;
    } arrays[] = {
        { POOL_ADDRESS(unk_20308), KIND_MACHINE },
        { POOL_ADDRESS(unk_20A88), KIND_SHADOW },
        { POOL_ADDRESS(unk_21208), KIND_HIGHLIGHT },
    };
    s32 i;

    for (i = 0; i < ARRAY_COUNT(arrays); i++) {
        s32 index = pool_index(address, arrays[i].start, RACER_COUNT);

        if (index >= 0) {
            return FZX_ID(arrays[i].kind, index);
        }
    }

    return 0;
}

static Camera* camera_by_id(s32 id) {
    s32 i;

    for (i = 0; i < CAMERA_COUNT; i++) {
        if (gCameras[i].id == id) {
            return &gCameras[i];
        }
    }

    return NULL;
}

// As RT64 has an untagged model matrix (TransformGroup's defaults), each component as its checks say, but a racer's
// not decomposed: its matrix is scaled on each axis from the machine's. Its place is blended unless it jumped, and a
// transition's tile's always.
static Gfx* write_model_group(Gfx* gfx, u32 id) {
    u32 decompose = G_EX_INTERPOLATE_DECOMPOSE;
    u32 position = G_EX_COMPONENT_AUTO;

    if ((id & ~0xFFu) == FZX_ID(KIND_TILE, 0)) {
        position = G_EX_COMPONENT_INTERPOLATE;
    } else if (id != G_EX_ID_AUTO) {
        decompose = G_EX_INTERPOLATE_SIMPLE;
        position = sRacerMoved[id & 0xFF] ? G_EX_COMPONENT_INTERPOLATE : G_EX_COMPONENT_SKIP;
    }

    gEXMatrixGroup(gfx++, id, decompose, G_EX_NOPUSH, G_MTX_MODELVIEW, position, G_EX_COMPONENT_AUTO,
                   G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_AUTO, G_EX_ORDER_AUTO, G_EX_EDIT_NONE, G_EX_ASPECT_AUTO, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_AUTO);
    return gfx;
}

// As RT64 has an untagged camera: not decomposed, every component interpolated.
static Gfx* write_projection_group(Gfx* gfx, u32 id) {
    gEXMatrixGroup(gfx++, id, G_EX_INTERPOLATE_SIMPLE, G_EX_NOPUSH, G_MTX_PROJECTION, G_EX_COMPONENT_INTERPOLATE,
                   G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_INTERPOLATE,
                   G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO, G_EX_ORDER_AUTO,
                   G_EX_EDIT_NONE, G_EX_ASPECT_AUTO, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    return gfx;
}

// A booster's: its vertices interpolated, from the frame before's of the same id.
static Gfx* write_booster_group(Gfx* gfx, u32 id) {
    gEXMatrixGroup(gfx++, id, G_EX_INTERPOLATE_SIMPLE, G_EX_NOPUSH, G_MTX_MODELVIEW, G_EX_COMPONENT_AUTO,
                   G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO,
                   G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_AUTO, G_EX_ORDER_AUTO, G_EX_EDIT_NONE, G_EX_ASPECT_AUTO,
                   G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    return gfx;
}

// The identity model matrix the boosters are drawn with, loaded again so what follows has a transform of its own
// (G_MTX_PUSH for no push, gEXMatrixFloat's flags being gSPMatrix's as F3DEX2 sends them).
static Gfx* write_identity(Gfx* gfx) {
    gEXMatrixFloat(gfx++, OS_K0_TO_PHYSICAL(&sIdentity), G_MTX_LOAD | G_MTX_MODELVIEW | G_MTX_PUSH);
    return gfx;
}

static void update_racer_steps(void) {
    Racer* racer;

    for (racer = sLastRacer; (racer >= gRacers) && (racer < &gRacers[RACER_COUNT]); racer--) {
        Vec3f* last = &sLastPositions[racer->id];
        f32 x = racer->modelPos.x - last->x;
        f32 y = racer->modelPos.y - last->y;
        f32 z = racer->modelPos.z - last->z;

        sRacerMoved[racer->id] = (SQ(x) + SQ(y) + SQ(z)) < SQ(RACER_MAX_STEP);
        *last = racer->modelPos;
    }
}

static Gfx* write_unseen_matrix(Gfx* gfx, u32 id, MtxF* matrix) {
    gfx = write_model_group(gfx, id);
    gEXMatrixFloat(gfx++, OS_K0_TO_PHYSICAL(matrix), G_MTX_LOAD | G_MTX_MODELVIEW | G_MTX_PUSH);
    gSPVertex(gfx++, OS_K0_TO_PHYSICAL(&sUnseenVertex), 1, 0);
    return gfx;
}

// The racers a view leaves out, each matrix made as Racer_Draw makes it (the shadow's but for its wobble in a side
// attack) and loaded for one vertex: RT64 keeps a matrix only when a vertex uses it. machines and shadows have a bit
// for each racer the view drew.
static Gfx* write_unseen(Gfx* gfx, u32 machines, u32 shadows) {
    Racer* racer;

    for (racer = sLastRacer; (racer >= gRacers) && (racer < &gRacers[RACER_COUNT]); racer--) {
        MtxF* matrices = sUnseenMatrices[D_800DCCFC & 1][racer->id];

        if (!(racer->stateFlags & RACER_STATE_ACTIVE)) {
            continue;
        }

        if ((machines & (1u << racer->id)) == 0) {
            Matrix_ScaleFrom3DMatrix(NULL, &matrices[0], D_800CE748, D_800CE74C, D_800CE750, &racer->modelBasis,
                                     &racer->modelPos);
            gfx = write_unseen_matrix(gfx, FZX_ID(KIND_MACHINE, racer->id), &matrices[0]);
        }

        // -54321: over no track, with no shadow.
        if (((shadows & (1u << racer->id)) == 0) && (racer->shadowPos.y != -54321.0f)) {
            Matrix_SetLockedLookAtFromVectors(NULL, &matrices[1], racer->shadowColorStrength * D_800CE748, 0.1f,
                                              racer->shadowColorStrength * D_800CE750, &racer->modelBasis.x,
                                              &racer->upFromGround, &racer->shadowPos);
            gfx = write_unseen_matrix(gfx, FZX_ID(KIND_SHADOW, racer->id), &matrices[1]);
        }
    }

    return write_model_group(gfx, G_EX_ID_AUTO);
}

// The ids of the racers whose boosters Racer_Draw draws, in the order it draws them.
static s32 booster_racers(s32* ids) {
    Racer* racer;
    s32 count = 0;

    for (racer = sLastRacer; (racer >= gRacers) && (count < RACER_COUNT); racer--) {
        if ((racer->unk_2B3 == 0) || (racer->stateFlags & (RACER_STATE_CRASHED | RACER_STATE_SPINNING_OUT))) {
            continue;
        }

        ids[count++] = racer->id;
    }

    return count;
}

static bool is_effects_vertex(u32 address) {
    u32 start = (u32) gGfxPool->effectsVtxBuffer;

    return (address >= start) && (address < start + sizeof(gGfxPool->effectsVtxBuffer));
}

// A camera's projection and view, in that order, which is the matrix the game loads: gEXMatrixFloat's flags go to RT64
// as gSPMatrix's do in F3DEX2, the push flag inverted, which a projection doesn't use.
static Gfx* write_camera(Gfx* gfx, Camera* camera, s32 index) {
    MtxF* matrices = sCameraMatrices[D_800DCCFC & 1][index];

    matrices[0] = camera->projectionMtx;
    matrices[1] = camera->viewMtx;
    gEXMatrixFloat(gfx++, OS_K0_TO_PHYSICAL(&matrices[0]), G_MTX_LOAD | G_MTX_PROJECTION);
    gEXMatrixFloat(gfx++, OS_K0_TO_PHYSICAL(&matrices[1]), G_MTX_MUL | G_MTX_PROJECTION);
    return gfx;
}

// Whether the list loads a tiled transition's camera here, its projection and then its view: the options menu loads the
// first of the two alone, and the records some of the tiles' matrices.
static bool is_tile_camera(Gfx* gfx, Gfx* end) {
    return (gfx->words.w1 == POOL_ADDRESS(unk_2B248)) && (gfx + 1 < end) &&
           ((gfx[1].words.w0 >> 24) == (u8) G_MTX) && (gfx[1].words.w1 == POOL_ADDRESS(unk_2B288));
}

static void tag_list(Gfx* start, Gfx* end) {
    Gfx(*lists)[TAG_LIST_LENGTH] = sTagLists[D_800DCCFC & 1];
    s32 count = 0;
    bool modelTagged = false;
    bool projectionTagged = false;
    s32 boosterIds[RACER_COUNT];
    s32 boosterCount = booster_racers(boosterIds);
    s32 boosterIndex = 0;
    s32 boosterView = -1;
    bool inBoosters = false;
    bool inTiles = false;
    u32 seenMachines = 0;
    u32 seenShadows = 0;
    Gfx* gfx;

    update_racer_steps();

    for (gfx = start; (gfx < end) && (count < TAG_LIST_COUNT); gfx++) {
        u32 w0 = gfx->words.w0;
        u32 address = gfx->words.w1;
        u8 op = w0 >> 24;
        Camera* camera = NULL;
        s32 cameraIndex = -1;
        bool projection;
        u32 id;
        Gfx* list;
        Gfx* cmd;

        if (op == (u8) G_DL) {
            if (address == (u32) aSetupBoosterDL) {
                inBoosters = true;
                boosterIndex = 0;
                boosterView++;

                // The view's machines are all drawn by here.
                if (boosterView < CAMERA_COUNT) {
                    list = sUnseenLists[D_800DCCFC & 1][boosterView];
                    cmd = write_unseen(list, seenMachines, seenShadows);
                    *cmd++ = *gfx;
                    gSPEndDisplayList(cmd++);
                    gSPDisplayList(gfx, OS_K0_TO_PHYSICAL(list));
                    modelTagged = false;
                }

                seenMachines = 0;
                seenShadows = 0;
                continue;
            }

            // The list the boosters' stretch ends on, called (not branched to) under a booster's or a racer's group.
            if (!inBoosters || !modelTagged || (((w0 >> 16) & 0xFF) != G_DL_PUSH)) {
                inBoosters = false;
                continue;
            }

            inBoosters = false;
            modelTagged = false;
            list = lists[count++];
            cmd = write_model_group(list, G_EX_ID_AUTO);
            cmd = write_identity(cmd);
            *cmd++ = *gfx;
            gSPEndDisplayList(cmd++);
            gSPDisplayList(gfx, OS_K0_TO_PHYSICAL(list));
            continue;
        }

        if (op == (u8) G_VTX) {
            if (!inBoosters || !is_effects_vertex(address)) {
                continue;
            }

            id = (boosterIndex < boosterCount) ? FZX_VIEW_ID(KIND_BOOSTER, boosterView, boosterIds[boosterIndex]) : 0;
            boosterIndex++;
            if ((id == 0) && !modelTagged) {
                continue;
            }

            modelTagged = (id != 0);
            list = lists[count++];
            cmd = (id != 0) ? write_booster_group(list, id) : write_model_group(list, G_EX_ID_AUTO);
            cmd = write_identity(cmd);
            *cmd++ = *gfx;
            gSPEndDisplayList(cmd++);
            gSPDisplayList(gfx, OS_K0_TO_PHYSICAL(list));
            continue;
        }

        if (op != (u8) G_MTX) {
            continue;
        }

        inBoosters = false;

        projection = (((w0 & 0xFF) ^ G_MTX_PUSH) & G_MTX_PROJECTION) != 0;
        if (projection) {
            if ((((w0 & 0xFF) ^ G_MTX_PUSH) & G_MTX_LOAD) != 0) {
                cameraIndex = pool_index(address, POOL_ADDRESS(unk_20208), CAMERA_COUNT);
            }

            // The view of a tiled transition's camera, multiplied into the projection that was just given its id.
            if (inTiles && (address == POOL_ADDRESS(unk_2B288))) {
                continue;
            }

            inTiles = is_tile_camera(gfx, end);
            camera = (cameraIndex >= 0) ? camera_by_id(cameraIndex) : NULL;
            id = (camera != NULL) ? FZX_ID(KIND_CAMERA, cameraIndex) : (inTiles ? FZX_ID(KIND_TILE_CAMERA, 0) : 0);
            if ((id == 0) && !projectionTagged) {
                continue;
            }

            projectionTagged = (id != 0);
        } else {
            id = racer_matrix_id(address);
            if ((id & ~0xFFu) == FZX_ID(KIND_MACHINE, 0)) {
                seenMachines |= 1u << (id & 0xFF);
            } else if ((id & ~0xFFu) == FZX_ID(KIND_SHADOW, 0)) {
                seenShadows |= 1u << (id & 0xFF);
            } else if (inTiles) {
                s32 tile = pool_index(address, POOL_ADDRESS(unk_2B2C8), TILE_COUNT);

                id = (tile >= 0) ? FZX_ID(KIND_TILE, tile) : 0;
            }

            if ((id == 0) && !modelTagged) {
                continue;
            }

            modelTagged = (id != 0);
        }

        list = lists[count++];
        cmd = list;
        if (projection) {
            cmd = write_projection_group(cmd, (id != 0) ? id : G_EX_ID_AUTO);
        } else {
            cmd = write_model_group(cmd, (id != 0) ? id : G_EX_ID_AUTO);
        }

        if (camera != NULL) {
            cmd = write_camera(cmd, camera, cameraIndex);
        } else {
            *cmd++ = *gfx;
        }

        gSPEndDisplayList(cmd++);
        gSPDisplayList(gfx, OS_K0_TO_PHYSICAL(list));
    }
}

#ifdef EXPANSION_KIT
// The Kit's (ek/interpolation.c): the course editor's vertices in segment 6, its message over the editor
// (func_xk1_8002ED64) and over any screen while the disk is busy (func_xk1_8002F9DC), and its depth buffer.
#include "ek/depth_buffer.h"

extern unk_80128C94* D_80128C90;
extern bool gInCourseEditor;
#endif

// src/sys/sys_gfx.c's, with RT64's extended commands enabled first: every frame's list starts here.
RECOMP_PATCH void Gfx_LoadSegments(void) {
#ifdef EXPANSION_KIT
    Segment_SetPhysicalAddress(6, (uintptr_t) &D_80128C90[D_800DCCFC]);
#endif
    gEXEnable(gMasterDisp++);
    sListStart = gMasterDisp;
    gMasterDisp = Segment_SetTableAddresses(gMasterDisp);
}

// src/sys/sys_gfx.c's, then the frame's depth cleared whole (depth_clear.c) and its list tagged.
RECOMP_PATCH void Gfx_FullSync(void) {
#ifdef EXPANSION_KIT
    if (gInCourseEditor) {
        gMasterDisp = func_xk1_8002ED64(gMasterDisp);
    }
    gMasterDisp = func_xk1_8002F9DC(gMasterDisp);
#endif
    gDPFullSync(gMasterDisp++);
    gSPEndDisplayList(gMasterDisp++);

    if ((sListStart >= gGfxPool->gfxBuffer) && (sListStart < gMasterDisp)) {
#ifdef EXPANSION_KIT
        DepthBuffer_Move(sListStart, gMasterDisp);
#else
        DepthClear_WholeInFrame(sListStart, gMasterDisp);
#endif
        tag_list(sListStart, gMasterDisp);
    }

    sListStart = NULL;
}
