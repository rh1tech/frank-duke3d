#!/usr/bin/env python3
# frank-duke3d — who calls a hot leaf: halting PC+LR samples of a core
# over SWD; for the samples inside the given functions, the callers (LR).
#   PROBE=... tools/profile_lr.py <elf> <samples> <core> func [func...]
# SPDX-License-Identifier: GPL-2.0-or-later
import bisect, collections, os, re, subprocess, sys
elf, n, core, funcs = sys.argv[1], int(sys.argv[2]), sys.argv[3], set(sys.argv[4:])
cmds = ['-c', 'adapter serial ' + os.environ.get('PROBE', 'E6616407E335BB29'), '-c', 'adapter speed 4000',
        '-c', f'set USE_CORE {core}']
init = ['-c', 'init']
cmds += init
for _ in range(n):
    cmds += ['-c', 'halt', '-c', 'echo s:[get_reg {pc lr}]', '-c', 'resume', '-c', 'sleep 7']
cmds += ['-c', 'exit']
out = subprocess.run(['openocd', '-f', 'interface/cmsis-dap.cfg'] + cmds[:6] + ['-f', 'target/rp2350.cfg'] + cmds[6:],
                     capture_output=True, text=True).stderr
samples = [(int(a, 16) & ~1, int(b, 16) & ~1) for a, b in
           re.findall(r'^s:pc (0x[0-9a-f]+)\s+lr (0x[0-9a-f]+)', out, re.M)]
allsyms = []
for line in subprocess.run(['arm-none-eabi-nm', '-n', '-S', '--defined-only', elf], capture_output=True, text=True).stdout.splitlines():
    p = line.split()
    if len(p) == 4 and p[2] in 'tTwW':
        allsyms.append((int(p[0], 16), int(p[1], 16), p[3]))
starts = [s[0] for s in allsyms]
def name(pc):
    i = bisect.bisect_right(starts, pc) - 1
    return allsyms[i][2] if i >= 0 and pc < allsyms[i][0] + max(allsyms[i][1], 2) else '?'
print(f'{len(samples)} samples')
for f, k in collections.Counter(name(pc) for pc, _ in samples).most_common(int(os.environ.get('TOP', '12'))):
    print(f'{100.0 * k / len(samples):5.1f}%  {f}')
callers = collections.Counter()
for pc, lr in samples:
    if name(pc) in funcs:
        callers[(name(pc), lr)] += 1
lines = {}
if callers:
    addrs = sorted({lr for _, lr in callers})
    for a in addrs:
        r = subprocess.run(['arm-none-eabi-addr2line', '-f', '-e', elf, hex(a - 2)], capture_output=True, text=True).stdout.splitlines()
        lines[a] = (r[0] + ' ' + r[1].split('/')[-1]) if len(r) >= 2 else hex(a)
for (f, lr), k in callers.most_common(20):
    print(f'{k:5d}  {f:16s} <- {lines.get(lr, hex(lr))}')
