#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""steps.py rear|front < what test/steps wrote - does ../camera.c ask for the same as tests/camera/shot.py, which made the first pictures?
Compared in order: everything on the control buses, pins, supplies, sensor clocks; and the values left in the receiver's clocks and lanes.
The receiver's and writer's own registers are not compared: there the webcam runs without end and shot.py takes one picture."""
import difflib, json, os, re, sys; sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H + '/../../../tests/camera')
import cam
name = sys.argv[1]; C = cam.CAMERAS[name]; log = []
class Fake(cam.Bench):
    regs = {}
    def __init__(s): s.q = []; s.to = 0
    def go(s, what='', must=True):
        q, s.q = s.q, []; res = []
        for l in q:
            p = l.split(); r = 0
            if p[0] in 'wuds': log.append(l)
            if p[0] == 'w':
                a, v = int(p[1], 16), int(p[2], 16); s.regs[a] = v
                if 0xac15000 <= a < 0xac17000 and a & 0xcff == 0x10 and a & 0xfff >= 0x300 and v & 15 == 1: s.to = v >> 4 & 0x7f
            if p[0] == 'u': a = int(p[1], 16); s.regs[a] = s.regs.get(a, 0) & ~int(p[2], 16) | int(p[3], 16)
            if p[0] == 'p': r = int(p[3], 16)
            if p[0] == 'l': r = 1
            if p[0] == 'm': r = 0x100000
            if p[0] == 'r':
                a = int(p[1], 16); k = a & 0xeff
                r = s.regs.get(a, 0)
                if 0xac15000 <= a < 0xac17000: r = 0x111111 if a & 0xfff == 0xc0c else 1 if k == 0x1c else 0 if k == 0x18 and s.to == 0x2f else r
            res.append(r)
        s.done, s.error = len(q), 0; return res
b = Fake(); out, sys.stdout = sys.stdout, open(os.devnull, 'w')
cam.supplies(b); cam.clocks(b); s = cam.control(b); c = s if C['bus'] else cam.bus0(b); cam.power(b, s, C); c.read(C['line'], C['addr'], C['ident'], 2)
rows = {int(k): v for k, v in json.load(open(os.environ.get('PRIVATE_CAMERA', os.path.expanduser('~/unixnu-tb321fu/private-camera')) + '/' + C['file'] + '.json')).items()}
if name == 'rear':
    for l in C['lists']: cam.load(c, C['line'], C['addr'], rows[l], b)
cam.network(b); cam.receiver_clocks(b, C['phy']); cam.phy_on(b, C['phy'], C['lanes'], cam.settle(C['link']))
if name == 'rear': cam.load(c, C['line'], C['addr'], rows[C['on']], b)
mark = len(log)
if name == 'rear': cam.load(c, C['line'], C['addr'], rows[C['off']], b)
cam.power(b, s, C, 0); sys.stdout = out
def sort(lines):
    order, last, words = [], {}, {}
    for l in filter(None, lines):
        p = l.split()
        if p[0] == 's': order.append(l)
        if p[0] not in 'wu': continue
        a = int(p[1], 16); v = int(p[-1], 16)
        if 0xac15000 <= a < 0xac17000 and a & 0xfff >= 0x300 and a & 0xfff < 0x800:
            q = a & ~0xff
            if a & 0xff == 0x10: words.setdefault(q, []).append(v)
            elif a & 0xff == 0: w = words.pop(q, []); order.append('bus %d line %d %s ' % ((q >> 12 & 15) - 5, (q & 0xfff) - 0x300 >> 9, 'read' if (q & 0xfff) - 0x300 & 0x100 else 'write') + ' '.join('%x' % x for x in w))
        elif 0xf100000 <= a < 0xf200000 or 0xade5000 + 0x10000 <= a < 0xade5100 + 0x10000: order.append(l)
        elif 0xade0000 <= a < 0xb000000 or 0xace4000 <= a < 0xacf4000: last[a] = v if p[0] == 'w' else (p[2], v)
    return order, last
C1 = sys.stdin.read().split('\n'); live, stop = C1.index('live'), C1.index('stop')
bad = False
def expected(o):                                    # what camera.c does on purpose: first exposure and gain, and the supply chip's enable pin after the bus's pins
    return [x for x in o if not re.search(r' (9020239|60030239|10040239|50239) 108$', x) and not x.startswith('w f17e00')]
for what, mine, theirs in (('start', C1[:live], log[:mark]), ('stop', C1[stop + 1:], log[mark:])):
    (o1, l1), (o2, l2) = sort(mine), sort(theirs)
    if name == 'front': o1, o2 = ([x for x in o if ' write 361 ' not in x] for o in (o1, o2))        # its list has another picture size than shot.py's
    if what == 'start': print('start: on purpose more or elsewhere in camera.c:', sum(x not in o2 for x in o1), 'steps')
    o1, o2 = expected(o1), expected(o2)
    if o1 != o2:
        bad = True
        d = [x for x in difflib.unified_diff(o2, o1, 'shot.py', 'camera.c', lineterm='', n=0) if x[0] in '+-' and x[:3] not in ('+++', '---')]
        print(f'{what}: {len(o2)} steps of shot.py, {len(o1)} of camera.c, different:'); print('  ' + '\n  '.join(d[:24]))
    else: print(f'{what}: {len(o1)} steps on buses, pins, supplies and sensor clock are the same, in the same order')
    n = {hex(a): (l2.get(a), l1.get(a)) for a in l1.keys() | l2.keys() if l1.get(a) != l2.get(a)}
    if what == 'stop': n = {a: v for a, v in n.items() if v[0] is not None}                         # camera.c switches the receiver off too, shot.py does not
    bad |= bool(n)
    print(f'{what}: {len(l1)} clock and lane registers,', 'the same' if not n else f'different (shot.py, camera.c): {n}')
sys.exit(bad)
