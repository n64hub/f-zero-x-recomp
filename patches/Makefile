# The patches (*.c here), compiled for MIPS against the decomp's headers (lib/fzerox) with its US build's defines (its
# Makefile's BUILD_DEFINES) and linked into patches.elf, which N64Recomp recompiles with patches.toml
# (CMakeLists.txt's PatchesLib). CC is a clang with a MIPS backend and LD ld.lld.
#
# With KIT=1 the 64DD Expansion Kit's (ek/*.c) are linked in too, compiled with the defines of the decomp's build of the
# disk (its Makefile's, for jp/ek; the disk in English is that one edited).
TARGET = patches.elf

CC      ?= clang
LD      ?= ld.lld

CFLAGS   := -target mips -mips2 -mabi=32 -O2 -G0 -mno-abicalls -mno-odd-spreg -mno-check-zero-division \
			-fomit-frame-pointer -ffast-math -fno-unsafe-math-optimizations -fno-builtin-memset \
			-Wall -Wextra -Wno-incompatible-library-redeclaration -Wno-unused-parameter -Wno-unknown-pragmas \
			-Wno-unused-variable -Wno-unused-but-set-variable -Wno-missing-braces -Wno-unsupported-floating-point-opt
CPPFLAGS := -nostdinc -D_LANGUAGE_C -DLANGUAGE_C -DMIPS -D_MIPS_SZLONG=32 -DF3DEX_GBI_2 -DNDEBUG -DNON_MATCHING \
			-DAVOID_UB -DOS_TV_TYPE=OS_TV_TYPE_NTSC \
			-I ../lib/fzerox/include -I ../lib/fzerox/include/libc -I ../lib/fzerox/src -I ../lib/fzerox \
			-I ../lib/rt64/include
USA_DEFINES := -DVERSION_US=1 -DBUILD_REVISION=REVISION_B -DLANGUAGE=LANGUAGE_ENG -DBUILD_VERSION=VERSION_I
KIT_DEFINES := -DVERSION_JP=1 -DBUILD_REVISION=REVISION_D -DLANGUAGE=LANGUAGE_JPN -DBUILD_VERSION=VERSION_J \
			-DEXPANSION_KIT -I .
LDFLAGS  := -nostdlib -T patches.ld -T syms.ld -Map patches.map --unresolved-symbols=ignore-all --emit-relocs

USA_OBJS := $(patsubst %.c,%.o,$(wildcard *.c))
KIT_OBJS := $(patsubst %.c,%.o,$(wildcard ek/*.c))
C_OBJS   := $(USA_OBJS) $(if $(filter 1,$(KIT)),$(KIT_OBJS))
C_DEPS   := $(C_OBJS:.o=.d)

# objects.d (a name git ignores) lists what patches.elf was linked from, and is written again only when that changes, so
# that a build with the Kit after one without it, or the other way, links again.
$(TARGET): $(C_OBJS) patches.ld syms.ld objects.d
	$(LD) $(C_OBJS) $(LDFLAGS) -o $@

objects.d: FORCE
	@echo '# $(C_OBJS)' | cmp -s - $@ || echo '# $(C_OBJS)' > $@

$(USA_OBJS): DEFINES := $(USA_DEFINES)
$(KIT_OBJS): DEFINES := $(KIT_DEFINES)
$(USA_OBJS) $(KIT_OBJS): %.o : %.c
	$(CC) $(CFLAGS) $(DEFINES) $(CPPFLAGS) $< -MMD -MF $(@:.o=.d) -c -o $@

clean:
	rm -rf $(USA_OBJS) $(KIT_OBJS) $(USA_OBJS:.o=.d) $(KIT_OBJS:.o=.d) $(TARGET) objects.d

FORCE:

-include $(C_DEPS)

.PHONY: clean FORCE
