#!/usr/bin/env python3
"""cost.py [X Y X2 Y2] - drags with the cable's own pointer and shows, from the last 120 frames, how much of each frame the compositor's
thread was computing and how much it was waiting (driver's 'frames 1' report). The window ends where it began."""
import subprocess, sys, glob, os, re, time, statistics as st
os.chdir(os.path.expanduser('~/unixnu-tb321fu'))
log = max(glob.glob('ws/out/run-7p-*'), key=os.path.getmtime) + '/console.log'
a = sys.argv[1:5] or ['.547', '.42', '.8', '.3']
r = lambda *v: subprocess.run(['python3', 'remote.py', *v], stdout=subprocess.DEVNULL)
size = os.path.getsize(log)
pull = subprocess.Popen(['python3', 'bench/display/pull.py', *a, '5'], stdout=subprocess.DEVNULL)
time.sleep(4); r('set', 'frames', '1'); pull.wait()
time.sleep(2)
f = open(log, 'rb'); f.seek(size)
rows = [list(map(int, m.groups())) for m in re.finditer(r'tb321fu frame: (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)', f.read().decode('latin1'))]
out = []
for p, n in zip(rows, rows[1:]):
    gap = n[1] - p[1]
    if n[0] == p[0] + 1 and gap < 100000 and n[5] == p[5]: out.append((gap, n[4] - p[4], n[1] - (p[3] or p[2]), n[2] - n[1], n[7]))
if not out: sys.exit(f'{len(rows)} rows, nothing to count')
med = lambda i: st.median(o[i] for o in out) / 1000
late = sum(o[0] > 12500 for o in out)          # more than one refresh at 120 Hz
print(f'{len(out)} frames: {late} late, gap {med(0):.1f} ms, mean {sum(o[0] for o in out) / len(out) / 1000:.1f}, thread computing {med(1):.1f} ms, latch before to arrival {med(2):.1f}, arrival to flip {med(3):.1f}; cores', {c: sum(o[4] == c for o in out) for c in range(8)}, 'threads', len({x[5] for x in rows}))
