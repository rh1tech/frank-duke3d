#!/usr/bin/env bash
# build_matrix.sh [jobs] — every release variant (frank-idtech1's boards and
# outputs) into build/<board>-<options>, three builds at once; a line per
# variant: ok/FAILED, its image, the SRAM left after .bss.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
cd "$(dirname "$0")/.."
source tools/release_matrix.sh
jobs=${1:-3}
run() {
    set -- $1
    local b=$1 out=$2 oc=$3 be=${4:-}
    local args=(-DFRANK_VIDEO_OUT=$out -DDUKE_OVERCLOCK=$oc)
    [ -n "$be" ] && args+=(-DFRANK_VGA_BACKEND=$be)
    if r=$(./build.sh "$b" "${args[@]}" 2>&1 | tail -1) && [[ "$r" == *uf2:* ]]; then
        local elf=${r%%.uf2:*}.elf
        local sl=$(arm-none-eabi-nm "$elf" | awk '$3=="__StackLimit"{print $1}')
        local be=$(arm-none-eabi-nm "$elf" | awk '$3=="__bss_end__"{print $1}')
        local left=$(( 16#$sl - 16#$be ))
        echo "ok     $b $out $oc $be  $(basename ${r%%:*})  sram left $left"
    else
        echo "FAILED $b $out $oc $be  $(echo "$r" | tail -1)"
    fi
}
export -f run
printf '%s\n' "${DUKE_CONFIGS[@]}" | xargs -P "$jobs" -I{} bash -c 'run "{}"'
