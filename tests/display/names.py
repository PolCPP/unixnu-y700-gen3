#!/usr/bin/env python3
"""names.py NAME... - our graphics driver's functions in ws/out/samples/NAME.txt, named from the linker's map: own time, and time with callees (main thread)"""
import re, os, sys, bisect, subprocess
os.chdir(os.path.expanduser('~/unixnu-tb321fu')); syms = []
for l in open('ws/nmbuild/out/metal/NativeAdrenoMetal.map', errors='replace'):
    m = re.match(r'^0x([0-9A-F]+)\t0x([0-9A-F]+)\t\[ *\d+\] (.*)$', l)
    if m and not m[3].startswith('literal string'): syms.append((int(m[1], 16), int(m[2], 16), m[3]))
syms.sort(); keys = [s[0] for s in syms]
def name(off):
    i = bisect.bisect_right(keys, off) - 1
    return syms[i][2] if i >= 0 else hex(off)
own, incl, busy = {}, {}, 0
for n in sys.argv[1:]:
    L = open(f'ws/out/samples/{n}.txt', errors='replace').read().split('\n'); rows = []
    i = next(k for k, l in enumerate(L) if 'ws_main_thread' in l)
    for l in L[i + 1:]:
        m = re.match(r'^([ +!:|]*)(\d+) (.*)$', l)
        if not m or re.match(r'^ {4}\d+ Thread', l): break
        t = m[3]; q = re.search(r'\(in NativeAdrenoMetal\)\s+(?:load address )?.*?\+ (0x[0-9a-f]+|[\d,.]+)', t)
        a = re.search(r'\[0x([0-9a-f]+)', t)
        base = int(re.search(r'0x([0-9a-f]+) - .*NativeAdrenoMetal \(', '\n'.join(L[-900:]))[1], 16) if not rows else base
        f = name(int(a[1], 16) - base) if 'in NativeAdrenoMetal)' in t and a else re.sub(r'\s+\(in ([^)]+)\).*', r' [\1]', t)
        rows.append((len(m[1]), int(m[2]), f, 'in NativeAdrenoMetal)' in t))
    busy += int(L[i].split()[0]); stack = []
    for k, (d, c, f, ours) in enumerate(rows):
        while stack and stack[-1][0] >= d: stack.pop()
        inside = any(s[2] for s in stack); kids = 0
        for r in rows[k + 1:]:
            if r[0] <= d: break
            if r[0] == d + 2: kids += r[1]
        if 'mach_msg' in f: busy -= c - kids
        if (ours or inside) and c > kids: own[f] = own.get(f, 0) + c - kids
        if ours and f not in [s[1] for s in stack]: incl[f] = incl.get(f, 0) + c
        stack.append((d, f, ours))
def show(t, d, k):
    print(t); N = sorted(d.items(), key=lambda x: -x[1])[:k]
    out = subprocess.run(['c++filt'], input='\n'.join(re.sub(r'^__R', '_R', a) for a, _ in N), text=True, capture_output=True).stdout.split('\n')
    for (a, b), o in zip(N, out): print(f'{100 * b / busy:5.1f}%  {o[:135]}')
print(busy, 'busy samples'); show('with callees', incl, 45); show('own (and libraries called from the driver)', own, 40)
