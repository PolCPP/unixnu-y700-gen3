#!/usr/bin/env python3
"""cpu.py [run dir] - temperature and core speeds from the console log, one line per report."""
import glob, os, re, sys
d = sys.argv[1] if len(sys.argv) > 1 else max(glob.glob(os.path.expanduser('~/unixnu-tb321fu/ws/out/run-7p-[0-9]*/')), key=os.path.getmtime)
row = None
print('  time fast  temp  peak | cpu0-1 asked/runs busy | cpu5-6 | cpu7 | cpu2-4')
for l in open(d.rstrip('/') + '/console.log', errors='replace'):
    if m := re.search(r'([\d.]+) tb321fu cpu: fast cores (\d), \d+ sensors, hottest ([\d.]+) C, peak ([\d.]+) C', l): row = [m.groups()]
    elif row and (m := re.search(r'cpu: domain \d .*asked (\d+) MHz runs (\d+) MHz, busy (\d+)', l)):
        row.append(m.groups())
        if len(row) == 5:
            t = row[0]; print(f'{float(t[0]):6.0f} {t[1]:>4} {t[2]:>5} {t[3]:>5} | ' + ' | '.join(f'{a:>4}/{r:>4} {b:>3}%' for a, r, b in row[1:])); row = None
