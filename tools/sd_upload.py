#!/usr/bin/env python3
# frank-duke3d — copy files to the board's microSD over its USB
# console (the development build's "puthex"): tools/sd_upload.py FILE... DIR
# e.g. tools/sd_upload.py gamedata/atomic/spin*.dmo /duke3d
# SPDX-License-Identifier: GPL-2.0-or-later
import glob, os, sys, time, zlib, serial
files, dest = sys.argv[1:-1], sys.argv[-1]
s = serial.Serial(glob.glob('/dev/cu.usbmodem2131*')[0], 115200, timeout=0.5)
for path in files:
    data = open(path, 'rb').read()
    remote = dest.rstrip('/') + '/' + os.path.basename(path)
    s.reset_input_buffer()
    s.write(f'puthex {len(data)} {remote}\r\n'.encode())
    out = b''; t = time.time()
    while b'READY' not in out and time.time() - t < 5: out += s.read(256)
    if b'READY' not in out: sys.exit(f'{remote}: no answer')
    hexd = data.hex().encode()
    for i in range(0, len(hexd), 4096):
        s.write(hexd[i:i + 4096]); s.flush()
    out = b''; t = time.time()
    while b'crc' not in out and time.time() - t < 20: out += s.read(256)
    want = '%08x' % (zlib.crc32(data) & 0xffffffff)
    line = [l for l in out.decode('latin-1').splitlines() if 'puthex:' in l]
    ok = line and want in line[0]
    print(f'{remote}: {len(data)} bytes, {"ok" if ok else "FAILED " + str(line)}')
