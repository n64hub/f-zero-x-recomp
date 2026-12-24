# The web page

The game plays in a browser: built with Emscripten on N64Recomp-browser's `frontend/` into `FZeroXRecompiled.html`
(the launcher, the recomp's menus, SDL2's audio and keyboard, the ROM from Load ROM, and the saves kept in IndexedDB;
`lib/N64Recomp-browser/frontend/CMakeLists.txt`'s header says what each part does), drawn through WebGPU. The page is
built from your ROM like the desktop program, so it is never built in CI and never published with the game in it.

What is the game's own stays here: the `EMSCRIPTEN` branches of `CMakeLists.txt` that make the game a page,
`tools/build_web.sh`, the prebuilt shader list (`src/rt64_shaders.txt`, recorded by `tools/shader_plan.json` and, for
the Expansion Kit, `tools/shader_plan_ek.json`; the list's header says how to record it again) and the play plans
(`tools/play_plan*.json`).
The rest is N64Recomp-browser's: `docs/porting.md` (WebGPU and the shaders, prebuilt shader lists, Emscripten),
`docs/playing.md` (playing and measuring a page), `docs/forks.md` and `docs/findings.md`.

## Build it

On Linux with Docker, with the ROM at `roms/fzerox.us.z64`:

```bash
tools/build_web.sh                  # [cpus] [cmake arguments]
```

It builds `build/web/FZeroXRecompiled.html` with its `.js`, `.wasm` (about 12 MB) and `.data` (about 9 MB: the
recomp's fonts and menus, nothing of the game) in `tools/docker/Dockerfile.web`, the image every N64Recomp-browser page
is built in, with ccache in `build/ccache-web`, so a rebuild after a patch takes a minute or two. The script's header
says each step. Two things differ from the desktop build:

- The patches library (`patches/`, built for MIPS) is recompiled by the native N64Recomp that `tools/recompile.sh`
  builds, not the runtime's, which Emscripten would build for the browser.
- RT64 builds its pipelines from `src/rt64_shaders.txt` (`RT64_PREBUILT_SHADER_LIST`), in sections: the boot's before
  the game starts, and a course's the first time the course draws.

Serve `build/web` over HTTP from localhost (any static server; the page brings its own `coi_serviceworker.js` for the
headers threads need) and open `FZeroXRecompiled.html` in Chrome or Firefox with WebGPU, then Load ROM.

## The Expansion Kit

With the 64DD Expansion Kit's disk in English at `roms/fzerox-expansion.us.ndd` as well, the same command builds a page
that has the Kit too: the launcher then has Load Disk and Start Expansion Kit under the game's own two buttons. The
disk itself isn't in the page: a player gives it theirs, as they do the ROM, and the Kit wants both. A page built
without the disk is the cartridge's alone and has neither button.

The page keeps all of it in IndexedDB, in the folder the ROM and the SRAM's save are in: the disk as it was given, never
written to, and the Kit's saved courses and machines, a copy of the disk's writable area (13.8 MB,
`docs/architecture.md`, The disk's writable area). So a page loaded again asks for neither file and has every course
saved before.

## The plans

A plan reaches a race the way a player does, by the keyboard's defaults (Enter is Start, Space A, WASD the stick):
Start at the title, then A through GP Race, machine select and the machine's settings. Two writes to RDRAM stand in
for what a script can't do well. The course is written at machine select (`gCourseIndex`, 0x800F8514), where the race
reads it as it starts, so a plan reaches any of the 24 courses without the cup and course menus. And once the race
starts, player 1's machine gets the computer's flag (`RACER_STATE_CPU_CONTROLLED` in `gRacers[0].stateFlags`,
0x802C4924), so it drives itself as the other 29 do and every play goes as far, whatever the browser. The plans' waits
and holds are on `gGameFrameCount` (0x800CCFE0), 60 a second, and `gGameMode` (0x800DCE44) says which screen is up.

`tools/play_plan.json` (about 2 minutes) boots, shoots the title and the main menu, machine select and its settings,
then plays a minute of the game's time on Mute City. `tools/play_plan_extended.json` (about 4 minutes) goes on from
the pause menu's Quit to the main menu and a minute on Rainbow Road. Play them with N64Recomp-browser's
`tools/play_page.mjs` (its `docs/playing.md`).

The Kit has two of its own, for a page built with it. `tools/play_plan_ek.json` (about 5 minutes) gives the page the ROM
and the disk, starts the Kit, draws a course of nine points in the course editor, saves it, puts it in the Edit Cup and
races it for a minute of the game's time. `tools/play_plan_ek_save.json` saves a course, loads the page again and opens
the course from the disk's save, giving neither file a second time. The disk is `play_page.mjs`'s `--file`, for the
plans' `file` step, which N64Recomp-browser's tools have in versions after the one in `lib/`. The Kit's variables are
the same game's at other addresses: `tools/shader_plan_ek.json`'s header has the ones the plans use. They press the
editor's menus where a window of 16:9 or wider has them, so play them in one.

## The shader list

`src/rt64_shaders.txt` holds 205 shaders. The cartridge's are 93: 49 for the boot (the launcher, the title, the main menu
and the other menus), then a section a course, the 24 of the Jack, Queen, King and Joker cups, 28-40 a section, most of
them in every section.
It was recorded in headless Chrome at 1256x645 by `tools/record_shaders.sh`, a page load a section, about 30 minutes in
all; its header says what each section played and what it leaves out. Its last section, "menus", is a boot section,
so what machine select, the options, records, course select and the credits draw lands with the boot's. Twelve of the
boot's were added by hand from plays: two a menu's fade drew, one the attract demo's two-player race missed, four a VS
race of four players misses, four a GP race's end misses, and one a race at Mute City drew in Chrome.

The Expansion Kit's sections come after those: its menus, the course editor, the machine creator, a race on a drawn
course, and a section a course the twelve of the two DD cups, 22-71 a section. `tools/record_shaders.sh --kit` records
them into the list as it is, about 35 minutes. None of them is a boot section, so the cartridge's game never waits for
them; a page built without the Kit has them in its list too, and Chrome builds them behind its launcher with the rest.
The menus and the editor draw a shader or two more in one run than in another: record `expansion-kit`, `course-editor`
and `edit-cup` twice (`--only`, which adds to a section what it lacks). The machine creator draws nearly all of its
shaders with another alpha dither, so they are variants of its own; the menus and a race after it draw the usual ones.
Across a picture wider than 4:3 its background's tiles are stretched rectangles, which take other shaders than the 4:3
ones: its section holds both, so leave the ones a wide recording doesn't draw.

## How it plays

The regular plan on a desktop GPU at 1256x645, from the page as the port first built it: in Chrome, uncapped, 357.8
presents a second, held by the uncapped rate (360), no frame gap over 50 ms, no sound short; in Firefox with its default
prefs, 239.9, the display's rate, one gap of 114 ms. Neither missed a shader or had a WebGPU error or exception. Chrome
builds the whole list behind the launcher; Firefox builds each section as it is reached and waits 2.2 s for Mute City's
as the race starts. The game itself runs a one-player race at 60 frames a second, as on a console, and RT64 interpolates
the rest.

The Kit's plan, at the same size on a display of 120 Hz, holds the game's 60 frames a second through the race on the
course it drew, in both browsers, with no shader missed and no WebGPU error or exception. Chrome presents 119.8 times a
second, its longest frame gap 117 ms, and waits for no shader: the whole list is built 7-8 s after the page starts to
build it, before a player has given the two files. Firefox waits 5.2 s for the boot's, 2.3 s for the course editor's and
1.1 s for the race's. Uncapped at 3840x2160 on a desktop GPU, a DD cup's race presents 343.3 times a second and one at
Mute City 347.3, both held by the uncapped rate (360).
