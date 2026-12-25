#!/usr/bin/env python3
"""fps.py [run dir] - what the display driver counted between its last reports: frames shown per second, waits, refresh ticks."""
import glob, os, re, sys
d = sys.argv[1] if len(sys.argv) > 1 else max(glob.glob(os.path.expanduser('~/unixnu-tb321fu/ws/out/run-7p-[0-9]*/')), key=os.path.getmtime)
rows = []
for line in open(d.rstrip('/') + '/console.log', errors='replace'):
    m = re.match(r'\s*([\d.]+) tb321fu display: direct flips (\d+), surfaces (\d+) let go (\d+) map failures (\d+) copied (\d+) back to boot (\d+), '
                 r'latch longest (\d+) us mean (\d+) us late (\d+), gpu waits (\d+) mean (\d+) us longest (\d+) us over 8 ms (\d+)'
                 r'(?: over 250 ms (\d+), panel ticks (\d+) of (\d+) ns)?', line)
    if m: rows.append([float(m[1])] + [int(x or 0) for x in m.groups()[1:]])
print('   time  shown/s  ticks/s  gpu waits  mean ms  over 8 ms  copied  late latches  map failures')
for a, b in list(zip(rows, rows[1:]))[-int(sys.argv[2]) if len(sys.argv) > 2 else -12:]:
    t = b[0] - a[0] or 1; w = b[10] - a[10]
    print(f'{b[0]:7.0f} {(b[1]-a[1])/t:8.1f} {(b[15]-a[15])/t:8.1f} {w:10} {((b[10]*b[11]-a[10]*a[11])/w/1000 if w > 0 else 0):8.1f} {b[13]-a[13]:10} {b[5]-a[5]:7} {b[9]-a[9]:13} {b[4]-a[4]:13}')
if rows: print(f'panel frame {rows[-1][16]} ns, surfaces {rows[-1][2]}, longest latch {rows[-1][7]} us, longest gpu wait {rows[-1][12]} us')

pace = [[int(x) for x in re.findall(r'\d+', re.sub(r'(up to|,) [\d.]+ ms', '', l.split('motion', 1)[1]))] for l in open(d.rstrip('/') + '/console.log', errors='replace') if 'display: motion' in l]
def show(name, v):
    n = sum(v[:6])
    if n: print(f'{name}: {n} frames in motion, ' + ', '.join(f'{k} {100*x/n:.0f}%' for k, x in zip(('<=9.5 ms', '<=18', '<=26.5', '<=35', '<=52', '<=100'), v)) +
                f'; compositor {v[6]/n/1000:.1f} ms, gpu {v[7]/n/1000:.1f} ms, latch {v[8]/n/1000:.1f} ms, queued early {100*v[9]/n:.0f}%')
if pace:
    show('since start', pace[-1])
    if len(pace) > 1: show('last 10 s', [a - b for a, b in zip(pace[-1], pace[-2])])
