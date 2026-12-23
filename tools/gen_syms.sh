#!/usr/bin/env bash
# Writes syms/fzerox.us.syms.toml and syms/fzerox.us.datasyms.toml from the ELF tools/build_decomp.sh brought back
# (build/decomp/fzerox.us.rev0.mdebug.elf) and your ROM, and the Expansion Kit's syms/fzerox.ek.*.toml from its ELF
# and the flat image of the Japanese disk's code it was built from, when build/decomp/ has them, and the English disk
# the program is recompiled from, roms/fzerox-expansion.us.ndd: builds the pinned N64Recomp (tools/build_n64recomp.sh)
# and runs tools/gen_syms.py, which says how.
#
# Usage: tools/gen_syms.sh [cmake arguments for tools/build_n64recomp.sh]
set -euo pipefail
cd "$(dirname "$0")/.."
elf=build/decomp/fzerox.us.rev0.mdebug.elf
rom=roms/fzerox.us.z64
kit_elf=build/decomp/fzerox-expansion.jp.ek.mdebug.elf
kit_image=build/decomp/baserom.jp.ek.z64dd
kit_disk=roms/fzerox-expansion.us.ndd
[[ -f "$elf" ]] || { echo "no $elf: run tools/build_decomp.sh first" >&2; exit 1; }
[[ -f "$rom" ]] || { echo "no $rom: put your F-Zero X (USA) .z64 there" >&2; exit 1; }
bash tools/build_n64recomp.sh "$@"
if command -v py > /dev/null; then python=(py -3); else python=(python3); fi
"${python[@]}" -I tools/gen_syms.py build/n64recomp/N64Recomp us "$elf" "$rom"
if [[ -f "$kit_elf" && -f "$kit_image" && -f "$kit_disk" ]]; then
    "${python[@]}" tools/stage_kit.py --flat-image
    "${python[@]}" tools/gen_syms.py build/n64recomp/N64Recomp ek "$kit_elf" "$kit_image" \
        build/ek/fzerox-expansion.us.z64dd
else
    echo "no $kit_elf, $kit_image and $kit_disk: the Expansion Kit's symbols are left as they are"
fi
