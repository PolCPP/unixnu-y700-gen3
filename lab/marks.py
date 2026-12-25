#!/usr/bin/env python3
"""marks.py [RUN ...] - when each stage of a start was reached, in seconds since the kernel began, for the newest or the named runs."""
import glob, os, re, sys
os.chdir(os.path.expanduser('~/unixnu-tb321fu'))
runs = sys.argv[1:] or sorted(glob.glob('ws/out/run-7p-[0-9]*'), key=os.path.getmtime)[-1:]
marks = [('storage ready', r'NativeUfs: published OS'), ('launchd', r'load_init_program: attempting to load /sbin/launchd'),
         ('graphics ready', r'gpu: level 10 ok'), ('system store loaded', r'com\.apple\.xpc\.launchd\|'), ('display opened', r'display: user client IOMobileFramebuffer'),
         ('first frame', r'native direct: on|swaps [1-9]'), ('Dock', r'com\.apple\.dock|\bDock\b'), ('Finder', r'\bFinder\b'), ('Control Centre', r'ControlCent'),
         ('Wi-Fi address', r'en0 address \d'), ('Siri', r'\bSiri|siri'), ('Spotlight', r'Spotlight|corespotl')]
for run in runs:
    seen, last = {}, 0
    for line in open(f'{run}/console.log', errors='replace'):
        m = re.match(r'\s*(\d+\.\d+) (.*)', line)
        if not m: continue
        for name, pattern in marks:
            if name not in seen and re.search(pattern, m[2]): seen[name] = float(m[1])
    print(os.path.basename(run.rstrip('/')), *(f'{n} {t:.1f}' for n, t in sorted(seen.items(), key=lambda x: x[1])), sep='\n  ')
