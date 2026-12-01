# FRANK War2 — Warcraft II for the FRANK boards (RP2350)
# https://github.com/rh1tech/frank-war2
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>, https://rh1.tech
#
# This program is free software: you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation, either version 3 of the License, or (at your option)
# any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
# file for details.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#
# RAM-only "go to BOOTSEL" image (tools/swd_bootsel.sh)
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../common/boards)
set(PICO_BOARD frank_next_master)
set(PICO_PLATFORM rp2350)
include(${CMAKE_CURRENT_LIST_DIR}/../../pico_sdk_import.cmake)
project(swd_bootsel C CXX ASM)
pico_sdk_init()
add_executable(swd_bootsel main.c)
target_link_libraries(swd_bootsel pico_stdlib)
pico_set_binary_type(swd_bootsel no_flash)
