#!/usr/bin/env python3
# frank-duke3d — run a demo on the board from a fresh start and keep
# its console output: frank.cfg is set over the console (the debug probe's
# UART, bench.conf MASTER_PROBE; CONSOLE=/dev/... for another port), the
# board restarted, and the output kept until "demo <name>: N frames ... fps".
#   tools/board_demo.py LOG "cfg lines separated by |"
# SPDX-License-Identifier: GPL-2.0-or-later
import os, re, serial, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uart

def port(wait=60):
    dev = os.environ.get('CONSOLE') or uart.tty_for(uart.conf()['MASTER_PROBE'])
    t = time.time()
    while time.time() - t < wait:
        try:
            return serial.Serial(dev, 115200, timeout=0.2)
        except Exception:
            time.sleep(0.2)
    sys.exit('no console')

log, cfg = sys.argv[1], sys.argv[2]
s = port()
s.write(b'\r\ncfg set ' + cfg.encode() + b'\r\n')
s.flush()
time.sleep(1)
s.write(b'reboot\r\n')
s.flush()   # drained before the close, or macOS drops what the busy board has not taken
time.sleep(0.5)
s.close()
time.sleep(2)
s = port()
out = b''
t = time.time()
while time.time() - t < 240:
    try:
        out += s.read(65536)
    except Exception:
        s = port()
    if re.search(rb'demo \S+: \d+ frames[^\r\n]*fps', out) or re.search(rb'HardFault|panic|Out of memory', out):
        time.sleep(0.3)
        break
open(log, 'wb').write(out)
m = re.findall(rb'demo \S+: \d+ frames[^\r\n]*', out)
print(m[-1].decode() if m else 'no demo result')
