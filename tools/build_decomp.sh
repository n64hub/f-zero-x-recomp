#!/usr/bin/env bash
# Builds the decomp (lib/fzerox's commit) from your ROMs and brings its ELFs back for tools/gen_syms.sh: the USA game's,
# and the 64DD Expansion Kit's when the Japanese disk and cartridge are in roms/. It runs in
# tools/docker/Dockerfile.decomp's image with Docker, here or on a Linux host over ssh (BUILD_HOST). Never in CI: the
# build needs the ROMs.
#
# `make init` extracts the ROM's code and assets (splat and Torch), builds with IDO 7.1, and checks the result against
# fzerox.us.rev0.md5. KEEP_MDEBUG=1 keeps each object's .mdebug, and the ELF is linked again with it (the linker script
# discards it), for the static functions' symbols IDO leaves out of the symbol table (tools/gen_syms.py); the code is
# the same bytes.
#
# The Kit is the decomp's EXPANSION_KIT=1 build (jp/ek), in the same checkout: `make setup` reads the disk's code and
# data blocks into one flat image (tools/extract_baserom.py, baserom.jp.ek.z64dd), which is what splat splits, and the
# Japanese cartridge (rev0) gives the header. Its result is checked against fzerox-expansion.jp.ek.md5 the same way.
#
# The decomp's Kit is the Japanese disk, so that disk and its cartridge are needed here, for the symbols, though the
# program recompiled is the English disk's: tools/gen_syms.py carries the symbols over to it.
#
# Into build/decomp/: fzerox.us.rev0.mdebug.elf, and for the Kit fzerox-expansion.jp.ek.mdebug.elf and the flat image
# it was built from. Nothing from it is committed but what tools/gen_syms.sh writes from it.
#
# Usage: [BUILD_HOST=<ssh host>] [DECOMP_DIR=<folder under ~, default fzerox-decomp>] tools/build_decomp.sh
#        [<USA .z64, default roms/fzerox.us.z64> [<Japanese .z64, default roms/fzerox.jp.z64>
#        <the Kit's .ndd, default roms/fzerox-expansion.jp.ndd>]]
set -euo pipefail
cd "$(dirname "$0")/.."
rom="${1:-roms/fzerox.us.z64}"
jp_rom="${2:-roms/fzerox.jp.z64}"
disk="${3:-roms/fzerox-expansion.jp.ndd}"
[[ "$(sha1sum "$rom" | cut -d' ' -f1)" == 5f658e88ffa9de23cba6986a8fd3d3a90d7b4340 ]] ||
    { echo "$rom isn't F-Zero X (USA) as a .z64" >&2; exit 1; }
kit=
if [[ -f "$jp_rom" && -f "$disk" ]]; then
    kit=1
    # yamls/jp/rev0/header.yaml's.
    [[ "$(sha1sum "$jp_rom" | cut -d' ' -f1)" == a418b0151521b76691fa03f8658c8b567c69498b ]] ||
        { echo "$jp_rom isn't F-Zero X (Japan, rev0) as a .z64" >&2; exit 1; }
fi
commit="$(git ls-tree HEAD lib/fzerox | awk '{print $3}')"
image="fzerox-decomp:$(git hash-object tools/docker/Dockerfile.decomp | cut -c1-12)"
work="${DECOMP_DIR:-fzerox-decomp}/${commit:0:12}"

if [[ -n "${BUILD_HOST:-}" ]]; then
    run() { ssh "$BUILD_HOST" "cd && $1"; }
    put() { scp -q "$1" "$BUILD_HOST:$2"; }
    get() { scp -q "$BUILD_HOST:$1" "$2"; }
else
    run() { (cd ~ && bash -c "$1"); }
    put() { cp "$1" ~/"$2"; }
    get() { cp ~/"$1" "$2"; }
fi

run "mkdir -p $work.docker"
put tools/docker/Dockerfile.decomp "$work.docker/Dockerfile"
put lib/fzerox/tools/requirements-python.txt "$work.docker/requirements-python.txt"
run "docker image inspect $image > /dev/null 2>&1 || docker build -q -t $image $work.docker > /dev/null"
run "[ -d $work/.git ] || git clone -q https://github.com/inspectredc/fzerox $work
     git -C $work checkout -q $commit && git -C $work submodule update -q --init --recursive"
put "$rom" "$work/baserom.us.rev0.z64"
if [[ -n "$kit" ]]; then
    put "$jp_rom" "$work/baserom.jp.rev0.z64"
    put "$disk" "$work/baserom.jp.ek.ndd"
fi

# One build in the container: make's arguments, its build/ folder (version/revision), the target's name and its
# extension, and the commands before `make init`. The relink takes the link command from `make -n` and gives it the
# linker script with an .mdebug section; the two ELFs' code is then compared.
build() {
    local args="$1" dir="$2" target="$3" ext="$4" before="$5"
    local b="build/$dir" name="$target.${dir/\//.}"
    echo "the decomp: $name"
    run "docker run --rm --name fzerox-decomp-${commit:0:12} -u \$(id -u):\$(id -g) -e HOME=/tmp -v \$HOME/$work:/fz -w /fz $image bash -c '
        set -e
        make toolchain > toolchain.log 2>&1 || { tail -30 toolchain.log; exit 1; }
        $before
        make init $args KEEP_MDEBUG=1 > build.$name.log 2>&1 || { tail -30 build.$name.log; exit 1; }
        grep -q \"$name.$ext.*OK\" build.$name.log || { echo \"$name: the build does not match its .md5\"; tail -5 build.$name.log; exit 1; }
        echo \"$name: the build matches its .md5\"
        sed \"/\/DISCARD\/ :/i\    .mdebug 0 : { *(.mdebug) }\" linker_scripts/$dir/$target.ld > $b/$target.mdebug.ld
        cmd=\$(make -n $args -W linker_scripts/$dir/$target.ld $b/$name.elf KEEP_MDEBUG=1 | sed -n \"/^mips-linux-gnu-ld /,/-o /p\" | tr -d \"\134\012\")
        cmd=\${cmd/-T linker_scripts\/${dir/\//\\/}\/$target.ld/-T $b/$target.mdebug.ld}
        cmd=\${cmd/-Map ${b//\//\\/}\/$name.map/-Map $b/$name.mdebug.elf.map}
        cmd=\${cmd/-o ${b//\//\\/}\/$name.elf/-o $b/$name.mdebug.elf}
        eval \"\$cmd\"
        mips-linux-gnu-objcopy -O binary $b/$name.elf a.bin
        mips-linux-gnu-objcopy -O binary -R .mdebug $b/$name.mdebug.elf b.bin
        cmp -s a.bin b.bin || { echo \"$name: the relinked ELF differs\"; exit 1; }
        rm a.bin b.bin'"
}

build "" us/rev0 fzerox z64 ""
mkdir -p build/decomp
get "$work/build/us/rev0/fzerox.us.rev0.mdebug.elf" build/decomp/
if [[ -n "$kit" ]]; then
    # yamls/jp/ek/header.yaml's sha1 is the flat image's.
    build EXPANSION_KIT=1 jp/ek fzerox-expansion z64dd "make setup EXPANSION_KIT=1 > setup.log 2>&1 || { tail -30 setup.log; exit 1; }
        echo \"03209263d2ee7d621353431f3f8512ab8c1c0150  baserom.jp.ek.z64dd\" | sha1sum -c --quiet - || { echo \"the disk is not the Expansion Kit (Japan)\"; exit 1; }"
    get "$work/build/jp/ek/fzerox-expansion.jp.ek.mdebug.elf" build/decomp/
    get "$work/baserom.jp.ek.z64dd" build/decomp/
fi
echo "build/decomp/: the decomp's ELFs at ${commit:0:12}, matching the ROMs; next, tools/gen_syms.sh"
