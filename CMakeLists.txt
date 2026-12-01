# frank-duke3d — Duke Nukem 3D on one RP2350, on frank-sdk.
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
#
# ./build.sh [BOARD]  (BOARD: M2, the default; NA, NB FRANK Next; C2 Core 2)
#
# One build per board: the console on the debug probe's UART, the native USB
# port the keyboard/mouse/gamepad host (as frank-xcom). A bench build with the
# console on the native USB instead: -DFRANK_CONSOLE=usb (no USB input then).
cmake_minimum_required(VERSION 3.19)

set(DUKE_BOARDS M2 NA NB C2)
set(FRANK_BOARD "M2" CACHE STRING "Board: ${DUKE_BOARDS}")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
if(NOT FRANK_BOARD IN_LIST DUKE_BOARDS)
    message(FATAL_ERROR "frank-duke3d: FRANK_BOARD must be one of ${DUKE_BOARDS}")
endif()
# the console on the UART (M2, C2: GPIO0/1 on the probe; the Next: GPIO46,
# transmit only), the native port the USB host
if(NOT DEFINED FRANK_CONSOLE)
    set(FRANK_CONSOLE uart CACHE STRING "Console: uart (the probe) or usb (no USB input)")
endif()
if(NOT DEFINED FRANK_USB_HOST)
    if(FRANK_CONSOLE STREQUAL "usb")
        set(FRANK_USB_HOST none CACHE STRING "USB host: native or none")
    else()
        set(FRANK_USB_HOST native CACHE STRING "USB host: native or none")
    endif()
endif()
if(NOT FRANK_SDK)
    set(FRANK_SDK ${CMAKE_CURRENT_LIST_DIR}/frank-sdk)
endif()
include(${FRANK_SDK}/cmake/board.cmake)
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(frank-duke3d C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_subdirectory(${FRANK_SDK_DIR} frank-sdk)

# version.txt holds "MAJOR MINOR" (release.sh writes it): "1 1" is 1.01
file(READ ${CMAKE_CURRENT_LIST_DIR}/version.txt FRANK_VERSION_RAW)
string(STRIP "${FRANK_VERSION_RAW}" FRANK_VERSION_RAW)
string(REGEX REPLACE "[ \t]+" ";" FRANK_VERSION_PARTS "${FRANK_VERSION_RAW}")
list(GET FRANK_VERSION_PARTS 0 FRANK_VERSION_MAJOR)
list(GET FRANK_VERSION_PARTS 1 FRANK_VERSION_MINOR)
math(EXPR FRANK_VERSION_MINOR "${FRANK_VERSION_MINOR}")
if(FRANK_VERSION_MINOR LESS 10)
    set(FRANK_VERSION "${FRANK_VERSION_MAJOR}.0${FRANK_VERSION_MINOR}")
else()
    set(FRANK_VERSION "${FRANK_VERSION_MAJOR}.${FRANK_VERSION_MINOR}")
endif()
message(STATUS "frank-duke3d ${FRANK_VERSION} for ${FRANK_BOARD} (${FRANK_BOARD_NAME})")

# what the game and the board code share
set(FRANK_DEFINITIONS
    PICO_MALLOC_PANIC=0    # the game's resource cache purges when malloc fails
    FRANK_SRAM_SMALL=0)    # every allocation in PSRAM: the SRAM is the renderer's
include(${CMAKE_CURRENT_LIST_DIR}/duke.cmake)

# The sound ring (frank-sdk, frames, a power of two): 82 ms at 49.7 kHz. The
# Next's SDIO driver runs from SRAM (memmap_duke.ld) and leaves no room for
# it: half there, 41 ms (core 1 mixes all the time, so it stays full).
if(FRANK_BOARD MATCHES "^(NA|NB)$")
    set(DUKE_AUDIO_RING 2048)
else()
    set(DUKE_AUDIO_RING 4096)
endif()

add_executable(frank-duke3d
    src/main.c
    src/console.c
    src/display.c
    src/shell.c
    src/settings.c
    src/font6x8.c
    src/game/sys_fatfs.c)
target_include_directories(frank-duke3d PRIVATE src src/game)
target_compile_definitions(frank-duke3d PRIVATE ${FRANK_DEFINITIONS}
    FRANK_DUKE_VERSION="${FRANK_VERSION}" FRANK_BOARD_NAME="${FRANK_BOARD_NAME}" FRANK_BOARD_ID="${FRANK_BOARD}"
    PICO_HEAP_SIZE=0       # frank-duke: no 2 KB .heap reserved in SRAM (the heap is PSRAM's)
    # the microSD over SPI: clk_peri 126 MHz / 4 = 31.5 MHz, as Duke's own
    # driver ran it (frank-sdk's default, 30, gives 21 MHz)
    SDCARD_CLK_FAST_MHZ=40
    # sound: MultiVoc mixes on core 1 a division at a time into one ring
    # (I2S or HDMI, the same memory)
    FRANK_AUDIO_RING=${DUKE_AUDIO_RING}
    FRANK_HDMI_AUDIO_RING=${DUKE_AUDIO_RING}
    # core 1: the video interrupt, the mixer (MultiVoc, the MIDI sequencer,
    # AL_MIDI, emu8950); 4 KB of SCRATCH_X before the SDK
    FRANK_CORE1_STACK=8192)
target_compile_options(frank-duke3d PRIVATE -O2 -Wall -Wno-unused-parameter -Wno-unused-function)
target_link_libraries(frank-duke3d duke
    pico_stdlib pico_multicore hardware_dma hardware_pio hardware_sync
    frank_video frank_audio frank_storage frank_input)
frank_firmware(frank-duke3d NAME frank-duke3d)
# the game's memory map (memmap_duke.ld: frank-sdk's with the renderer's hot
# code and tables in SRAM, the game's data in PSRAM)
pico_set_linker_script(frank-duke3d ${CMAKE_CURRENT_LIST_DIR}/memmap_duke.ld)
set_property(TARGET frank-duke3d APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/memmap_duke.ld)
