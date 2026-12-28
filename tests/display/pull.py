#!/usr/bin/env python3
"""pull.py X Y X2 Y2 [seconds] - holds the cable's own pointer on X,Y and moves it there and back, 120 steps a second. The pointer is another
device than the touch screen, so it cannot mix with somebody's finger."""
import importlib.util, os, sys, time, math
spec = importlib.util.spec_from_file_location('remote', os.path.expanduser('~/unixnu-tb321fu/ws/device/scripts/tb321fu-remote.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
x, y, x2, y2 = map(float, sys.argv[1:5]); s = float(sys.argv[5]) if len(sys.argv) > 5 else 8
RATE = int(os.environ.get("RATE", 240))        # steps a second; 120 beats against the 120 Hz panel and leaves refreshes without a new place
t = m.Tablet(); at = lambda k: (x + (x2 - x) * k, y + (y2 - y) * k)
t.point(*at(0), 0, 0, 0.15); t.point(*at(0), 1, 0, 0.15); began = time.time(); n = 0
while (now := time.time() - began) < s:
    t.point(*at((1 - math.cos(now * math.pi / 1.1)) / 2), 1, 0, 0); n += 1
    time.sleep(max(0, began + n / RATE - time.time()))
t.point(*at(0), 1, 0, 0.05); t.point(*at(0), 0, 0, 0.05); print(f'{n} steps')
