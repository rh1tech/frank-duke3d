#!/usr/bin/env bash
# profile_demo.sh DEMO [samples] [func...] — start DEMO on the board (fixed
# ticks), wait until it plays, then sample core 0's PC over SWD
# (profile_pcs.py) while it runs round and round. ELF= another image than
# build/m2-uart's (./build.sh M2 -DFRANK_CONSOLE=uart).
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -u
cd "$(dirname "$0")/.."
demo=${1:?usage: profile_demo.sh DEMO [samples] [func...]}; n=${2:-3000}; shift; shift || true
python3 - "$demo" <<'PY'
import os, serial, sys, time
sys.path.insert(0, 'tools'); import uart
def port():
    dev = os.environ.get('CONSOLE') or uart.tty_for(uart.conf()['MASTER_PROBE'])
    while True:
        try: return serial.Serial(dev, 115200, timeout=0.2)
        except Exception: time.sleep(0.2)
s = port()
s.write(f'\r\ncfg set ticks=4|args=-d{sys.argv[1]}.dmo\r\n'.encode()); s.flush(); time.sleep(1)
s.write(b'reboot\r\n'); s.flush(); time.sleep(0.5); s.close(); time.sleep(2)
s = port(); out = b''; t = time.time()
while b'demo ' + sys.argv[1].encode() + b'.dmo: start' not in out and time.time() - t < 90:
    try: out += s.read(4096)
    except Exception: s = port()
s.close()
PY
sleep 3
python3 tools/profile_pcs.py "${ELF:-$(ls build/m2-uart/m2_frank-duke3d_*.elf | head -1)}" "$n" 0 "$@"
