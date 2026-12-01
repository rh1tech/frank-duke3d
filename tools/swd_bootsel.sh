#!/bin/bash
# frank-duke3d — a board into BOOTSEL over SWD (from frank-war2)
# https://github.com/rh1tech/frank-duke3d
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
# last resort for a hung board with no console: over SWD
# (the debug probe), halt it, load tools/swd_bootsel into SRAM and run it.
# It goes to BOOTSEL; nothing is written to flash. Then ./flash.sh works.
# PROBE: the master's Debug Probe (default E6616407E335BB29, tools/bench.conf)
set -e
cd "$(dirname "$0")/.."
[ -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ] || export PICO_SDK_PATH=$HOME/pico/pico-sdk
B=build/swd_bootsel
[ -f $B/swd_bootsel.elf ] || { cmake -S tools/swd_bootsel -B $B -G Ninja >/dev/null && ninja -C $B >/dev/null; }
ENTRY=$(arm-none-eabi-readelf -h $B/swd_bootsel.elf | awk '/Entry point/ {print $4}')
# 1 MHz: with HSTX running, faster SWD corrupts writes (frank-quake2)
openocd -f interface/cmsis-dap.cfg -c "adapter serial ${PROBE:-E6616407E335BB29}" -c "adapter speed 1000" -f target/rp2350.cfg \
    -c init -c "reset halt" -c "load_image $B/swd_bootsel.elf" -c "reg pc $ENTRY" \
    -c "reg msp 0x20082000" -c "resume" -c exit 2>&1 | grep -iE "error|halted|downloaded" | head -5
for _ in $(seq 1 30); do picotool info >/dev/null 2>&1 && { echo "in BOOTSEL"; exit 0; }; sleep 1; done
echo "not in BOOTSEL"; exit 1
