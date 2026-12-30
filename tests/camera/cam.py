#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""cam.py - the TB321FU's cameras driven from the computer through cambench. Orders and values from Linux: camcc-sm8650, gdsc, i2c-qcom-cci, camss."""
import re, subprocess, sys
CC, GCC, TLMM = 0xade0000, 0x100000, 0xf100000
XO = 0
class Bench:
    def __init__(self, remote='~/tools/cambench'):
        self.pipe = subprocess.Popen(['ssh', '-F', __import__('os').path.expanduser('~/unixnu-tb321fu/rsh/conf'), 'tab', remote],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.answer('ready'); self.q = []
    def answer(self, want):
        l = self.pipe.stdout.readline().strip()
        if want and not l.startswith(want): raise SystemExit('bench: ' + (l or 'gone'))
        return l
    def __getattr__(self, name):                                   # b.w(...), b.u(...): queue a step
        forms = {'r': 'r %x', 'w': 'w %x %x', 'u': 'u %x %x %x', 'p': 'p %x %x %x %d', 'd': 'd %d', 's': 's %s %d %x', 'm': 'm %x', 'f': 'f', 'e': 'e %x', 'l': 'l %s %d'}
        if name not in forms: raise AttributeError(name)
        return lambda *a: self.q.append(forms[name] % a) or self
    def go(self, what='', must=True):
        q, self.q = self.q, []
        if what and what not in ('read', 'queue'): print('  >', what, flush=True)               # the last line before a stall names it
        self.pipe.stdin.write('\n'.join(q) + '\ngo\n'); self.pipe.stdin.flush()
        l = self.answer('').split()
        ok, n = l[0] == 'ok', int(l[1]); at = 2 if ok else 3
        self.done, self.error = n, 0 if ok else int(l[2])
        res = [int(x, 16) for x in l[at:]]
        if not ok:
            print(f'{what}: step {n} of {len(q)} failed ({l[2]}): {q[n] if n < len(q) else "?"} -> {res[n] if n < len(res) else 0:#x}')
            if must: raise SystemExit(1)
        return res
    def read(self, *a):
        for x in a: self.r(x)
        return self.go('read')
    def get(self, path, offset, size):
        self.pipe.stdin.write(f'get {path} {offset:x} {size:x}\n'); self.pipe.stdin.flush(); return self.answer('got')

# ---- supplies and clocks ----
def branch(b, reg, base=CC, wait=True):
    b.u(base + reg, 1, 1)
    if wait: b.p(base + reg, 0x80000000, 0, 5)
def rcg(b, cmd, source, div2):                                     # div2: 2 * divider - 1
    b.u(CC + cmd, 2, 2).p(CC + cmd, 0x80000000, 0, 5).u(CC + cmd + 4, 0x10371f, source << 8 | div2).u(CC + cmd, 1, 1).p(CC + cmd, 1, 0, 5).u(CC + cmd, 2, 0)
def supplies(b):
    for name in ('mxc.lvl', 'mmcx.lvl'): b.l(name, 256)
    a = b.go('levels'); print('levels', a)
    b.s('mxc.lvl', 0, a[0]).s('mmcx.lvl', 0, a[1]).s('MM1', 0, 1 << 30 | 1 << 29 | 1).s('MM0', 0, 0x6232909f)      # MM0 as the boot firmware asks for it: the display lives on it
    b.go('votes', must=False)
def clocks(b):
    for r in (0x26004, 0x26028): branch(b, r, GCC, False)
    b.go('gcc'); print('camcc answers', [hex(x) for x in b.read(CC + 0x132bc, CC, CC + 0x132ec)])
    pll, domain = b.read(CC, CC + 0x132bc)
    if pll & 5 == 5 and not domain & 1: return print('clocks already run')      # never touched while the buses run from them
    for r, v in ((0x10, 0x3e | 0x44 << 16 | 0x44 << 24), (0x14, 0x8000), (0x20, 0x20485699), (0x24, 0x00182261), (0x28, 0x82aa299c), (0x18, 0x8400),
                 (0x1c, 5), (0x30, 3), (0x34, 0x9000), (0x38, 0x34)): b.w(CC + r, v)
    b.u(CC, 1, 0).w(CC + 4, 0).u(CC, 4, 4)
    for r in (0x132ec, 0x13308, 0x13314): branch(b, r, wait=False)
    b.w(CC + 4, 1).p(CC, 0x80000000, 0x80000000, 5).u(CC + 0x18, 7, 7).u(CC, 1, 1)
    b.go('pll0')
    b.u(CC + 0x132bc, 0xfff006, 2 << 20 | 2 << 16 | 0xf << 12).u(CC + 0x132bc, 1, 0).p(CC + 0x132c0, 1 << 16, 1 << 16, 10).d(5).u(CC + 0x132bc, 1 << 11, 1 << 11)
    b.go('camera domain')
    for r in (0x26010, 0x2601c): branch(b, r, GCC, False)
    rcg(b, 0x132d4, XO, 1); rcg(b, 0x10034, 2, 14); rcg(b, 0x10018, 2, 3); rcg(b, 0x1325c, 2, 3)      # XO; slow bus 80, fast bus 300, memory path 300 MHz
    for r in (0x132d0,): branch(b, r, wait=False)
    for r in (0x13220, 0x1322c, 0x13274, 0x13290, 0x13294): branch(b, r)
    b.go('buses')
def network(b):                                                     # the camera's memory network answers only after this handshake, which needs the ICP clock
    rcg(b, 0x131a4, 1, 5); branch(b, 0x131bc); branch(b, 0x131c8); branch(b, 0x13284); b.go('ICP and second network clocks')
    b.w(0xac1305c, 0).d(100).w(0xac1305c, 1).p(0xac13060, 1, 1, 100).go('network open', must=False); print('network', [hex(x) for x in b.read(0xac1305c, 0xac13060)])
def show(b, name, *regs):
    print(name, ' '.join(f'{r:x}={v:08x}' for r, v in zip(regs, b.read(*regs))))

# ---- pins and the control bus ----
def pin(b, n, function, pull=0, drive=0, out=None):                # drive: 2 mA steps from 0
    b.w(TLMM + n * 0x1000, pull | function << 2 | drive << 6 | (0x200 if function == 0 and out is not None else 0))
    if out is not None: b.w(TLMM + n * 0x1000 + 4, out << 1)
class Cci:
    def __init__(self, b, n):
        self.b, self.at = b, 0xac15000 + n * 0x1000
        rcg(b, (0x131cc, 0x131e8)[n], 2, 31); branch(b, (0x131e4, 0x13200)[n]); b.go('control bus clock')       # 37.5 MHz
        b.w(self.at + 0xc04, 0x7fffffff & (0x18000ee6 | 0x60ee6000 | 0x07111111)).w(self.at + 4, 0x0f73f3f7)
        b.p(self.at + 0xc0c, 1 << 24, 1 << 24, 100).w(self.at + 0xc08, 1 << 24).w(self.at + 0xc00, 1).go('control bus reset')
        for m in (0, 1):
            for r, v in ((0x100, 38 << 16 | 56), (0x104, 40 << 16 | 40), (0x108, 22 << 16 | 35), (0x10c, 62), (0x110, 1 << 8 | 6 << 4 | 3)): b.w(self.at + r + 0x100 * m, v)
        b.go('control bus timing')
    def run(self, m, q, words):
        b, a = self.b, self.at; qa = a + 0x300 + 0x200 * m + 0x100 * q
        for w in words: b.w(qa + 0x10, w)
        n = b.r(qa + 4).go('queue')[-1]
        done, bad = (0x111 | 0x10 << 0) << (12 * m), (0x18000ee6, 0x60ee6000)[m]
        b.w(qa, n).w(a + 8, 1 << (m * 2 + q)); b.go('queue')
        for _ in range(40):
            st = b.r(a + 0xc0c).go()[0]
            if st & (done | bad): break
            b.d(500).go()
        b.w(a + 0xc08, st).w(a + 0xc00, 1).go()
        if st & bad or not st & done:
            b.w(a + 0x34, 1 << m).d(2000).w(a + 4, (0x3f1, 0x3f001)[m]).w(a + 0xc08, 0xffffffff).w(a + 0xc00, 1).go()
            return f'no answer (status {st:08x})'
        return None
    def write(self, m, addr, data):
        raw = bytes([9 | len(data) << 4]) + bytes(data); raw += bytes(-len(raw) % 4)
        return self.run(m, 0, [1 | addr << 4] + [int.from_bytes(raw[i:i + 4], 'little') for i in range(0, len(raw), 4)] + [8 | 1 << 8])
    def readraw(self, m, addr, n):
        e = self.run(m, 1, [1 | addr << 4, 10 | n << 4])
        if e: return e
        k = self.b.r(self.at + 0x11c + 0x100 * m).go()[0]
        for _ in range(k): self.b.r(self.at + 0x118 + 0x100 * m)
        return b''.join(x.to_bytes(4, 'little') for x in (self.b.go() if k else []))[1:1 + n]
    def read(self, m, addr, reg, n=1, wide=2):
        return self.write(m, addr, reg.to_bytes(wide, 'big')) or self.readraw(m, addr, n)

# ---- the receiver ----
# camss-csiphy-3ph-1-0.c, lane_regs_sm8650: register, value (None: the settle count), pause in us
PHY = [(0xe94, 0x0, 0), (0xea0, 0x0, 0), (0xe90, 0xf, 0), (0xe98, 0x8, 0), (0xe94, 0x7, 209), (0xe30, 0x0, 0), (0xe28, 0x4, 0), (0xe00, 0x80, 0),
       (0xe0c, 0xff, 0), (0xe38, 0x1f, 0), (0xe2c, 0x1, 0), (0xe34, 0xf, 0), (0xe1c, 0xa, 0), (0xe14, 0x60, 0), (0xe3c, 0xb8, 0), (0xe04, 0xc, 0),
       (0xe20, 0x0, 0), (0xe08, None, 0), (0xe10, 0x52, 0), (0x94, 0x0, 0), (0xa0, 0x0, 0), (0x90, 0xf, 0), (0x98, 0x8, 0), (0x94, 0x7, 209),
       (0x30, 0x0, 0), (0x0, 0x8e, 0), (0x38, 0xfe, 0), (0x2c, 0x1, 0), (0x34, 0xf, 0), (0x1c, 0xa, 0), (0x14, 0x60, 0), (0x3c, 0xb8, 0),
       (0x4, 0xc, 0), (0x20, 0x0, 0), (0x8, None, 0), (0x10, 0x52, 0), (0x494, 0x0, 0), (0x4a0, 0x0, 0), (0x490, 0xf, 0), (0x498, 0x8, 0),
       (0x494, 0x7, 209), (0x430, 0x0, 0), (0x400, 0x8e, 0), (0x438, 0xfe, 0), (0x42c, 0x1, 0), (0x434, 0xf, 0), (0x41c, 0xa, 0),
       (0x414, 0x60, 0), (0x43c, 0xb8, 0), (0x404, 0xc, 0), (0x420, 0x0, 0), (0x408, None, 0), (0x410, 0x52, 0), (0x894, 0x0, 0), (0x8a0, 0x0, 0),
       (0x890, 0xf, 0), (0x898, 0x8, 0), (0x894, 0x7, 209), (0x830, 0x0, 0), (0x800, 0x8e, 0), (0x838, 0xfe, 0), (0x82c, 0x1, 0), (0x834, 0xf, 0),
       (0x81c, 0xa, 0), (0x814, 0x60, 0), (0x83c, 0xb8, 0), (0x804, 0xc, 0), (0x820, 0x0, 0), (0x808, None, 0), (0x810, 0x52, 0), (0xc94, 0x0, 0),
       (0xca0, 0x0, 0), (0xc90, 0xf, 0), (0xc98, 0x8, 0), (0xc94, 0x7, 209), (0xc30, 0x0, 0), (0xc00, 0x8e, 0), (0xc38, 0xfe, 0), (0xc2c, 0x1, 0),
       (0xc34, 0xf, 0), (0xc1c, 0xa, 0), (0xc14, 0x60, 0), (0xc3c, 0xb8, 0), (0xc04, 0xc, 0), (0xc20, 0x0, 0), (0xc08, None, 0), (0xc10, 0x52, 0)]
CSID, VFE = 0xaccb000, 0xaccc000                                    # the first small receiver and its writer
def settle(link_hz):                                               # csiphy_settle_cnt_calc with the 400 MHz timer
    return (85000 + 6 * (10**12 // link_hz // 2)) // 2500 - 6
def receiver_clocks(b, phy):
    rcg(b, 0x1104c, 1, 5); rcg(b, 0x15104 + (phy - 1) * 0x20, 1, 5)                                     # 400 MHz both
    rcg(b, 0x13000, 1, 5); rcg(b, 0x13028, 1, 5)
    for r in (0x15120 + (phy - 1) * 0x20, 0x1511c + (phy - 1) * 0x20, 0x13050, 0x13018, 0x13024, 0x13040, 0x1304c, 0x132b8): branch(b, r)
    b.go('receiver clocks')
def phy_on(b, phy, lanes, count):
    b.s('ldoi2', 0, 880).s('ldoi2', 4, 1).s('ldoi3', 0, 1200).s('ldoi3', 4, 1).go('receiver supplies', must=False)
    a = 0xace4000 + phy * 0x2000; c = a + 0x1000
    b.w(c, 1).d(6000).w(c, 0).d(1000).w(c + 24, 2).r(c + 0xb0 + 48).r(c + 0xb0 + 52).r(c + 0xb0 + 56).r(c + 0xb0 + 60)
    v = b.go('phy reset')[-4:]; print('phy version', ' '.join(f'{x:02x}' for x in v))
    b.w(c + 20, 0x80 | sum(1 << 2 * l for l in range(lanes))).w(c + 24, 1).w(c + 28, 2).w(c, 0)
    for r, v, us in PHY:
        b.w(a + r, count if v is None else v)
        if us: b.d(us)
    for i in range(11, 22): b.w(c + 4 * i, 0)
    b.go('phy')
def receive(b, phy, lanes, kind, stride, height, iova):            # kind: 0x2b raw 10; one picture after the other to the same place
    b.w(CSID + 0x84, 1).w(CSID + 0x14, 1).w(CSID + 0x80, 1).w(CSID + 0xc, 0x11).w(CSID + 0x10, 5).p(CSID + 0x7c, 1, 1, 200).w(CSID + 0x84, 0xffffffff).w(CSID + 0x14, 1)
    b.go('receiver reset')
    b.w(CSID + 0x200, lanes - 1 | 0x3210 << 4 | (phy + 1) << 20).w(CSID + 0x204, 1)
    b.w(CSID + 0x500, 1 << 6 | 1 << 8 | 0xf << 12 | kind << 16).w(CSID + 0x510, 1 << 15 | 0x5e0 ).w(CSID + 0x54c, 0).w(CSID + 0x548, 1).w(CSID + 0x504, 0)
    b.u(CSID + 0x500, 1 << 31, 1 << 31)
    b.w(CSID + 0x90, 2).w(CSID + 0xf0, 0xffffffff).w(CSID + 0xa0, 0xffffffff).w(CSID + 0x80, 0xffffffff)
    w = VFE + 0x200
    b.w(w + 8, 0x7ffffff).w(w + 0xdc, 0)
    m = w + 0x200
    b.w(m + 8, (stride + 15 & ~15) * height >> 8).w(m + 0xc, 0xffff).w(m + 0x14, 0xffff).w(m + 0x18, 0).w(m + 0x38, 0).w(m + 0x3c, 1).w(m + 0x30, 0).w(m + 0x34, 1)
    b.w(m + 0x60, 1).w(m + 0x64, 0xffffffff).w(m, 1 | 1 << 16).w(m + 4, iova >> 8)
    b.w(CSID + 0x18, 1 << 4 | 1 << 20).w(CSID + 0x504, 1)
    b.go('receiver')
def state(b):
    show(b, 'receiver', CSID + 0x7c, CSID + 0x8c, CSID + 0x9c, CSID + 0xec, CSID + 0x200, CSID + 0x500)
    show(b, 'writer', *(VFE + x for x in (0x0, 0x200, 0x218, 0x228, 0x260, 0x268, 0x400, 0x404)))
    b.e(0).e(1).e(3); print('translation', [hex(x) for x in b.go('fault', must=False)])

# ---- the cameras' own supply chip, wl2868c at 0x2f on control bus 1; voltages as the tablet's own driver sets them ----
LDO = {13: (1, 0x5a), 14: (2, 0x5a), 15: (3, 0xa2), 16: (4, 0xa2), 17: (5, 0xa2), 18: (6, 0xa2), 19: (7, 0x2c)}       # 1.216, 2.8, 1.856 V
class Chip:
    def __init__(self, b, c): self.b, self.c = b, c
    def on(self, kind, up=1):
        n, v = LDO[kind]
        if up: self.must(self.c.write(0, 0x2f, [2 + n, v]))
        now = self.c.read(0, 0x2f, 0xe, wide=1)
        if isinstance(now, str): raise SystemExit('supply chip: ' + now)
        e = now[0] | 1 << n - 1 if up else now[0] & ~(1 << n - 1)
        self.must(self.c.write(0, 0x2f, [0xe, e]))
    def must(self, e):
        if e: raise SystemExit('supply chip: ' + e)
def control(b):                                                    # pull-ups, enable, both lines of bus 1
    b.s('ldob10', 0, 1800).s('ldob10', 4, 1).go('pull-ups')
    pin(b, 126, 0, drive=0, out=1)
    for n in (117, 118): pin(b, n, 1, pull=3, drive=0)
    b.d(1000).go('pins'); return Cci(b, 1)
def clock_out(b, camera, on=1):                                    # the 19.2 MHz each sensor runs on
    cmd, br, gpio = {0: (0x15000, 0x15018, 100), 1: (0x1501c, 0x15034, 101), 3: (0x15054, 0x1506c, 103)}[camera]
    if on: rcg(b, cmd, XO, 1); pin(b, gpio, 1, drive=1); branch(b, br)
    else: b.u(CC + br, 1, 0); pin(b, gpio, 0, pull=1)
    b.go('sensor clock')
# Each camera: its control bus and line, reset pin, clock, supplies in Lenovo's order with pauses in ms, receiver, lanes, link speed, size, list to send.
CAMERAS = {
    'front': dict(bus=1, line=0, reset=109, clock=3, up=((19, 1), (14, 1), (15, 2)), pulses=((1, 5),), first=False, addr=0x36, ident=0x3107, phy=5, lanes=4, link=364800000,
                  size=(3264, 2448), order=0, lists=(41,), on=1882, off=1889, file='txd_sc820cs_front'),
    'rear': dict(bus=0, line=0, reset=11, clock=0, up=((17, 5), (19, 1), (13, 1), (16, 1)), pulses=((1, 1),), first=False, addr=0x11, ident=0x3f0, phy=3, lanes=4, link=302400000,
                 size=(2104, 1560), order=1, lists=(1426, 723), on=1405, off=1409, file='lce_gc13a0_main'),
    'macro': dict(bus=0, line=1, reset=15, clock=1, up=((19, 1), (18, 1)), pulses=((1, 2), (0, 2), (1, 5)), first=False, addr=0x36, ident=0x3107, phy=1, lanes=1, link=360000000,
                  size=(1600, 1200), order=0, lists=(103,), on=82, off=86, file='lce_sc202cs_macro'),
}
def power(b, supply, cam, on=1):
    k = Chip(b, supply); pin(b, cam['reset'], 0, out=0); b.go('reset held')
    if not on:
        clock_out(b, cam['clock'], 0)
        for x, ms in reversed(cam['up']): k.on(x, 0); b.d(1000).go()
        return
    for x, ms in cam['up']: k.on(x); b.d(ms * 1000).go()
    for v, ms in cam['pulses']: pin(b, cam['reset'], 0, out=v); b.d(ms * 1000).go('reset')
    clock_out(b, cam['clock']); b.d(5000).go()
def bus0(b):
    for n in (113, 114, 115, 116): pin(b, n, 1, pull=3, drive=0)
    b.d(1000).go('pins'); return Cci(b, 0)
def load(c, m, addr, rows, b):                                     # a sensor's own settings list: private-camera/*.json
    for reg, data, kind, delay in rows:
        e = c.write(m, addr, list(reg.to_bytes(2, 'big')) + [y & 0xff for x in data for y in ([x] if kind == 1 else [x >> 8, x])])
        if e: raise SystemExit(f'sensor {reg:#x}: {e}')
        if delay and delay[0]: b.d(delay[0]).go()
