"""selfcheck.py TURN - taps every target of Touch Test through the touch screen's own reports; TURN is how far the picture is turned."""
import sys, time; sys.path.insert(0, __import__('os').path.expanduser('~/unixnu-tb321fu')); import remote
turn = int(sys.argv[1]); w, h = (800, 1280) if turn % 180 == 0 else (1280, 800); xs = [27, .27*w, .5*w, .73*w, w-27]; ys = [15, .27*h, .5*h, .73*h, h-27]
order = [(2,2),(0,0),(4,4),(1,3),(4,0),(2,1),(0,4),(3,3),(0,2),(3,1),(2,0),(4,2),(1,1),(2,4)]
panel = {0: lambda x, y: (x, y), 90: lambda x, y: (y, 1 - x), 180: lambda x, y: (1 - x, 1 - y), 270: lambda x, y: (1 - y, x)}[turn]
t = remote.Tablet()
for i, j in order * 2:
    place = panel(xs[i] / w, ys[j] / h)
    for _ in range(4): t.fingers([place])
    t.fingers([]); time.sleep(0.42)
