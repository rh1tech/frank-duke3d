# Changes to the vendored code

`third_party/jfduke3d` is BSzili's jfduke3d (branch amiga) with
frank-shadowwarrior's jfbuild, jfaudiolib and jfmact in place of its
submodules (`third_party/VENDOR.md`). Changes are marked `frank-duke:` in the
code, or sit under `FRANK_BOARD` / `HAVE_FRANK` (the board only) or
`NB_SMALL` (the board and its Mac reference build).

## New files

| File | What it is |
|---|---|
| `jfduke3d/src/frank_duke.c` | The game's side of the FRANK hooks: closing a demo being recorded at a scripted exit, the engine cache totals for the console's `memlog` |
| `jfduke3d/src/startstub.c` | Startup-window stubs for the Mac reference build (the board's are in `src/game/frlayer.c`) |

## Changed files

| File | Why |
|---|---|
| `jfduke3d/src/*.c`, `*.h` | `__AMIGA__` becomes `NB_SMALL` where it is a small-machine path: 320x200, 8 voices and 8-bit 22 kHz sound defaults, BSzili's precache lists, no `spriteext` (the engine has none with `NB_SMALL`), saves with the 9216-tile layout, the GRP checksum and file copy buffers allocated instead of on the stack, the gamepad defaults, no `duke3d.def`, no 144 KB static music buffer, the CON interpreter's `decodescriptptr` and `parseifelse` inlined, no `assert` in gamedef.c. Kept as `__AMIGA__` (13): the SE40 room-over-room effect (kept on), `loadtmb()` (so the game's OPL timbre bank is loaded), signals, the data directory, the quotes to the OSD, the joystick axis menu, the MP3/WAV music files |
| `jfduke3d/src/game.c` | On the board the engine cache (tiles and sounds) is `FRANK_CACHE_BYTES` (4 MB); no launcher window with `NB_SMALL`; the timbre bank buffer is static and read up to its size; the demo benchmark marks (`frank_demo_mark`) around each demo played |
| `jfduke3d/src/game.c` (demos) | The DOS game's demos (the GRP's DEMO1-3, versions 116/117 and 27) are read, as Chocolate Duke3D reads them; one ends when its player dies (they fall out of step with JFBuild's clipping) |
| `jfduke3d/src/sounds.c`, `funct.h` | The sound callback takes an `intptr_t` (newer jfaudiolib) |
| `jfduke3d/Makefile` | The Mac reference build (`NB_SMALL=1` on DARWIN): the stubs and frank_duke.c instead of the Cocoa launcher, macOS audio frameworks |
| `jfduke3d/jfbuild/src/framehook.c` | `FRANK_DEMO_ONCE`: the host build exits when the first demo ends (Duke plays its demos round and round); `FRANK_DUMP_RAW`: the frames' 8-bit indices |
| `jfduke3d/src/duke3d.h` and the game's sources | `FRANK_HOT(name)`: on the board the function runs from SRAM (`.time_critical`), chosen from board profiles: moveeffectors, movestandables, moveactors, movefta, movefx, movecyclers, moveplayers, movefallers, ms, ifsquished, ifhitbyweapon, the interpolations (actors.c); parse, makeitfall, execute (gamedef.c); animatesprites, displayrooms, displayrest, domovethings, faketimerhandler, badguy, myos, myospal (game.c); processinput (player.c); findplayer, animatewalls (sector.c); pan3dsound (sounds.c) |
| `jfduke3d/src/actors.c` | (NB_SMALL) `dointerpolations` writes, and `restoreinterpolations` puts back, only the positions the interpolation moves; both interpolation passes skip walls that `dragpoint` has not moved since the last game tic; the light effectors (SE 3, 4) write a wall's shade and palette only when they change. The same frames as before on the host |
| `jfduke3d/jfbuild/include/frank_div.h`, `pragmas.h`, `src/engine.c` | On the board `divscale`/`scale` divide 64 by 32 bits with the hardware divider (Hacker's Delight `divlu`) when the quotient fits in 32 bits, else as before; one copy, in SRAM |
| `jfduke3d/jfbuild/include/build.h` | On the board `MAXXDIM`/`MAXYDIM` are 320x200 (the per-column tables shrink); `SLOPALOOKUPSIZ` stays 3200 |
| `jfduke3d/jfbuild/src/engine.c` | (NB_SMALL) `dragpoint` marks the walls it moves (`frank_wallmoved`) |
| `jfduke3d/jfbuild/src/pragmas.c` | On the board `copybufbyte` is `memmove` where that gives the same bytes, `clearbufbyte` of one repeated byte is `memset` |
| `jfduke3d/jfbuild/src/a-c.c` | On the board `slopevlin` has `krecip` inline |
| `jfduke3d/jfmact/control.c` | `CONTROL_HOT`: the input polled every tic in SRAM on the board |
| `emu8950/emu8950.c` | `EMU8950_STATIC_INSTANCE`: the chip state a static (in SRAM) instead of `malloc` (PSRAM) |
| `emu8950/emu8950.h` | the slot's `wav_or_table` pointer, which `EMU8950_NO_WAVE_TABLE_MAP` without slot rendering uses (the Fruit Jam's build: no SRAM for the 8 KB map) |

The engine, jfaudiolib and jfmact are otherwise frank-shadowwarrior's,
changes included (its `MODIFICATIONS.md`: `updatesectorz`, the SRAM shade
table, `MV_SetVolume` before `MV_Init`, the timbre bank hook in `music.c`).

The board code in `src/` came from frank-shadowwarrior; since 2026-12-01
the board itself is frank-sdk's (clocks, PSRAM, the console, recovery,
video, sound, the microSD, USB input: `DEV.md`, frank-sdk), and `src/`
keeps the game's side of it. From frank-shadowwarrior, it was
renamed for this game: `/duke3d` on the card, the required `DUKE3D.GRP`, the
shell (in the style of Duke Nukum, 1991: EGA colours on black, a bold 8x8
font, camouflage title letters on a grey bevelled plate, a red-framed log
box, and Duke, this port's own 30x32 sprite, running along a stone floor on
core 1, winking, firing "PEW!"; its tables in PSRAM),
`memmap_duke.ld` (SW's hot game files taken out; more cold code back in
flash; the renderer's and the game's small globals in SRAM; frank-sdk's
symbols now), `duke.cmake` (the jfduke3d sources; `a-c.c` at -O3),
`build.sh` (stops on a failed build). Also: no SRAM heap
(`PICO_HEAP_SIZE=0`), the PSRAM heap cleared at boot and the console's
`mkdir`, `cat` and `dumpframe=` (`main.c`), `sampletimer` in SRAM
(`frlayer.c`), `frank.cfg`'s `vsync=` (`showframe` waits for the next HDMI
frame; on by default, off with `ticks=`), the F12 settings window in the
game's look (`src/game/frmenu.c`, `settings.c`; hooks in `frlayer.c`,
`main.c`), the gamepad as SDL's game controller for jfmact (`frlayer.c`). The host build's `FRANK_DUMP` stops after 20000 frames unless
`FRANK_QUIT_AT` is set (`framehook.c`). `sound_arena.c` (unused) and `tools/pack_data.py` (Blood's) are
left out. Comments marked `frank-sw:`, `frank-shadowwarrior:` and
`frank-blood:` are from those ports.
