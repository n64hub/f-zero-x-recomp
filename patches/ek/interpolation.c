// The Expansion Kit's twin of ../interpolation.c, which says what it does: the same source over the Kit's own copies of
// the functions and data it uses, whose names start with ek_ here (tools/gen_syms.py).
#define Gfx_LoadSegments ek_Gfx_LoadSegments
#define Gfx_FullSync ek_Gfx_FullSync
#define Segment_SetPhysicalAddress ek_Segment_SetPhysicalAddress
#define Segment_SetTableAddresses ek_Segment_SetTableAddresses
#define func_xk1_8002ED64 ek_func_xk1_8002ED64
#define func_xk1_8002F9DC ek_func_xk1_8002F9DC
#define gInCourseEditor ek_gInCourseEditor
#define D_80128C90 ek_D_80128C90
#define gGfxPool ek_gGfxPool
#define gMasterDisp ek_gMasterDisp
#define D_800DCCFC ek_D_800DCCFC
#define gRacers ek_gRacers
#define sLastRacer ek_sLastRacer
#define gCameras ek_gCameras

#include "../interpolation.c"
