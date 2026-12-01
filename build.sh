#!/usr/bin/env bash
# build.sh — build the firmware (frank-sdk) for one board.
#   ./build.sh [BOARD] [cmake options...]   BOARD: M2 (default), NA, NB, C2
#   e.g. ./build.sh M2 -DFRANK_CONSOLE=usb  (the console on the native USB, no USB input)
# Output: build/<board>/<board>_frank-duke3d.uf2 (build/<board>-usb with the USB console)
# FRANK_SDK=<dir> builds against another frank-sdk checkout than ./frank-sdk.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")"
# The shell may export a stale PICO_SDK_PATH; use it only if it exists.
[ -d "${PICO_SDK_PATH:-}" ] || PICO_SDK_PATH="$HOME/pico/pico-sdk"
export PICO_SDK_PATH
BOARD=$(echo "${1:-M2}" | tr a-z A-Z)
[ $# -gt 0 ] && shift
b=$(echo "$BOARD" | tr A-Z a-z)
DIR=build/$b
case " $* " in *FRANK_CONSOLE=usb*) DIR=build/$b-usb ;; esac
[ -f $DIR/build.ninja ] || \
    cmake -S . -B $DIR -G Ninja -DCMAKE_BUILD_TYPE=Release -DFRANK_BOARD=$BOARD \
        ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK} "$@" >/dev/null
# frank-duke: a failed build stops here (the filter below used to hide it,
# and the old ELF's size was printed as if it were new)
if ! cmake --build $DIR > $DIR/build.log 2>&1; then
    grep -E "error|FAILED|overflow|undefined" $DIR/build.log | grep -v "^/opt\|^/Applications" | head -30
    echo "build failed: $DIR/build.log" >&2; exit 1
fi
grep -E "warning:" $DIR/build.log | grep -v "NO_ADLIB_DETECTION\|Wno-pointer-sign" || true
elf=$DIR/${b}_frank-duke3d.elf
test -f $elf
arm-none-eabi-size $elf | tail -1 | \
    awk -v d=$DIR '{printf "%s: text %d  data %d  bss %d\n", d, $1, $2, $3}'
