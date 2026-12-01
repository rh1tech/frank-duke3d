#!/usr/bin/env bash
# sd_put.sh <local file> <sd path> — copy a file (64 KB at most) onto the
# microSD without removing the card: SWD writes it into the firmware's
# staging buffer in PSRAM (frank_sd_stage, its uncached address from the
# ELF: ELF=, default build/m2-uart's), the console's `sdput` saves it. The
# firmware must be running.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
source "$HERE/bench.conf"
f="${1:?usage: sd_put.sh file sdpath}"; dst="${2:?usage: sd_put.sh file sdpath}"
size=$(stat -f %z "$f")
elf=${ELF:-$(ls $HERE/../build/m2-uart/m2_frank-duke3d_*.elf | head -1)}
stage=$(arm-none-eabi-nm "$elf" | awk '$3 == "frank_sd_stage" {print $1}')
[ -n "$stage" ] || { echo "sd_put.sh: no frank_sd_stage in $elf" >&2; exit 1; }
stage=$(printf "0x%08x" $(( 0x$stage - 0x11000000 + 0x15000000 )))   # uncached
[ "$size" -le 65536 ] || { echo "sd_put.sh: $f is over 64 KB" >&2; exit 1; }
log="$(openocd -f interface/cmsis-dap.cfg -c "adapter serial $MASTER_PROBE" \
     -c "adapter speed $MASTER_SWD_KHZ" -f target/rp2350.cfg -c init \
     -c "load_image $f $stage bin" -c exit 2>&1)" || true
grep -q "downloaded" <<<"$log" || { echo "$log" | tail -5; exit 1; }
python3 "$HERE/uart.py" master send "sdput $size $dst\r" --seconds 10 \
    --until "^OK|^ERR" | grep -E "sdput:|ERR"
echo "local crc $(python3 -c "import zlib,sys; print('%08x' % zlib.crc32(open(sys.argv[1],'rb').read()))" "$f") (must match)"
