# How F-Zero X: Recompiled fits together

The facts about the game and its recompilation that the code can't say on its own. CLAUDE.md points here; a
finding that explains the game's code goes here or beside that code.

- **The code.** `main` is stored raw in the ROM (MIO0 holds only the courses' textures and models) and the runtime
  maps what lies in ROM 0x1000 plus 1 MB at start. Every other code section is an overlay the game loads through
  `Dma_LoadOverlay` (src/sys/dma.c), which `patches/overlays.c` patches to tell the runtime: `ovl_i2` (ROM 0x98080,
  VRAM 0x800FC730) and `ovl_i10` at boot, and the menus', the race's and the ending's, which share VRAM
  0x80115DF0, each time the screen changes.
- **The entry point** is the decomp's at 0x80067000; the ROM's header says 0x80267000, and the CIC-6106 boot code
  jumps 0x200000 below it.
- **Reads of the ROM by the CPU.** The game reads ROM words straight through KSEG1 (`ROM_READ`) and waits on the PI's
  status register in three functions: `Racer_InitMachineStats` (the machines' physics constants come from the boot
  code's words), `Machine_DrawBlueFalconLod1` and `func_i6_8011DBD0` (both checks of a ROM word). The runtime maps no
  cartridge, so `patches/rom_reads.c` has those three read through `recomp_rom_read` (`src/game/recomp_api.cpp`) and
  leaves out the waits.
- **No 64DD.** The game asks at boot whether one is attached (`LeoDD_CheckPresence`); `patches/leo.c` answers no, as
  a console without one does. `us.toml` stubs the 64DD's boot of a disk game, and `src/game/libultra.cpp` has the
  64DD's and the other libultra functions N64Recomp leaves out that the game's code links in.
- **The Expansion Kit's code** (the 64DD disk's) is recompiled in the same N64Recomp run as the USA
  game's, into the same `RecompiledFuncs`, when its disk is in `roms/` (`tools/recompile.sh`, `tools/stage_kit.py`).
  The disk is the one in English (ID "EFZE"), and it runs with the USA cartridge. The run reads one image, the USA ROM
  with the Kit's flat image (the decomp's `tools/extract_baserom.py`: the disk's code and data blocks one after the
  other) at 0x10000000; N64Recomp checks only that a function lies inside the image it is given, so offsets past a
  cartridge's 64 MB are fine. Its names are the decomp's with `ek_` before them (`syms/fzerox.ek.*.toml`, `tools/gen_syms.py`), but for the
  libultra functions the runtime implements, which keep theirs. The Kit's `main` runs from the Expansion Pak's 8 MB
  (entry 0x806F2800); its overlays go in the low 4 MB, and the course editor and the machine creator share their VRAM
  with others (0x800D6D90 and 0x8012B520). N64Recomp makes a call into a VRAM two sections share a lookup at run time,
  as it does the USA game's overlays'. `ek.toml` hooks the leo library's calls to the drive (The Expansion Kit's
  drive, below).
- **The disk in English, from the Japanese one's symbols.** The decomp is of the Japanese disk only (its `jp/ek` build
  matches), and the English disk is that one edited in place: the same blocks and sections at the same places, and all
  but a few functions where they were, so the decomp's symbols fit it but for those `tools/gen_syms.py` lists
  (`KIT_CHANGES`), which also checks every call and jump of the English code against them. What changed is mostly how
  text is drawn, in hand-written assembly packed into the old code's space, which N64Recomp can't always follow: some
  functions run on into another or start inside one (written as overlapping functions), and six calls add to `$ra` in
  their delay slot, to return elsewhere, three of them over data (`ek.toml` patches those into plain calls). A
  function's name is what the Japanese disk has there: `ek_LeoFault_DrawErrorMessage` draws the English disk's other
  text too.
- **The Kit's reads of the ROM.** Its own copies of the three functions above read the cartridge's boot code words
  through KSEG1 as the USA game does (`ek_Racer_InitMachineStats`, `ek_func_i6_8011DBD0`,
  `ek_Machine_DrawBlueFalconLod1`), and `patches/ek/rom_reads.c` has the same patches for them. The drive's ROM (its
  font, all the Kit reads of it) is read by DMA through the handle `osDriveRomInit` returns, and the disk's and the
  cartridge's data through the Kit's own DMA thread (`src/sys/disk/75000.c`, `osEPiStartDma`), not through KSEG1.
  The runtime has no drive ROM, and a DMA from an address below the cartridge's never answers, so `ek.toml` hooks each
  read of the font to `src/game/drive_font.cpp`, which draws the character asked for from strokes of the project's
  own, and `ek_osDriveRomInit`, which would set the PI's registers, to the runtime's.
- **The Expansion Kit's start.** On a console the cartridge finds the disk and starts it (`ovl_i11`): it leaves the
  disk two words about itself in `osAppNMIBuffer` (where its table of data positions is, `cartridge_offsets`), reads
  the disk's main block to 0x806F2800 and jumps there, and none of its own code runs again. Here the Kit is a game of
  its own to the runtime, with the USA cartridge's ROM (`src/game/expansion_kit.cpp`), and `start()` does the same from
  where the runtime's boot leaves off, then takes the cartridge's code out of the runtime's function table and puts
  the Kit's in. The USA game never sees a disk and runs as without one. The Kit's overlays come off the disk by LBA,
  so the loaders of `src/sys/disk/disk_drive_dd.c` are hooked to tell the runtime which section is where. The
  launcher has Load Disk under Load ROM, which checks the disk's ID and its code's hash and keeps a copy beside the
  stored ROM, and Start Expansion Kit once it has one; `--boot-kit` starts it with no launcher, and `--disk <path>`
  plays a disk from where it is. With an id of its own the Kit has its own SRAM save, where on a console the two games
  share the cartridge's.
- **The Expansion Kit's waits.** Three of the Kit's waits only read memory until another thread changes it
  (`func_80742790` and `func_807424CC` for the audio thread's loading, `func_80767800` for room in the disk thread's
  queue). The runtime changes threads only when one calls it, so `ek.toml` gives each a yield; without it the Kit
  stays on a black screen. It also stops its game thread from another thread and starts it again, which the runtime
  does as libultra with `ULTRAMODERN_LIBULTRA_THREAD_STOP`. Its other waits ask the drive, a message queue or the VI, and get by as they are.
- **The Expansion Kit's audio reads the disk two ways at once.** The audio thread reads some of what it loads a step
  an audio frame and waits for the rest, and on the disk both go through one buffer of a block. A read it waits for,
  between the two frames of the other kind, leaves the wrong block there, and a sound font made of it sends
  `AudioLoad_RelocateFont` out of RDRAM. It ended a start of the Kit now and then, and a disk that answers a little late,
  at random, brings it on at the second start. `patches/ek/audio_load.c` gives the read that waits a buffer of its own.
- **The Expansion Kit's drive.** The Kit's program (its leo library, `lib/fzerox` src/leo/lib) asks the drive
  through libleo's calls, and `ek.toml` hooks each at its start to `src/game/leo_dd.cpp`, which answers it at
  once from the disk: the drive's registers, its interrupt and libleo's manager thread aren't there. A hook, not a
  stub, because `mfs_handlers.c` calls six of them through pointers, so they stay in the function table. The disk is
  the player's .ndd, read only, laid out by LBA as `leo_dd_disk.cpp` says (the decomp's `leo_tbl.c`). The game's
  LBAs are the drive's less 24, its system area: copies of the disk type at LBAs 0, 1, 8 and 9, the disk's ID
  ("EFZE") at 14. The Kit reads only from the disk whose ID is in `leoBootID` (0x800001A0), which the cartridge sets
  before it boots the disk (`ovl_i11`), so the Kit's start sets it too (`leo_dd::set_boot_id`).
- **The Expansion Kit's disk messages.** The Kit writes its messages about the disk (no disk, a wrong one, a damaged
  file system, a read that failed: `func_8070F8A4`) into the framebuffer with the CPU, with no display list, and waits
  for A or for good. RT64 presents here as a frame is drawn (`PresentEarly`, `main.cpp`) and does nothing at a VI, so
  `runtime-patches/rt64-0002` has a VI present what the CPU has changed. No race or menu of the cartridge's does that:
  its one such present is the black screen it starts on. What `mfs` returned is in `gMfsError` (0x80794CD4). A disk
  file whose writable area is whole gives no message; to see one, damage both copies of the file system's header in the
  save (its first bytes and those at 0x8F70), or in the .ndd the checksum of one of the Kit's own courses (the byte at
  0xEC0864, and every 0x4510 on for the twelve).
- **The disk's writable area.** The disk type sets where the disk's "RAM" LBAs start, to its end (`LEORAM_START_LBA`,
  `LEORAM_BYTE`). The Kit's blocks end with its audio, from LBA 1028, at LBA 3011, 3188 or 3359 for types 3, 4 and
  5, below each one's writable area, so a disk of the Kit's is one of those (types 0-2 would put the audio in it).
  The disk in English is type 3 (`LeoDDTest`, given the disk, prints it): its area is 13,850,240 bytes from LBA 3086
  (type 4's would be 7,142,720 from 3634, type 5's 1,942,080 from 4112). The Kit keeps its courses and machines there,
  through mfs. That area is the save, `saves/<game id>.disk.bin` beside the SRAM's `<game id>.bin` (the Kit's cups
  are in SRAM): the .ndd's own bytes until the first write, written a second after the last write (five at most
  after the first), as SRAM is. The .ndd is never written.
  The file system there (`src/leo/mfs`) has its checksum wrong on the English disk as it comes, so the Kit would open
  with its message that the last save was cut short; `leo_dd_disk.cpp` sets it right (its header says how).
- **Microcodes.** Graphics: F3DEX2 (fifo, and its Rej), F3DLX2.Rej, L3DEX2 and the game's own F3DFLX2.Rej, which RT64
  knows by its hash but typed Unknown, so its lists ran as RDP commands. `runtime-patches/rt64-0001` draws it as
  F3DEX2 plus its two differences, as GLideN64 has them: MOVEMEM's light 1 is an alpha light, and its texture gen
  sets no texture coordinates but each vertex's alpha, from the 256-byte table G_DMA_IO points at, by the normal's
  angle to that light. The machines' paint and shading come from that alpha: without it they draw flat. Audio:
  aspMain, recompiled by RSPRecomp from `aspMain.us.toml` (its header says how its layout was found); the Expansion
  Kit has a later one of its own (`aspMain.ek.toml`), which `get_rsp_microcode` knows by its address. librecomp's
  vector unit uses SSE4.1, so `RecompiledFuncs` builds with `-march=nehalem` on x86-64.
- **Jump tables.** N64Recomp finds all of the game's itself, so `us.toml` lists none by hand.
- **Saves.** SRAM, 32 KB. `main.cpp` declares `SaveType::Sram`; the runtime keeps it in `saves/fzerox.n64.us.1.0.bin`
  and writes it a moment after the game saves, so a test waits a few seconds before it stops the game. The Linux
  build's save check (N64Recomp-browser's `tools/frame_dump.mjs --saves`) plays `tools/save_plan.txt`, which sets
  Sound Mode to Mono in the options (the options menu saves as an option changes), then `tools/load_plan.txt` after a
  restart with `saves/` behind symlinks, which reads +1 back at the title and saves w/o.
  The Expansion Kit's (`--args "--boot-kit --disk <path>"`) draws and saves a course with `tools/ek_save_plan.txt` and
  loads it with `tools/ek_load_plan.txt`.
- **Input.** RecompFrontend's default bindings, nothing of the game's own. Keyboard: WASD the stick, Space A, Left
  Shift B, Q Z, R R, E L, Enter Start, the arrows the C buttons. A test that posts `WM_KEYDOWN`/`WM_KEYUP` to the
  window can't hold Left Shift (SDL2 on Windows releases it at every pump when `GetKeyState` says it is up), so it
  gives B a second key in `controls.json`.
- **Testing without the speakers.** `main.cpp` asks SDL for WASAPI only when `SDL_AUDIODRIVER` isn't set, so a test
  records the game's sound with SDL's disk driver (`SDL_AUDIODRIVER=disk`, `SDL_DISKAUDIOFILE=<file>`: F32 stereo at
  48 kHz).
- **Interpolation.** `patches/interpolation.c` rewrites each frame's finished list (Gfx_FullSync) for RT64: a camera's
  combined projection and view becomes the two, from the camera, since its off-centre frustum defeats RT64's split, and
  the racers' matrices and boosters get ids by racer. The racers a view leaves out have their matrices loaded too, so
  one that comes into view has a frame before to be blended from, and the tiled transitions' camera and tiles have ids,
  so their first frame isn't blended from the screen before. Its header says how. RT64 blends a camera's eye on the
  line between its two places (`RT64_INTERPOLATE_CAMERA_EYE`, on in `CMakeLists.txt` for the desktop build as the page
  has it): F-Zero X's cameras are far from the origin and turn fast, and blending the view's translation swung the
  machine in front of the camera in the frames between.
- **Widescreen.** RecompFrontend's Graphics tab defaults to Aspect Ratio Expand, HUD Placement 16:9, Resolution Auto
  and Framerate Display. RT64 widens the 3D; the rest is the game's to say. `patches/widescreen.c` widens the race's
  sky, floor and clouds, which the game sizes to a 4:3 view, by the window's aspect ratio (`recomp_get_aspect_ratio`,
  4:3 with Aspect Ratio Original), and with two players first to the view at the sky's depth: the game's two-player
  sky is 0.4% narrower than the view, which only its border hides. The game draws a black border round a race, a console's too: its scissor keeps the
  3D in from 4:3's edges (12, 16, 308, 224 with one player, 12-307 for the halves of two), and RT64 keeps that as far in
  from the window's. So `widescreen.c`'s `Camera_Draw`, which sets every race view's scissor, opens one or two
  players' views to the picture's edges (`gEXSetScissor`) in a picture wider than 4:3. The game clears the depth
  only inside its scissor, and beside it an old frame's depth cut a building by the track off along a straight line,
  so `patches/depth_clear.c` makes that clear, the race's first list's, cover the whole picture, and buildings reach
  its sides and top. It is the game's one clear changed, not a second one after it, which cost a quarter of the
  presents at 4K and set off a crash in RT64's render to RAM on the web. The game
  also leaves out a rival whose middle is past 4:3's edge, so hooks in `Racer_Draw` test it by the picture's width
  (`src/game/racer_view.cpp`), for one or two players. The one-player
  view's viewport is the whole 320x240 (`aVpFullScreen`, in the MIO0 of `course_track_gfx`); the top half's starts 4
  lines down, so its scissor does too.
  The other screens (the title, the menus, Records, the GP's ending) draw in the game's 12, 8, 308, 232 frame, which
  RT64 kept at 4:3 in the middle of a wider picture, black above and below too, a backdrop as wide as its scissor
  stretched across the window. The patched `func_80069698` hands each one's commands, its transition's with them, to
  `patches/screen.c`, which scales the screen about its middle until the frame fills the picture's height (240/224;
  240/216 from line 16 where the title's art, black above it, is the backdrop), or its width in a window no wider than
  4:3 (320/296): its rectangles point sampled and kept at their shape (`gEXSetRectAspect`), fill
  rectangles in two halves that meet in the middle since RT64 stretches one as wide as its scissor whatever the aspect,
  its scissors and viewports with them, and the lists it calls copied and scaled the same way. Its viewports are
  centred in the picture (`func_80069698` in `patches/widescreen.c`): RT64 widens one that spans the screen's width,
  and machine select's are, one a machine, each its middle at the machine's slot.
  A transition's background, the frame copied from the framebuffer, is taken from where the screen was scaled to.
  Three or four players' quarters keep the game's border, and each screen's first three frames are cleared to black so
  the last one's picture isn't left beside them. The race's HUD is placed by N64Recomp hooks (`us.toml`, `[[patches.hook]]`) at the start of each
  function that draws a part of it, which write RT64's `gEXSetRectAlign` into its display list
  (`src/game/hud_align.cpp`): the portraits, lap and spare machines from the left edge, energy, time, the minimap and
  the speed from the right, the rank and messages centred. A hook at `Hud_DrawHud`'s start sets the game's 4:3 HUD
  scissor again from the edges, which would cut those off; the game's next `gDPSetScissor` puts it back. Three or four
  players' views are quarters, so their HUD stays as the game places it. A hook's `before_vram` is the function's
  first instruction, or one inside it whose registers it names (`Menus_Draw`'s list is in `$s3`).
- **The Expansion Kit's picture.** The Kit has its own copy of the cartridge's drawing code at other addresses, so each
  patch above has a twin: `patches/ek/<name>.c` names the Kit's `ek_` symbols and includes the same source, and
  `ek.toml` has the HUD's hooks at the Kit's addresses. A function of the patches both have needs a name of its own in
  the twin. A symbol a twin forgets to rename still links, to the USA game's address, so check an object's undefined
  symbols after adding one.
- **The Kit's own screens.** The course editor and the machine creator have panels at the frame's sides and a view or a
  backdrop behind, so scaling them as the menus are would hold them at 4:3. They are laid out instead
  (`patches/ek/layout.c`): hooks at the start of each function that draws a panel (`ek.toml`, `src/game/ek_layout.cpp`)
  leave a tag in the display list saying which zone it is in, the left, the right, the middle or the creator's grid of
  parts, and once the screen is drawn its commands are walked and each tag becomes RT64's extended origins. The game
  tests its cursor against the panels' 4:3 places, so where it does, hooks give it the place the panel is drawn at.
  The cursor and the course's points reach the picture's sides too (`patches/ek/course_edit.c`).
- **The Kit's depth buffer** (0x803DBC00, 320x240) overlaps the memory on both sides of it: its first 8 lines are the
  end of the arena a transition works in, its last 8 the start of the audio heap. The Kit never draws depth there; a
  picture opened to its edges does, and a transition's list of tiles then never ended. `patches/ek/depth_buffer.c`
  moves it into the patches' memory, and has the one clear in a screen's first list cover all of it, as the USA game's
  does (Widescreen, above).
- **The game's own pacing**: its main thread wakes at every VI (`osViSetEvent` with a count of 1), and a race with
  one player runs at 60 frames a second on a console.
