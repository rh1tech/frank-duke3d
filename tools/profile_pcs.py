#!/usr/bin/env python3
# frank-duke3d — PC samples of a core over SWD (non-halting, as
# profile.py), mapped to source lines within the given functions.
#   PROBE=... tools/profile_pcs.py <elf> <samples> <core> func [func...]
import collections, os, re, subprocess, sys
elf, n, core, funcs = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4:]
cmds = ['-c', 'adapter serial ' + os.environ.get('PROBE', 'E6616407E335BB29'), '-c', 'adapter speed 1000',
        '-c', 'init', '-c', f'targets rp2350.cm{core}']
for _ in range(n):
    cmds += ['-c', 'echo p:[capture {mdw 0xe000101c 1}]']
cmds += ['-c', 'exit']
out = subprocess.run(['openocd', '-f', 'interface/cmsis-dap.cfg', '-f', 'target/rp2350.cfg'] + cmds,
                     capture_output=True, text=True).stderr
pcs = [int(m, 16) & ~1 for m in re.findall(r'^p:0x[0-9a-f]+: ([0-9a-f]+)', out, re.M)]
if os.environ.get('PCS_OUT'):   # frank-duke: the raw samples, one hex PC a line
    open(os.environ['PCS_OUT'], 'w').write(''.join('%08x\n' % pc for pc in pcs))
flash = sum(1 for pc in pcs if 0x10000000 <= pc < 0x11000000)
print(f'{100.0 * flash / max(len(pcs), 1):5.1f}%  (code in flash)')
syms = {}
for line in subprocess.run(['arm-none-eabi-nm', '-S', elf], capture_output=True, text=True).stdout.splitlines():
    p = line.split()
    if len(p) == 4 and p[3] in funcs:
        syms[p[3]] = (int(p[0], 16), int(p[1], 16))
allsyms = []
for line in subprocess.run(['arm-none-eabi-nm', '-n', '-S', '--defined-only', elf], capture_output=True, text=True).stdout.splitlines():
    p = line.split()
    if len(p) == 4 and p[2] in 'tTwW':
        allsyms.append((int(p[0], 16), int(p[1], 16), p[3]))
import bisect
starts = [s[0] for s in allsyms]
def name(pc):
    i = bisect.bisect_right(starts, pc) - 1
    return allsyms[i][2] if i >= 0 and pc < allsyms[i][0] + max(allsyms[i][1], 2) else '?'
top = collections.Counter(name(pc) for pc in pcs)
for f, k in top.most_common(int(os.environ.get('TOP', '25'))):
    print(f'{100.0 * k / len(pcs):5.1f}%  {f}')
for f, (a, sz) in syms.items():
    c = collections.Counter(pc for pc in pcs if a <= pc < a + sz)
    tot = sum(c.values())
    print(f'== {f}: {tot} of {len(pcs)} samples')
    lines = collections.Counter()
    addrs = list(c)
    if addrs:
        r = subprocess.run(['arm-none-eabi-addr2line', '-e', elf] + [hex(x) for x in addrs], capture_output=True, text=True).stdout.splitlines()
        r = [l.split(' (discriminator')[0] for l in r]
        for x, l in zip(addrs, r):
            lines[l.split('/')[-1]] += c[x]
    for l, k in lines.most_common(8):
        print(f'  {k:5d}  {l}')
