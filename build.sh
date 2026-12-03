#!/usr/bin/env bash
# build.sh — build the firmware (frank-sdk) for one board.
#   ./build.sh [BOARD] [cmake options...]
#   BOARD: M1 M2 NA NB FZ FN Z0 PC TW AF OL (default M2)
#   e.g. ./build.sh M2 -DFRANK_VIDEO_OUT=vga -DFRANK_VGA_BACKEND=pio
#        ./build.sh M2 -DFRANK_VIDEO_OUT=composite
#        ./build.sh M2 -DDUKE_OVERCLOCK=OFF        (378 MHz)
#        ./build.sh M2 -DFRANK_CONSOLE=uart        (the bench: the console on the probe)
# Output: build/<board>[-<option values>]/<board>_frank-duke3d_<output>_<MHz>.uf2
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
# a directory per variant: the board and the values of the options given
DIR=build/$b
for a in "$@"; do
    case "$a" in -D*=*) v=${a#*=}; DIR=$DIR-$(echo "$v" | tr A-Z a-z) ;; esac
done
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
# the image this configuration links (build.ninja names it; an older
# configuration's image may still be in the directory)
elf=$DIR/$(grep -o "${b}_frank-duke3d_[a-z0-9]*_[0-9]*\.elf" $DIR/build.ninja | head -1)
test -f "$elf"
arm-none-eabi-size "$elf" | tail -1 | \
    awk -v e="${elf%.elf}.uf2" '{printf "%s: text %d  data %d  bss %d\n", e, $1, $2, $3}'
