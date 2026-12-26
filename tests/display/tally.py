#!/usr/bin/env python3
"""tally.py NAME... - from ws/out/samples/NAME.txt: where WindowServer's main thread spent its time, by library, and by what our driver was asked for"""
import re, os, sys
for n in sys.argv[1:]:
    L = open(os.path.expanduser(f'~/unixnu-tb321fu/ws/out/samples/{n}.txt'), errors='replace').read().split('\n')
    i = next(k for k, l in enumerate(L) if 'ws_main_thread' in l); tot = int(L[i].split()[0]); rows = []
    for l in L[i + 1:]:
        m = re.match(r'^([ +!:|]*)(\d+) (.*)$', l)
        if not m or re.match(r'^ {4}\d+ Thread', l): break
        rows.append((len(m[1]), int(m[2]), re.sub(r'\[0x.*|load address \w+ ', '', m[3]).strip()))
    lib = lambda t: (re.search(r'\(in ([^)]+)\)', t) or [0, '?'])[1]
    own, calls, stack = {}, {}, []
    for k, (d, c, t) in enumerate(rows):
        while stack and stack[-1][0] >= d: stack.pop()
        if lib(t) == 'NativeAdrenoMetal' and not any(lib(s[1]) == 'NativeAdrenoMetal' for s in stack):
            f = t.split('  (in')[0][:60]; calls[f] = calls.get(f, 0) + c
        stack.append((d, t)); kids = 0
        for d2, c2, _ in rows[k + 1:]:
            if d2 <= d: break
            if d2 == d + 2: kids += c2
        o = own.setdefault(lib(t), [0, {}]); o[0] += c - kids; f = t.split('  (in')[0][:70]; o[1][f] = o[1].get(f, 0) + c - kids
    wait = sum(v for f, v in own.get('libsystem_kernel.dylib', [0, {}])[1].items() if 'mach_msg' in f); busy = max(1, tot - wait)
    print(f'== {n}: {tot} samples, busy {100 * busy / tot:.0f} %; of the busy part, driver with all it calls {100 * sum(calls.values()) / busy:.0f} %')
    for im, (c, f) in sorted(own.items(), key=lambda x: -x[1][0])[:11]:
        c -= wait if im == 'libsystem_kernel.dylib' else 0
        print(f'{100 * c / busy:5.1f}% {im}: ' + ', '.join(f'{a} {b}' for a, b in sorted(f.items(), key=lambda x: -x[1])[:5])[:230])
    print('  driver entry points: ' + ', '.join(f'{a} {100 * b / busy:.1f}%' for a, b in sorted(calls.items(), key=lambda x: -x[1])[:14]))
