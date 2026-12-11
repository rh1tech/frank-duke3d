# frank-duke3d

Duke Nukem 3D, 3D Realms' 1996 shooter, for a single RP2350 with 8 MB of
PSRAM, on every [frank-sdk](https://github.com/rh1tech/frank-sdk) board with a
picture (the boards of [frank-idtech1](https://github.com/rh1tech/frank-idtech1)):
HDMI, VGA or composite video, sound effects and FM music, and the game data
on a microSD card. It runs on the FRANK M2 (134-152 fps in the benchmark
demos, HDMI); it ran on FRANK Next's master before frank-sdk (146-199 fps);
the other boards and outputs are built, not tried yet.

| Board | `FRANK_BOARD` | Video |
|---|---|---|
| Murmulator 2.0 / FRANK M2 | `M2` | HDMI, VGA (HSTX or PIO), composite |
| Murmulator 1.x + Pico 2 | `M1` | HDMI, VGA (PIO) |
| FRANK Next rev A, rev B (the master chip) | `NA`, `NB` | HDMI |
| FRANK Z0 | `FZ` | HDMI |
| FRANK Nano | `FN` | HDMI |
| Waveshare RP2350-PiZero | `Z0` | HDMI |
| Olimex PICO-PC + Pico 2 with PSRAM | `PC` | HDMI, VGA (HSTX or PIO) |
| UKTailwind Pico Computer 3 | `TW` | HDMI |
| Adafruit Fruit Jam | `AF` | HDMI |
| Olimex RP2350pc | `OL` | HDMI |

The game code is [JFDuke3D](https://github.com/jonof/jfduke3d) in BSzili's
[Amiga flavour](https://github.com/BSzili/jfduke3d/tree/amiga), plain C on
Jonathon Fowler's [JFBuild](https://github.com/jonof/jfbuild) and its classic
software renderer. The engine, the sound library and the board code are
[frank-shadowwarrior](https://github.com/rh1tech/frank-shadowwarrior)'s (by
way of [frank-blood](https://github.com/rh1tech/frank-blood)), which runs
Shadow Warrior on the same engine at about 77-103 fps.

| | |
|---|---|
| ![The game, E1L1](screenshots/game1.png) | ![The game, E1L1](screenshots/game2.png) |
| ![The title](screenshots/title.png) | ![The boot screen](screenshots/welcome.png) |

This is a new port, not the earlier
[murmduke32](https://github.com/rh1tech/frank-duke3d) one (Chocolate Duke3D
on Ken Silverman's original engine).

- 320x200 8-bit software rendering, shown doubled on 640x480 at 60 Hz HDMI
- the whole game on one chip: core 0 runs the game and the renderer, core 1
  the HDMI output, the sound mixer and the music
- sound on HDMI, the board's DAC (I2S), its codec's headphone jack or
  speaker, PWM or a DAC HAT, whichever the board has, switched in the
  settings while the game runs
- music the DOS way: the MIDI tracks on an emulated OPL2 (Apogee's FM driver),
  with the game's own timbre bank (`D3DTIMBR.TMB`)
- USB keyboard, mouse and gamepad on the board's USB host port (the gamepad
  in the game's classic or modern layout)
- the Atomic Edition (1.4/1.5), registered 1.3d and shareware `DUKE3D.GRP`;
  single player
- NAM (TNT Team's 1998 total conversion on the Duke engine), from `/nam`;
  with both games on the card, the boot screen asks which one to start

## The microSD card

FAT32 or exFAT, with the game in `/duke3d`:

```
/duke3d/DUKE3D.GRP   Atomic Edition 1.4/1.5, registered 1.3d or shareware
/duke3d/DUKE.RTS     optional
/duke3d/frank.cfg    optional, board options (src/main.c, src/settings.c)
/nam/NAM.GRP         NAM (optional)
/nam/GAME.CON        NAM's main script
/nam/NAM.RTS         optional
```

With both `/duke3d` and `/nam` on the card, the boot screen offers the two
games (Up/Down and Enter, D or N, or the gamepad); the choice is kept in
`/duke3d/frank.cfg` (`game=duke` or `game=nam`) and is the default next time.
NAM saves and keeps its settings in `/nam`.

## Settings (F12)

F12 (or a gamepad's Select+Start) opens the settings over the paused game,
drawn in the look of the game's own menus:

- **Sound**: the output (the board's DAC by default: the picture is plain
  DVI, which every monitor shows, until the sound goes to HDMI; Del held at
  power-on brings DVI back and the sound off HDMI; what the board has: HDMI, the I2S DAC, the codec's
  headphones, speaker or both, PWM, a DAC HAT), it switches at once; the board's volume;
  stereo, swapped or mono; the effects and the music on or off and their
  volumes; Duke's talk, the ambience
- **Mouse**: mouse look, inverted look, the game's sensitivity, the board's
  scale, the Y axis inverted
- **Gamepad**: on or off, the game's classic or modern button layout, the
  sticks' dead zone
- **Game**: auto aim, always run, the weapon switch, the crosshair, the
  messages, the level stats
- **Display**: brightness (as F11), the screen size, shadows, the screen
  tilt, vsync (60 fps, no tearing), an fps counter; on composite the TV
  system (PAL or NTSC)
- **Restart**

| | | |
|---|---|---|
| ![Settings](screenshots/settings.png) | ![Settings: Sound](screenshots/settings_sound.png) | ![Settings: Display](screenshots/settings_display.png) |

On closing, what changed is saved: the game's settings to
`/duke3d/duke3d.cfg`, the board's to `/duke3d/frank.cfg`.

On the first start the game checksums the GRP to identify it (44 MB, a few
seconds) and keeps the result in `/duke3d/grpfiles.cache`.

## Building

You need the Pico SDK 2.2, the Arm GNU toolchain, CMake and Ninja, and
frank-sdk (`git submodule update --init`).

```sh
./build.sh [BOARD] [options]      # a board of the table (M2 by default):
                                  # build/<board>[-<options>]/<board>_frank-duke3d_<output>_<MHz>.uf2
./build.sh M2 -DFRANK_VIDEO_OUT=vga [-DFRANK_VGA_BACKEND=pio]   # VGA (M1: pio only)
./build.sh M2 -DFRANK_HDMI_BACKEND=murm   # plain DVI for older DVI monitors (no HDMI sound)
./build.sh M2 -DFRANK_VIDEO_OUT=composite                       # composite (M2, 504 MHz)
./build.sh M2 -DDUKE_OVERCLOCK=OFF  # 378 MHz instead of 504 (252 for PIO HDMI)
./build.sh Z0 -DFRANK_HDMI_BACKEND=murm -DDUKE_MHZ=378   # another clock: 252, 378 or 504
./build.sh M2 -DFRANK_CONSOLE=uart  # bench: the console on the probe's UART (build/m2-uart)
tools/flash.sh [build dir]  # "~BOOT~" on the console, then picotool (no button)
tools/build_matrix.sh       # every release variant (tools/release_matrix.sh)
./release.sh                # all of them into release/
tools/host_ref.sh build     # the Mac reference build (DEV.md)
```

The native USB port is the keyboard/mouse/gamepad host where it is the only
one (M1, M2, PC: no console, the UART's pins are the PS/2 mouse's; NA, NB,
TW, OL: the console on the UART); on Z0, FN, FZ and AF the console is the
native port and the host PIO-USB. PS/2 keyboards and mice and NES pads work
where the board has the ports.

`FRANK_SDK=<dir> ./build.sh` builds against another frank-sdk checkout.

Once per clone, `tools/install-hooks.sh` installs the git hooks (`.githooks`):
commits whose message or identity credits an AI tool are refused, and so
are AI-tool files and the game's data; CI runs the same check
(`tools/check-attribution.sh`) on every push.

DEV.md covers the memory map, the Mac reference build and the benchmark.
MODIFICATIONS.md lists the changes to the vendored code.

## Credits

Duke Nukem 3D
- **[3D Realms](https://3drealms.com)**: Duke Nukem 3D (1996), its source
  released under the GPL in 2003
- **Ken Silverman**: the [Build engine](http://advsys.net/ken/build.htm)
- **TNT Team** and **GT Interactive**: NAM (1998)

The game code
- **Jonathon Fowler**: [JFDuke3D](https://github.com/jonof/jfduke3d),
  [JFBuild](https://github.com/jonof/jfbuild),
  [JFAudioLib](https://github.com/jonof/jfaudiolib),
  [JFMACT](https://github.com/jonof/jfmact)
- **Szilárd "BSzili" Biró**: the [Amiga ports](https://github.com/BSzili/jfduke3d/tree/amiga)
  of jfduke3d and JFBuild
- **James R. Dose / Apogee Software**: the Apogee Sound System and the AL_MIDI
  FM driver with its General MIDI timbre bank, here by way of
  [Chocolate Blood](https://github.com/NBlood/chocolate-blood)

Libraries and drivers
- **Mitsutaka Okazaki**: [emu8950](https://github.com/digital-sound-antiques/emu8950),
  the OPL emulator; **Graham Sanderson**: its RP2040 version, from
  [rp2040-doom](https://github.com/kilograham/rp2040-doom)
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
  and the I2S PIO program from [pico-extras](https://github.com/raspberrypi/pico-extras)
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the board code (clocks,
  PSRAM, the console, recovery, HDMI and its sound, I2S, the microSD, USB
  input); its own credits are in its README and `docs/provenance.md`

RP2350 port
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech): the
  port to RP2350 and the board code (from
  [frank-shadowwarrior](https://github.com/rh1tech/frank-shadowwarrior) and
  [frank-blood](https://github.com/rh1tech/frank-blood)).

## License

frank-duke3d is released under the GNU General Public License,
version 2 (see `LICENSE`), as the Duke Nukem 3D source is.

- The project's own code (`src/`, `tools/`, the build files) is
  Copyright (c) 2026 Mikhail Matveev ([rh1.tech](https://rh1.tech)),
  GPL-2.0-or-later.
- The Build engine is covered by Ken Silverman's licence
  (`third_party/jfduke3d/jfbuild/buildlic.txt`), which allows non-commercial
  use only.
- frank-sdk is MIT (its third-party code keeps its own licences, listed in
  its LICENSE).
- The other parts keep the licences in their headers: GPL-2.0-or-later
  (JFAudioLib, JFMACT, AL_MIDI), MIT (emu8950).

Duke Nukem 3D and its data belong to their owners. Nothing from the game is
included; you need your own copy.
