// The Expansion Kit's twins of the USA game's reads of its cartridge (../rom_reads.c, which says why they are patched):
// the disk has its own copy of each function and of the data they use, the same source built with the Kit's defines
// (../Makefile), whose names start with ek_ here (tools/gen_syms.py).
#define Racer_InitMachineStats ek_Racer_InitMachineStats
#define Machine_DrawBlueFalconLod1 ek_Machine_DrawBlueFalconLod1
#define func_i6_8011DBD0 ek_func_i6_8011DBD0
#define func_i2_801039BC ek_func_i2_801039BC
#define func_80089654 ek_func_80089654
#define gMachines ek_gMachines
#define D_800CF15C ek_D_800CF15C
#define D_800CF174 ek_D_800CF174
#define D_800CF188 ek_D_800CF188
#define D_800CF19C ek_D_800CF19C
#define D_800CE784 ek_D_800CE784
#define D_800DCAB0 ek_D_800DCAB0
#define gGreyscaleMachinePart ek_gGreyscaleMachinePart
#define gBodyHealthValues ek_gBodyHealthValues

#include "../rom_reads.c"
