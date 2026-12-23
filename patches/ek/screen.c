// The Expansion Kit's twin of ../screen.c, which says what it does: the same source over the Kit's own segment table.
// widescreen.c here calls it, so its functions have names of their own.
#define Screen_GetFill ek_Screen_GetFill
#define Screen_Fill ek_Screen_Fill
#define gSegments ek_gSegments

#include "../screen.c"
