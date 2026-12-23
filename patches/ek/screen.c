// The Expansion Kit's twin of ../screen.c, which says what it does: the same source over the Kit's own segment table.
// widescreen.c and layout.c here call it, so its functions have names of their own.
#define Screen_GetFill ek_Screen_GetFill
#define Screen_Fill ek_Screen_Fill
#define Screen_WalkFrame ek_Screen_WalkFrame
#define Screen_Alloc ek_Screen_Alloc
#define Screen_Resolve ek_Screen_Resolve
#define Screen_Round ek_Screen_Round
#define gSegments ek_gSegments

#include "../screen.c"
