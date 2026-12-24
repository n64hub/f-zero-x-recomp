#!/usr/bin/env bash
# Generates RecompiledFuncs/ from roms/fzerox.us.z64: the game's code from the symbols in syms/ with N64Recomp
# (us.toml), and the audio microcode with RSPRecomp (aspMain.us.toml, RecompiledFuncs/aspMain_rsp.cpp). It is wiped and
# written again, and the game's CMake configure needs it; a file that comes out the same as before keeps its old time,
# so a build recompiles only the ones that changed. N64Recomp and RSPRecomp are the ones the runtime pins, built by
# tools/build_n64recomp.sh, which takes the arguments.
#
# With the 64DD Expansion Kit's disk in roms/ too (README, Building), the Kit's code is recompiled in the same run,
# into the same RecompiledFuncs/: tools/stage_kit.py stages in build/ek/ the image it reads (the USA ROM with the Kit's
# code at 0x10000000), the two games' symbols and the config (us.toml with ek.toml's additions). Without it the run
# is us.toml's alone. The Kit's audio microcode is its own too (aspMain.ek.toml).
#
# Usage: tools/recompile.sh [cmake arguments, e.g. -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl]
set -euo pipefail
cd "$(dirname "$0")/.."
bash tools/build_n64recomp.sh "$@"
config=us.toml
if [[ -f roms/fzerox-expansion.us.ndd ]]; then
    if command -v py > /dev/null; then python=(py -3); else python=(python3); fi
    config="$("${python[@]}" tools/stage_kit.py)"
fi
old="$(mktemp -d)"
trap 'rm -rf "$old"' EXIT
mkdir -p RecompiledFuncs
mv RecompiledFuncs "$old/"
mkdir RecompiledFuncs
build/n64recomp/N64Recomp "$config" > recomp.log 2>&1 || { tail -20 recomp.log; exit 1; }
build/n64recomp/RSPRecomp aspMain.us.toml >> recomp.log 2>&1 || { tail -20 recomp.log; exit 1; }
if [[ $config != us.toml ]]; then
    build/n64recomp/RSPRecomp aspMain.ek.toml >> recomp.log 2>&1 || { tail -20 recomp.log; exit 1; }
fi
for f in RecompiledFuncs/*; do
    prev="$old/$f"
    if cmp -s "$f" "$prev"; then touch -r "$prev" "$f"; fi
done
