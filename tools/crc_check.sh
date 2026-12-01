#!/usr/bin/env bash
# crc_check.sh DEMO... — play each demo on the board and on the Mac
# reference build (fixed ticks) and compare every frame's CRC.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -u
cd "$(dirname "$0")/.."
B=$PWD/build; mkdir -p $B/bench
for d in "$@"; do
    tools/host_ref.sh demo $d.dmo $B/crc_host_$d.log >/dev/null
    timeout 300 python3 tools/board_demo.py $B/bench/crc_board_$d.log "ticks=4|crc=1|args=-d$d.dmo" >/dev/null
    python3 - $B/crc_host_$d.log $B/bench/crc_board_$d.log $d <<'PY'
import re, sys
h = re.findall(r'frame \d+ crc ([0-9a-f]{8})', open(sys.argv[1], errors='replace').read())
b = re.findall(r'frame \d+ crc ([0-9a-f]{8})', open(sys.argv[2], errors='replace').read())
n = min(len(h), len(b))
d = [i for i in range(n) if h[i] != b[i]]
print(f'{sys.argv[3]}: {n} frames compared, {len(d)} differ' + (f' (frames {d[0]}-{d[-1]})' if d else ''))
PY
done
