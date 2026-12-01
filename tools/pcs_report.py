#!/usr/bin/env python3
# frank-duke3d — PC samples saved by profile_pcs.py (PCS_OUT) against an ELF:
#   pcs_report.py ELF PCS... [--sram-cold]  functions by share, code in flash;
#   --sram-cold: the SRAM functions with no sample, by size (flash candidates)
# SPDX-License-Identifier: GPL-2.0-or-later
import bisect, collections, subprocess, sys
args = [a for a in sys.argv[1:] if not a.startswith('--')]
elf, files = args[0], args[1:]
pcs = [int(l, 16) for f in files for l in open(f) if l.strip()]
syms = []
for line in subprocess.run(['arm-none-eabi-nm', '-n', '-S', '--defined-only', elf], capture_output=True, text=True).stdout.splitlines():
    p = line.split()
    if len(p) == 4 and p[2] in 'tTwW':
        syms.append((int(p[0], 16), int(p[1], 16), p[3]))
st = [s[0] for s in syms]
def name(pc):
    i = bisect.bisect_right(st, pc) - 1
    return syms[i][2] if i >= 0 and pc < syms[i][0] + max(syms[i][1], 2) else '?'
c = collections.Counter(name(pc) for pc in pcs)
fl = collections.Counter(name(pc) for pc in pcs if 0x10000000 <= pc < 0x11000000)
n = len(pcs)
if '--sram-cold' in sys.argv:
    cold = sorted(((sz, nm) for a, sz, nm in syms if 0x20000000 <= a < 0x20080000 and c[nm] == 0), reverse=True)
    for sz, nm in cold[:60]: print(sz, nm)
    sys.exit()
print(f'{n} samples, {100.0 * sum(fl.values()) / n:.1f}% in flash')
for f, k in c.most_common(30): print(f'{100.0 * k / n:5.1f}%  {f}')
print('-- in flash:')
for f, k in fl.most_common(25): print(f'{100.0 * k / n:5.2f}%  {f}')
