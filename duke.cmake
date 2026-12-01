# frank-duke3d — the game as a static library: jfbuild (classic
# renderer), Duke Nukem 3D (BSzili's jfduke3d, amiga branch), jfmact and
# jfaudiolib, built for the RP2350. Its .bss goes to PSRAM (memmap_duke.ld
# matches libduke.a).
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later

set(REPO_ROOT ${CMAKE_CURRENT_LIST_DIR})
set(DUKE ${REPO_ROOT}/third_party/jfduke3d)

set(DUKE_ENGINE_SRC a-c.c asmprot.c baselayer.c cache1d.c compat.c crc32.c
    defs.c engine.c kplib.c mmulti_null.c osd.c pragmas.c scriptfile.c
    textfont.c smalltextfont.c talltextfont.c)
list(TRANSFORM DUKE_ENGINE_SRC PREPEND ${DUKE}/jfbuild/src/)

# The game: jfduke3d's Makefile GAMEOBJS (single player: the network paths
# are not reached without -net).
set(DUKE_GAME_SRC game actors gamedef global menues player premap sector rts
    config osdfuncs osdcmds grpscan sounds frank_duke)
list(TRANSFORM DUKE_GAME_SRC PREPEND ${DUKE}/src/)
list(TRANSFORM DUKE_GAME_SRC APPEND .c)

set(DUKE_MACT_SRC util_lib.c file_lib.c control.c keyboard.c mouse.c mathutil.c
    scriplib.c animlib.c)
list(TRANSFORM DUKE_MACT_SRC PREPEND ${DUKE}/jfmact/)

set(DUKE_AUDIO_SRC drivers.c fx_man.c cd.c multivoc.c mix.c mixst.c pitch.c
    music.c midi.c driver_nosound.c asssys.c)
list(TRANSFORM DUKE_AUDIO_SRC PREPEND ${DUKE}/jfaudiolib/src/)

add_library(duke STATIC
    ${DUKE_ENGINE_SRC} ${DUKE_GAME_SRC} ${DUKE_MACT_SRC} ${DUKE_AUDIO_SRC}
    ${REPO_ROOT}/src/game/frlayer.c
    ${REPO_ROOT}/src/game/frmenu.c
    ${REPO_ROOT}/src/game/driver_frank.c
    ${REPO_ROOT}/src/game/version.c)
target_include_directories(duke PUBLIC
    ${DUKE}/jfbuild/include ${DUKE}/jfmact ${DUKE}/jfaudiolib/include
    PRIVATE ${REPO_ROOT}/src/game/sysinc ${DUKE}/src ${DUKE}/jfbuild/src ${DUKE}/jfaudiolib/src ${REPO_ROOT}/src ${REPO_ROOT}/src/game)
target_compile_definitions(duke PRIVATE
    NB_SMALL NETCODE_DISABLE NO_GCC_BUILTINS
    USE_POLYMOST=0 USE_OPENGL=0 USE_ASM=0 FRANK_BOARD=1 HAVE_FRANK=1
    FRANK_CACHE_BYTES=4194304    # the engine cache: tiles and sounds
    ${FRANK_DEFINITIONS})
# The game passes int32_t* where it wants int* (int32_t is long on
# arm-none-eabi, int on the hosts it was written on): same size, so make it int.
target_compile_options(duke PRIVATE -O2 -fno-strict-aliasing -funsigned-char
    -U__INT32_TYPE__ "-D__INT32_TYPE__=int" -U__UINT32_TYPE__ "-D__UINT32_TYPE__=unsigned int"
    -U__INT_LEAST32_TYPE__ "-D__INT_LEAST32_TYPE__=int" -U__UINT_LEAST32_TYPE__ "-D__UINT_LEAST32_TYPE__=unsigned int"
    -Wno-char-subscripts -Wno-unused -Wno-sign-compare -Wno-implicit-fallthrough
    -Wno-pointer-sign -Wno-parentheses -Wno-missing-braces)
target_link_libraries(duke PUBLIC pico_stdlib)
# frank-sdk's headers (frlayer.c: frank/input.h, driver_frank.c: frank/audio.h):
# its libraries are INTERFACE ones, linked into the firmware only (their
# sources would be built into this library too)
foreach(_l frank_platform frank_audio frank_video frank_input)
    target_include_directories(duke PRIVATE $<TARGET_PROPERTY:${_l},INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(duke PRIVATE $<TARGET_PROPERTY:${_l},INTERFACE_COMPILE_DEFINITIONS>)
endforeach()
# frank-duke: the renderer's span loops (a-c.c) unrolled: they are 40% of a frame
set_source_files_properties(${DUKE}/jfbuild/src/a-c.c PROPERTIES COMPILE_OPTIONS "-O3;-funroll-loops")

# Music: Apogee's AL_MIDI + GM timbre bank (GPL-2.0-or-later, from Chocolate
# Blood) on emu8950 (MIT, from murmduke32), driven by opl_frank.c. Its own
# library: the Apogee headers (sndcards.h, ...) clash with jfaudiolib's.
add_library(opl STATIC
    ${REPO_ROOT}/third_party/apogee_opl/al_midi.c
    ${REPO_ROOT}/third_party/apogee_opl/ll_man.c
    ${REPO_ROOT}/third_party/apogee_opl/gmtimbre.c
    ${REPO_ROOT}/third_party/emu8950/emu8950.c
    ${REPO_ROOT}/src/game/opl_frank.c)
target_include_directories(opl PRIVATE
    ${REPO_ROOT}/third_party/apogee_opl ${REPO_ROOT}/third_party/emu8950
    ${DUKE}/jfaudiolib/src ${REPO_ROOT}/src/game)
target_compile_definitions(opl PRIVATE
    USE_EMU8950_OPL=1 EMU8950_STATIC_INSTANCE=1 EMU8950_NO_TIMER=1 EMU8950_NO_RATECONV=1 EMU8950_SLOT_RENDER=0)
target_compile_options(opl PRIVATE -O2 -Wno-unused -Wno-sign-compare)
# the Fruit Jam (PIO-USB, the USB console and SDIO) and FRANK Z0 (PIO-USB,
# the USB console, PIO HDMI): no SRAM for emu8950's 8 KB wave table map; the
# waves from the log-sine table instead
if(FRANK_BOARD MATCHES "^(AF|FZ)$")
    target_compile_definitions(opl PRIVATE EMU8950_NO_WAVE_TABLE_MAP=1)
endif()
target_link_libraries(opl PUBLIC pico_stdlib)
target_link_libraries(duke PUBLIC opl)
