// Widescreen's racers: which of them a race's view draws. Racer_Draw leaves out a racer whose middle is past the edge
// of the game's 4:3 view, so its machine, shadow and boosters come and go inside a wider picture. (It tests from a
// camera 100 units behind the view's, so near the camera a little more than the view is drawn, and the farther off a
// rival, the less.) us.toml's hooks call fzx_racer_view_x between Racer_Draw's reckoning of a racer's x across the
// view, -1 at 4:3's left edge to 1 at its right, and its test of it, once for the racers and once for the time trial's
// ghosts, and it scales that x to the picture's width: -1 and 1 are then the picture's edges.
//
// Three or four players' views aren't widened, so there the game's test stays, as it does in a 4:3 picture.
//
// The Expansion Kit's Racer_Draw is hooked to fzx_ek_racer_view_x (ek.toml), which reads the Kit's own number of
// players.

#include "recomp.h"

float fzx_get_aspect_ratio(float original);

namespace {
    constexpr gpr num_players = (gpr)(int32_t)0x800CD000;    // gNumPlayers
    constexpr gpr ek_num_players = (gpr)(int32_t)0x8076C7C8; // ek_gNumPlayers
    constexpr float original_aspect = 4.0f / 3.0f;
}

static void racer_view_x(fpr* x, int32_t players) {
    if (players <= 2) {
        x->fl *= original_aspect / fzx_get_aspect_ratio(original_aspect);
    }
}

extern "C" void fzx_racer_view_x(uint8_t* rdram, fpr* x) {
    racer_view_x(x, MEM_W(0, num_players));
}

extern "C" void fzx_ek_racer_view_x(uint8_t* rdram, fpr* x) {
    racer_view_x(x, MEM_W(0, ek_num_players));
}
