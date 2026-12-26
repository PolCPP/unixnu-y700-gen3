#!/usr/bin/env python3
"""smem.py - the chip's own description (SMEM item 137, socinfo), read only: which grade it is and so which GPU clocks Android would allow."""
import sys, struct, os
sys.path.insert(0, os.path.expanduser('~/unixnu-tb321fu/bench/camera')); import cam
b = cam.Bench(); SM = 0x81d00000; SIZE = 0x200000
def rd(off, n):
    out = b''
    while n > 0:
        k = min(n, 256)
        for i in range(0, k, 4): b.r(SM + off + i)
        out += b''.join(struct.pack('<I', x) for x in b.go('read')); off += k; n -= k
    return out
p = SIZE - 4096; h = rd(p, 32); assert h[:4] == b'$TOC', h
ver, num = struct.unpack_from('<II', h, 4); print('toc version', ver, 'entries', num)
ents = rd(p + 32, min(num, 40) * 48); glob = None
for i in range(min(num, 40)):
    off, size, flags, h0, h1, line = struct.unpack_from('<IIIHHI', ents, i * 48)
    if size: print(f'  {off:#x} {size:#x} hosts {h0:#x} {h1:#x} line {line}')
    if h0 == 0xfffe and h1 == 0xfffe: glob = (off, size)
if not glob: raise SystemExit('no global partition')
off, size = glob; hd = rd(off, 32); print('part', hd[:4], hd.hex()); fu = struct.unpack_from('<I', hd, 12)[0]; at = 32      # magic,h0,h1,size,free_uncached,free_cached
while at < fu:
    canary, item, sz, pd, ph = struct.unpack('<HHIHH', rd(off + at, 12))
    if canary != 0xa5a5: print('end', hex(at), hex(canary)); break
    if item == 137:
        d = rd(off + at + 16 + ph, sz - pd); w = struct.unpack(f'<{len(d)//4}I', d[:len(d)//4*4])
        for i, x in enumerate(w): 
            if x: print(f'    +{i*4:#x} {x:#x} {d[i*4:i*4+4]!r}' if i not in (range(0)) else '')
        break
    at += 16 + ph + sz
