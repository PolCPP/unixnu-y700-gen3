#!/usr/bin/env python3
"""frames.py [run dir] [-v] - the last list of frames asked for with `remote.py set frames 1`: how evenly they came, and on which core."""
import collections, glob, os, re, statistics as st, sys
v = '-v' in sys.argv; a = [x for x in sys.argv[1:] if x != '-v']
d = a[0] if a else max(glob.glob(os.path.expanduser('~/unixnu-tb321fu/ws/out/run-7p-[0-9]*/')), key=os.path.getmtime)
rows, last = [], None
for l in open(d.rstrip('/') + '/console.log', errors='replace'):
    if m := re.search(r'tb321fu frame: (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)', l):
        f = [int(x) for x in m.groups()]
        if last is not None and f[0] != last + 1: rows = []
        rows.append(f); last = f[0]
    elif 'setting 3 is 1' in l: rows, last = [], None
if not rows: sys.exit('no frame list')
gaps, work, busy, wait, latch = [], collections.defaultdict(list), [], [], []
if v: print('frame  shown+ms  arrive+ms  latch->arrive  gpu  latch  thread-cpu  core slot')
for p, f in zip(rows, rows[1:]):
    g = (f[3] - p[3]) / 1000
    if not 0 < g < 100: continue
    c = (f[4] - p[4]) / 1000 if f[5] == p[5] else -1; w = (f[1] - p[3]) / 1000
    gaps.append(g); work[f[7]].append(c); latch.append((f[3] - f[2]) / 1000); wait.append((f[2] - f[1]) / 1000)
    if v: print(f'{f[0]:5} {g:9.1f} {(f[1]-p[1])/1000:10.1f} {w:14.1f} {wait[-1]:4.1f} {latch[-1]:6.1f} {c:11.1f} {f[7]:5} {f[6]:4}')
n = len(gaps); q = lambda x, k: sorted(x)[min(len(x) - 1, int(len(x) * k))]
even = sum(15.5 <= g <= 18 for g in gaps)
print(f'{n} moving frames, on the panel {100*even/n:.0f}% evenly 1/60 s apart, {100*sum(g<15.5 for g in gaps)/n:.0f}% sooner, {100*sum(g>18 for g in gaps)/n:.0f}% later; '
      f'mean {st.mean(gaps):.1f} ms, worst {max(gaps):.0f}')
print(f'gpu {st.mean(wait):.1f} ms (95%: {q(wait,.95):.1f}), latch {st.mean(latch):.1f} ms')
for c, w in sorted(work.items()):
    w = [x for x in w if x >= 0]
    if w: print(f'  handed over on core {c}: {len(w):3} frames, compositor thread {st.mean(w):.1f} ms each, 95% under {q(w,.95):.1f}')
s = [f[6] for f in rows]; print('surface order', ''.join(map(str, s[-40:])))
