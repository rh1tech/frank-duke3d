# Developing frank-duke3d

This is frank-shadowwarrior's design applied to Duke Nukem 3D: the same
engine (frank-blood's jfbuild, jfaudiolib and jfmact, with
frank-shadowwarrior's changes), the game from BSzili's jfduke3d; the board
code is frank-sdk's (the `frank-sdk` submodule) since 2026-12-01.
frank-shadowwarrior's and frank-blood's `DEV.md`, and frank-sdk's
`docs/gotchas`, have the bench and the pitfalls found the hard way (reboots,
the core voltage, the Next's UART RX, SWD resets); they all apply here. This
file covers what is specific to the game.

## Status

- **Mac reference build:** the Atomic Edition (1.5 GRP) runs headless: menus,
  E1L1, E1L2, E2L1. The four benchmark demos play back with the same frame
  CRCs on every run.
- **Firmware (frank-sdk):** runs on the M2 (RP2350B, 504 MHz, PSRAM 168
  MHz): the menu, the game, sound (HDMI, or the TDA1387 over I2S, switched
  while it runs) and OPL music, the F12 settings. `bench1.dmo` 151.7 fps,
  `spin1.dmo` 134.2 (fixed ticks, sound and music on). The other boards and outputs
  builds link, not run.
- **Before frank-sdk:** ran on FRANK Next's master: 146-199 fps in the
  benchmark demos (see Benchmark), 167-282 fps playing them in real time;
  HDMI shows 60. Board runs were deterministic, and every demo frame matched
  the Mac reference but two single pixels (see Benchmark). The pre-port M2
  build played `bench1.dmo` at 154.4 fps.

## Boards

frank-idtech1's set (`CMakeLists.txt`, `tools/release_matrix.sh`): every
frank-sdk board with a picture, all with 8 MB of PSRAM: `M1`, `M2` (the
default), `NA`, `NB`, `FZ`, `FN`, `Z0`, `PC`, `TW`, `AF`, `OL`. HDMI on each,
VGA on M1, M2 and PC (`-DFRANK_VIDEO_OUT=vga`, `-DFRANK_VGA_BACKEND=hstx|pio`),
composite on M2 (504 MHz only); overclocked (`DUKE_OVERCLOCK`, 504 MHz; FZ
378) or not (378; 252 for PIO HDMI and FZ). The console and the USB host as
frank-idtech1 has them (README). SRAM: the M2 on HDMI has 9 KB left after
`.bss`, FZ 168 bytes, AF (PIO-USB, the USB console and SDIO together) only
with the SDIO driver's code in flash (`memmap_duke_af.ld`, written from
`memmap_duke.ld`) and emu8950 without its 8 KB wave table map. The ring is
2048 frames where PIO-USB, VGA or composite take SRAM, and on the Next and
AF. Run on hardware: M2 with HDMI (504 and 378 MHz).

On the Next the microSD is 4-bit SDIO, the sound the TLV320DAC3100
(headphones, speaker or both) or HDMI, and the UART console only transmits
(GP45 is the ESP8266's too: `console.c` turns the receiver off). The M2's
probe (UART0 on GPIO0/1, and SWD) is E6616407E335BB29 (`tools/bench.conf`);
the bench build is `./build.sh M2 -DFRANK_CONSOLE=uart` (`build/m2-uart`,
`tools/flash.sh`'s default).

## Builds and flashing

- `./build.sh [BOARD] [options]`: into
  `build/<board>[-<option values>]/<board>_frank-duke3d_<output>_<MHz>.uf2`.
  The console, where there is one, takes plain lines (`help`) or
  frank-sdk's `~C cmd~`; `~BOOT~` reboots into BOOTSEL, `~RST~` restarts,
  wherever the game is.
- `tools/flash.sh [build dir]` sends `~BOOT~` on the probe's UART and on the
  board's CDC ports, then `picotool load -v` and `picotool reboot`
  (`SWD_RESET=1`: start it with an SWD reset instead).
- `tools/build_matrix.sh`: every release variant, three at a time, with the
  SRAM each leaves; `./release.sh`: all of them into `release/`.
- Every software restart goes through frank-sdk's `frank_reboot_clean`:
  core 1 stopped, the PSRAM out of QPI mode, the clocks and the core voltage
  back.

## frank-sdk

What frank-sdk does now, and what stayed Duke's:

- **Boot:** its constructor sets the clocks, the flash timing and PSRAM up,
  copies `.psram_data` and zeroes `.psram_bss` before `main` (the old
  `frank_preinit`); `frank_init` the console and the boot report;
  `frank_boot_ok` at the game's first frame (three failed boots in a row:
  BOOTSEL). Its watchdog runs (16 s), fed by `frank_service` and by every
  file read (`sys_fatfs.c`: a level load reads for seconds without a frame).
  CPU faults and `panic` are its (recovery, safe mode on the next boot).
- **Memory:** `memmap_duke.ld` is still the game's own map, with frank-sdk's
  symbols (`__psram_data_start__`, `__psram_heap_start__`, ...): `.sram_hot`
  lies between `__bss_start__` and `__bss_end__`, so crt0 zeroes it. The
  heap is frank-sdk's dlmalloc, all in PSRAM (`FRANK_SRAM_SMALL=0`);
  `PICO_HEAP_SIZE=0` keeps the 2 KB `.heap` out of SRAM. The free heap is
  cleared once at boot (`heap_clear`: the game reads some memory it
  allocated before writing it).
- **Video (`display.c`):** frank-sdk's 320x240 output, its row callback
  returning the SRAM frame buffers' rows (200 in the middle of 240), the swap
  in its vsync callback, core 1 in `frank_video_run` with the frame task and
  the mixer as its idle work (on VGA over HSTX the row callback runs in that
  loop instead of an interrupt; composite scans out through it too). HSTX colour is BGR555 now (Duke's own driver
  sent RGB888). `frank_video_set_palette` waits while a palette is pending:
  a palette is handed on only once the last one is shown, else at the next
  present (`display_palette_sync` for the shell, which draws without one).
- **Sound (`driver_frank.c`):** one output at a time (frank/audio.h), opened
  and switched on core 0 (`driver_frank_open`; the I2S interrupt belongs to
  the calling core), the mixer held off meanwhile. MultiVoc still mixes on
  core 1 at 49716 Hz; HDMI's 44.1 kHz gets the divisions stepped with linear
  interpolation (frank-idtech1's). The mixing goes one short step a call
  of core 1's loop (MultiVoc's division, the music 32 samples at a time, 64
  frames into the ring), the next division prepared while the last plays:
  VGA over HSTX refills its 8-row ring in that same loop, about 0.5 ms of
  slack, and a whole division mixed at once displaced rows. The volume and the stereo mode are applied
  on the way into the ring. The ring is 4096 frames or 2048 (Boards).
- **Input (`frlayer.c`):** frank/input.h's keys (HID usages: Duke's table to
  Build scancodes), with a typematic repeat of our own (frank-sdk has none);
  the mouse; the pad as SDL's game controller for jfmact (`joyb`,
  `joyaxis`), so the game's classic or modern layout and its own joystick
  menu work.
- **microSD:** frank-sdk's driver and FatFs (`FFDIR` for `DIR`), at 31.5
  MHz on SPI (`SDCARD_CLK_FAST_MHZ=40`; its default gave 21 MHz).
- **Console (`console.c`):** frank-sdk's protocol from `frank_console_poll`;
  Duke's command table for plain lines and for `~C ...~`. On the UART a
  receive interrupt fills a 512-byte ring that a stdio driver of our own
  hands to `getchar`: polled once a game frame, the 32-byte FIFO lost the end
  of every longer command.

Compared on the M2 before and after (bench1, fixed ticks): 154.4 against
151.7 fps; the microSD time 365 against 444 ms (frank-sdk checks every
block's CRC and bounces PSRAM reads through SRAM). Without it the frame
rates are within 1%.

## Memory map

| Where | What |
|---|---|
| SRAM (512 KB) | two 320x200 frame buffers; the renderer (`engine.c` but its cold functions, `a-c.c`), the engine cache (`cache1d.c`, `pragmas.c`); the game's hot functions (`FRANK_HOT` in the game, `CONTROL_HOT` in jfmact, chosen from board profiles); core 1's audio code (MultiVoc, MIDI, AL_MIDI, emu8950 and its chip state); libc `mem*`; `.sram_hot`: the engine's tables read all the time (sized for 320x200) and the renderer's and the game's small globals; the 16 KB sound ring (frank-sdk's, 8 KB on the Next), frank-sdk's video lines and palette; core 0's 20 KB stack at 0x2007B000; core 1's 8 KB stack (`FRANK_CORE1_STACK`). About 1.1 KB are free on the M2. |
| PSRAM (8 MB, 0x11000000) | the game's initialised data (`.psram_data`, 9 KB), its zero-initialised data (`.psram_bss`, 2.0 MB: the map, the sprites, the CON script, the actors' state), then frank-sdk's heap (about 6 MB): the engine cache (tiles and sounds) 4 MB (`FRANK_CACHE_BYTES`, `duke.cmake`), the rest for the game's own allocations (music, the GRP index). |

All of this is set in `memmap_duke.ld`, which is
frank-shadowwarrior's `memmap_sw.ld` without SW's hot game files (`draw`,
`jsector`, `rooms`, `interp`, `light`), with more cold code sent back to
flash and the small-globals lists (the names of the build's small `.bss` and
`.data` sections: regenerate them if the sources change a lot).

## Core 1 and the scanout

The scanout is driven by core 1's DMA interrupt, line by line (31.7 us a
line at 640x480): anything in it must be done well within a line. The boot
shell's animation once ran there (`display_set_vsync_hook`) and took longer
(drawing Duke, reading his sprite from PSRAM while core 0 loaded from the
card): lines were dropped, the scanout came out of step for good (74 Hz,
`snd` showed thousands of late rows and HDMI audio resyncs) and the picture
was lost. Longer work goes to `display_set_frame_task`: once a frame in core
1's loop, outside the interrupt. frank-sdk's `~C video~` prints its
counters: frames, late line interrupts, an empty FIFO, resyncs.

## The settings menu (F12)

`src/game/frmenu.c` (the window, in the game library: the game's art and
settings) and `src/settings.c` (the board's settings, `frank.cfg`, the keys).
F12 (a Build scancode, 0x58: also `key 58 tap` or `menu` on the console) or
a gamepad's Select+Start sets a request; the next `handleevents` runs the
menu modally (`frlayer.c` `frank_menu`). The game calls `handleevents` from
its top-level loops only, never from inside the renderer, so the window
draws with the engine: `rotatesprite` for the MENUBAR, the big and small
fonts (`menutext`, STARTALPHANUM, MINIFONT), the spinning nuke, `SLIDEBAR`;
the game's menu sounds; the shown picture darkened through `palookup[0]`
behind it. It draws in the game's palette: while it is open `setpalette`
goes on to the display (the brightness shows at once); a screen with a
palette of its own (the logos, the title, the ending) gets the game's
palette over black, and its own back on closing. The game's fade (a fade
in or out, the red of a hit, a pickup's flash: `palto`, `palfadedelta`) is
off while it is open and put back on closing. On composite (which shows dark colours
darker and 1-pixel detail blurred) the window is lighter: the title in the
small font at twice the size, a brighter selection and edge, the dim text
less dim, the help and the page preview in the 6x8 font instead of
MINIFONT. Layout and model are
frank-idtech1's (`fui_menu.c`): pages of settings on the left, the selected
one's control and help on the right, a status line, a confirmation.

On closing the picture, the game's palette, an empty key state and the
clock (`frank_timer_resync`, or the game would run the paused tics at once)
are put back, and what changed is saved: the game's settings with
`CONFIG_WriteSetup` (`duke3d.cfg`), the board's in `frank.cfg` (`audio=`,
the output, an index of `settings.c`'s `out_names[]`; `volume=` 0-10, 5 the
default; `stereo=` 0 stereo, 1 swapped, 2 mono; `mouse=` tenths, 10 = 1.0x;
`mouseinvert=`; `showfps=`; `vsync=`; other lines, the benchmark's, are
kept: `frank_cfg_update`). Mouse look is the game's "mouse aiming" in its
toggle mode, on (`ud.mouseaiming = 0`, `myaimmode`). The gamepad layout is
the game's (`CONFIG_SetJoystickDefaults`), told apart by what A does. The
fps counter is drawn on the frame shown and taken out of the buffer the
game draws on next (not in the frame CRCs). `cat <path>` on the console
prints a file (`duke3d.cfg`).

## Cores

Core 0 the game, the input and the sound output's interrupt (I2S); core 1
the HSTX scanout interrupts (frank-sdk's), and in `frank_video_run`'s idle
loop the effects mix (MultiVoc) and the music (emu8950) at 49,716 Hz into
frank-sdk's ring, which plays on I2S as it is or on HDMI stepped to 44.1
kHz.

## The game's data

`/duke3d/DUKE3D.GRP` on the card (Atomic 1.4/1.5, registered 1.3d or the
shareware; `DUKE.RTS` optional). The game checksums every `*.grp` in the
directory on its first start (`grpscan.c`) and keeps the result in
`grpfiles.cache`. The music is MIDI from the GRP on the emulated OPL2, with
the game's own timbre bank (`D3DTIMBR.TMB`, `loadtmb()` in `game.c`).

## Mac reference build

```sh
tools/host_ref.sh build
tools/host_ref.sh demo bench1.dmo          # in gamedata/atomic
tools/host_ref.sh record bench2.dmo "60:c8:1,400:c8:0,..."   # VOL=, LEVEL= (default 1, 1)
```

`gamedata/atomic/DUKE3D.GRP` is a link to the Atomic GRP
(`/Volumes/1TB/Documents/FRANK/duke3d/DUKE3D.GRP`, the 1.5 one). The build
runs headless with fixed ticks: every run renders the same frames, and
`build/host_<demo>.log` has their CRCs (`FRANK_CRC`) to compare with the
board's (`crc=1` in `frank.cfg`). `FRANK_DUMP=<dir>` writes PPM frames.
Keys for a recording are `frame:scancode:1|0` (Build scancodes, hex: c8 up,
cb left, cd right, 1d fire, 39 open).

jfduke3d's own demos are version 133 (Atomic); the GRP's `DEMO1.DMO`-
`DEMO3.DMO` are the DOS game's, version 117, which it refused, so the
attract mode showed no demo. `opendemoread` now reads them as Chocolate
Duke3D does (versions 116/117 with the Atomic data, 27 with the others: the
DOS header, a 128-byte board name, one aim byte a player, auto aim and
weapon switching on, 10-byte packed input records). They do not stay in step
with this engine: JFBuild's clipping is the 2003 Build's, the demos were
recorded on the 1996 engine (Chocolate Duke3D keeps that one). DEMO1 plays
through; DEMO2 and DEMO3 go wrong half way and the player is killed, so a DOS
demo ends where its player dies and the next one starts. The benchmark demos
are our own, recorded on the Mac (`record`: `-v<vol> -l<level> -s2 -r`; the game always
writes `demo1.dmo`, the script renames it) and played with `-d<file>`.
After a demo the game goes on to the next one (`demo2.dmo`, skipped, then
the first again); `FRANK_DEMO_ONCE=1` (set by `host_ref.sh demo`) exits after
the first.

`NB_SMALL` makes the game read the data and `duke3d.cfg` from the working
directory, with no launcher window.

## Benchmark demos

In `gamedata/atomic` (copy them to `/duke3d` with `tools/sd_upload.py`), all
1979 game tics on skill 2, 2337 shown frames with the logo before:

| demo | where | what |
|---|---|---|
| `bench1.dmo` | E1L1 | walks the rooftop, turns, fires |
| `spin1.dmo` | E1L1 | turns round at the start, fires |
| `spin2.dmo` | E1L2 | the same |
| `spin3.dmo` | E2L1 | the same |

## Benchmark (board)

`frank.cfg` in `/duke3d`:

```
ticks=4
args=-dbench1.dmo
```

The board prints `demo bench1.dmo: N frames in T s = F fps (microSD M ms)`
when the demo ends. `tools/board_demo.py` runs one:
`tools/board_demo.py build/bench/spin3.log "ticks=4|args=-dspin3.dmo"`;
`tools/bench_all.sh TAG` runs the four (`EXTRA="mix=1"`: no music).
`dumpframe=N` in `frank.cfg` prints frame N's pixels on the console (compare
with the host's `FRANK_DUMP=dir FRANK_DUMP_RAW=1`).

The card holds the GRP in `/duke3d`; it was copied over the USB console
(`mkdir /duke3d`, then `tools/sd_upload.py FILE /duke3d`, about 140 KB/s:
5 minutes for the 44 MB GRP).

## Profile (host, first look)

On the Mac, playing `bench1.dmo` and `spin3.dmo` (`sample`), the time is in
the renderer: the wall and floor spans (`vlineasm1`, `hlineasm4`,
`slopevlin`), the masked and sprite columns (`mvlineasm1`, `spritevline`,
`mspritevline`), `wallscan`, `drawalls`, `grouscan`, `drawsprite`. The
game's own code hardly shows. On the board it did (about 20% of a frame at
first, mostly from flash): the board's profile (`tools/profile_demo.sh`)
chose what went to SRAM (the Benchmark table).

Profiling: `tools/profile_pcs.py ELF N 0 [func...]` samples core 0's PC
without halting it. Start sampling about 10 s into a demo: before that it is
the level load.

FRANK Next, 504 MHz, PSRAM 168 MHz, sound and music on, fixed ticks
(`tools/bench_all.sh TAG`: a fresh start for each demo):

| step | bench1 | spin1 | spin2 | spin3 |
|---|---|---|---|---|
| first run on the board | 119.0 | 104.3 | 145.9 | 114.6 |
| `divscale`/`scale` on the hardware divider (64-by-32 long division, `frank_div.h`) | 119.3 | 104.9 | 147.0 | 114.9 |
| per-column and per-row tables for 320x200 (`MAXXDIM`/`MAXYDIM`), 35 KB of SRAM freed | 121.2 | 106.0 | 147.3 | 117.1 |
| the hot game code in SRAM (`FRANK_HOT`: moveeffectors, parse, animatesprites, movestandables, the interpolations, ...) | 126.9 | 110.1 | 157.7 | 122.2 |
| interpolation writes only where a position moves; `copybufbyte` on `memmove` | 130.6 | 114.2 | 163.9 | 122.6 |
| more game code in SRAM, code run once (hitscan, MIDI_PlaySong, SD set-up, ...) back to flash | 134.7 | 117.9 | 170.9 | 125.7 |
| `processinput` and the input polling (jfmact control.c) in SRAM | 137.5 | 120.0 | 174.7 | 128.6 |
| the OPL chip state in SRAM (it was on the PSRAM heap: core 1 read it ~50,000 times a second through core 0's XIP cache) | 146.5 | 128.7 | 186.3 | 137.7 |
| the span loops (`a-c.c`) at -O3 -funroll-loops; the audio ring 16 KB | 153.3 | 131.5 | 190.7 | 139.6 |
| `moveactors`, `displayrest` in SRAM | 154.3 | 132.4 | 192.1 | 140.4 |
| `krecip` inline in `slopevlin` | 154.9 | 134.7 | 192.3 | 142.4 |
| the renderer's small globals (256 bytes or less) in SRAM | 157.0 | 137.1 | 196.1 | 145.2 |
| the game's small globals in SRAM; SDIO bounce 4 KB | 157.5 | 137.8 | 195.0 | 146.4 |
| the interpolations read only walls `dragpoint` moved | 160.7 | 140.2 | 198.1 | 145.4 |
| the light effectors write a wall's shade and palette only when they change | 161.7 | 141.0 | 199.3 | 146.1 |

In real time (`ticks=0`, the game at 30 tics a second) and with `vsync=0`
the same demos run at 204.4, 167.0, 282.4 and 176.4 fps.

`vsync=1` (the default, but off when `ticks=` is set) makes `showframe` wait
for the start of the next HDMI frame (`display_present`): 60 fps, no
tearing. Without it the frame is swapped at once, also mid-scanout, and most
frames are never on screen.

`tools/crc_check.sh DEMO...` plays demos on the board and the Mac and
compares every frame's CRC. Of 2337 frames per demo, frames 180-194 differ
(the title's fade: its timing depends on waits without frames) and one more
frame in bench1 (959) and spin3 (513): one pixel each, a texel read past the
end of a tile (Build's), whose value depends on what lies after the tile in
memory. Everything else is bit-exact.

Things found on the way:

- **The music cost 9% of the frame rate**: `OPL_new` took the chip state from
  `malloc`, i.e. PSRAM, and core 1 rendered every sample from it through the
  XIP cache that core 0's textures use. Now a static in SRAM
  (`EMU8950_STATIC_INSTANCE`). frank-shadowwarrior and frank-blood have the
  same emu8950 and would gain the same.
- **A cold start played differently** (most frames of bench1 differed, and it
  was 12% slower): the game reads heap memory before writing it, and a
  cold start leaves PSRAM random, a restart leaves it as the last run did.
  `frank_preinit` now clears the heap.
- **The first run after `tools/flash.sh`** gave a wrong result before that fix;
  `tools/bench_all.sh` still starts with a throwaway run.
- `build.sh` used to hide a failed build (its filter dropped the error and
  the old ELF's size was printed): it now stops with the error.
- SRAM is full: about 400 bytes free in the release build. What is in it is
  chosen from profiles (`tools/pcs_report.py ELF PCS... [--sram-cold]`, with
  `PCS_OUT=` samples from `tools/profile_demo.sh`); core 1's code shows no
  samples there but must stay in SRAM.

What is left is the renderer reading textures from PSRAM: `vlineasm1`,
`hlineasm4`, `mvlineasm1` and `slopevlin` are about 40% of a frame, waiting
on XIP cache misses; the interpolation and the effectors read walls and
sprites from PSRAM; the 64 KB frame copy at each `showframe` is about 1%.
