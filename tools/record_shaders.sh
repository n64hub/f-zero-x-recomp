#!/usr/bin/env bash
# Records src/rt64_shaders.txt, the shaders the page builds before the game and as each course starts, by code rather
# than by playing: N64Recomp-browser's tools/record_shaders.mjs serves the page built in <build dir> (tools/build_web.sh's
# build/web), drives it in headless Chrome through tools/shader_plan.json, a page load a section, and writes the list.
# With --kit it records the Expansion Kit's sections instead (tools/shader_plan_ek.json, given the Kit's disk) into the
# list as it is, so the game's own come first; the page has to be built with the Kit (docs/web.md).
# Needs node 22 or later and Chrome. Then build the page again, so that it prebuilds the new list.
#
#   bash tools/record_shaders.sh [--kit <disk.ndd>] <build dir> <ROM> [--profile <dir>] [--port <n>] [--only <section>,...]
#
# The Kit's plan gives the page its disk with a "file" step, which N64Recomp-browser's tools have in versions after the
# one in lib/: N64RECOMP_BROWSER names a checkout to take the tools from in its place.
set -euo pipefail
kit=
[ "${1:-}" != --kit ] || { kit="${2:-}"; shift 2 || true; }
[ $# -ge 2 ] || { sed -n '9p' "$0"; exit 1; }
cd "$(dirname "$0")/.."
build="$1" rom="$2"
shift 2
plan=tools/shader_plan.json
[ -z "$kit" ] || { plan=tools/shader_plan_ek.json; set -- --add --file "$kit" "$@"; }
exec node "${N64RECOMP_BROWSER:-lib/N64Recomp-browser}/tools/record_shaders.mjs" "$plan" "$build" "$rom" src/rt64_shaders.txt "$@"
