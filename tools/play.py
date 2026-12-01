#!/usr/bin/env python3
# frank-duke3d — play a level on the board from the console: start
# it in real time (frank.cfg), walk, turn and fire with injected keys, print
# the fps every 2 s and grab HDMI frames (tools/cap_frame.sh) along the way.
#   tools/play.py LEVEL OUTDIR [script]
# script: comma-separated steps, each <keys>:<seconds>[:shot], keys among
#   up down left right fire open jump run (joined with +), or "wait";
#   or type=<letters> (the letters: a cheat such as dnkroz, typed in play).
# SPDX-License-Identifier: GPL-2.0-or-later
import glob, os, re, serial, subprocess, sys, threading, time

KEYS = {'up': 'c8', 'down': 'd0', 'left': 'cb', 'right': 'cd', 'fire': '1d',
        'open': '39', 'jump': '1e', 'run': '2a'}
level, outdir = sys.argv[1], sys.argv[2]
script = sys.argv[3] if len(sys.argv) > 3 else \
    'wait:2:shot,up:3,right:0.6,up:3:shot,fire:1,left:1.2,up+run:3:shot,right:2,up:2:shot,fire+up:2,left:0.5,up:3:shot'
os.makedirs(outdir, exist_ok=True)
here = os.path.dirname(os.path.abspath(__file__))

def port():
    for _ in range(80):
        for p in glob.glob('/dev/cu.usbmodem2131*'):
            try:
                return serial.Serial(p, 115200, timeout=0.2)
            except Exception:
                pass
        time.sleep(0.5)
    sys.exit('no console')

for attempt in range(10):
    try:
        s = port()
        s.write(f'\r\ncfg set args=-v1 -l{level} -s2\r\n'.encode())
        time.sleep(1)
        s.write(b'reboot\r\n')
        s.flush()   # drained before the close, or macOS drops what the busy board has not taken
        time.sleep(0.5)
        s.close()
        break
    except Exception:
        time.sleep(2)
# the restart: the console goes away, then comes back
t0 = time.time()
while glob.glob('/dev/cu.usbmodem2131*') and time.time() - t0 < 10:
    time.sleep(0.2)
time.sleep(1)
s = port()
log = open(os.path.join(outdir, f'play{level}.log'), 'wb')
fps = []
stop = False
def reader():
    buf = b''
    while not stop:
        try:
            d = s.read(4096)
        except Exception:
            continue
        log.write(d)
        buf += d
        while b'\n' in buf:
            line, buf = buf.split(b'\n', 1)
            m = re.search(rb'fps: game ([\d.]+)', line)
            if m:
                fps.append(float(m.group(1)))
                print(line.decode(errors='replace').strip(), flush=True)
threading.Thread(target=reader, daemon=True).start()

def cmd(c):
    global s
    for _ in range(3):
        try:
            s.write(c.encode() + b'\r\n')
            break
        except Exception:
            time.sleep(1)
            s = port()
    time.sleep(0.05)

# wait for the level: the console prints the level load, then give it time
time.sleep(14)
cmd('stat')
shot = 0
LETTERS = dict(zip('abcdefghijklmnopqrstuvwxyz', '1e 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 2d 15 2c'.split()))
for step in script.split(','):
    if step.startswith('type='):   # a cheat: Duke reads the letters as they are typed
        for k in [LETTERS[c] for c in step[5:]]:
            cmd(f'key {k} tap')
            time.sleep(0.15)
        time.sleep(0.5)
        continue
    parts = step.split(':')
    keys, secs = parts[0], float(parts[1])
    held = [] if keys == 'wait' else [KEYS[k] for k in keys.split('+')]
    for k in held:
        cmd(f'key {k} down')
    t = time.time()
    if len(parts) > 2:
        time.sleep(min(secs / 2, 1.0))
        shot += 1
        subprocess.run([os.path.join(here, 'cap_frame.sh'), os.path.join(outdir, f'l{level}_{shot}.png')],
                       capture_output=True)
    time.sleep(max(0, secs - (time.time() - t)))
    for k in held:
        cmd(f'key {k} up')
time.sleep(2)
cmd('stat off')
time.sleep(0.5)
stop = True
if fps:
    print(f'level {level}: fps min {min(fps):.1f} avg {sum(fps)/len(fps):.1f} max {max(fps):.1f} ({len(fps)} samples)')
