#!/usr/bin/env bash
# bench_all.sh TAG — the four benchmark demos on the board (fixed ticks,
# sound and music on), one fresh start each: build/bench/TAG_<demo>.log,
# and one line of fps per demo.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -u
cd "$(dirname "$0")/.."
tag=${1:?usage: bench_all.sh TAG}
mkdir -p build/bench
line="$tag"
# the first start after a flash runs slow (bench1 105 instead of 119 fps): a
# throwaway run first (WARM=0: none)
[ "${WARM:-1}" = 0 ] || timeout 300 python3 tools/board_demo.py build/bench/${tag}_warm.log "ticks=4|args=-dspin2.dmo" >/dev/null
for d in ${DEMOS:-bench1 spin1 spin2 spin3}; do
    r=$(timeout 300 python3 tools/board_demo.py build/bench/${tag}_$d.log "ticks=4|args=-d$d.dmo${EXTRA:+|$EXTRA}")
    fps=$(echo "$r" | sed -n 's/.*= \([0-9.]*\) fps.*/\1/p')
    line="$line  $d ${fps:-?}"
done
echo "$line" | tee -a build/bench/results.txt
