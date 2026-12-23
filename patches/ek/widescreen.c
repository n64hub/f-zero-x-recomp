// The Expansion Kit's twin of ../widescreen.c, which says what it does: the same source over the Kit's own copies of
// the functions and data it uses, whose names start with ek_ here (tools/gen_syms.py).
#define Screen_GetFill ek_Screen_GetFill
#define Screen_Fill ek_Screen_Fill
#define Background_Update ek_Background_Update
#define Background_UpdateSkyboxVtx ek_Background_UpdateSkyboxVtx
#define Background_UpdateVenueFloorVtx ek_Background_UpdateVenueFloorVtx
#define Background_UpdateCloudVtx ek_Background_UpdateCloudVtx
#define Background_UpdateStars ek_Background_UpdateStars
#define Background_UpdateBackgroundSprites ek_Background_UpdateBackgroundSprites
#define Camera_Draw ek_Camera_Draw
#define Transition_SetBackgroundBuffer ek_Transition_SetBackgroundBuffer
#define Transition_FadeDraw ek_Transition_FadeDraw
#define Transition_Draw ek_Transition_Draw
#define TextureUtils_SetFramebuffer ek_TextureUtils_SetFramebuffer
#define TextureUtils_ConvertToGreyscale ek_TextureUtils_ConvertToGreyscale
#define Graphics_ConvertToInverseGreyscale ek_Graphics_ConvertToInverseGreyscale
#define TextureUtils_GeneratePalette ek_TextureUtils_GeneratePalette
#define func_80069698 ek_func_80069698
#define func_8006A00C ek_func_8006A00C
#define Math_Round ek_Math_Round
#define gSinTable ek_gSinTable
#define gGfxPool ek_gGfxPool
#define gCameras ek_gCameras
#define gGameMode ek_gGameMode
#define gNumPlayers ek_gNumPlayers
#define gGameModeChangeState ek_gGameModeChangeState
#define gFrameBuffers ek_gFrameBuffers
#define sBackgrounds ek_sBackgrounds
#define sBackgroundCount ek_sBackgroundCount
#define sBackgroundSpriteCount ek_sBackgroundSpriteCount
#define sSkyboxFlags ek_sSkyboxFlags
#define sCloudCount ek_sCloudCount
#define sBackgroundScale ek_sBackgroundScale
#define sGamemodeDrawFuncs ek_sGamemodeDrawFuncs
#define sTransition ek_sTransition
#define sTransitionPalettePtr ek_sTransitionPalettePtr
#define D_i2_80106DA0 ek_D_i2_80106DA0
#define D_800CCFE4 ek_D_800CCFE4
#define D_800DCCFC ek_D_800DCCFC
#define D_800DCD00 ek_D_800DCD00
#define D_800DCD04 ek_D_800DCD04
#define D_800DCD08 ek_D_800DCD08

#include "../widescreen.c"
