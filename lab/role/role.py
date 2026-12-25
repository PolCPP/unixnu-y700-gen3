#!/usr/bin/env python3
"""role.py - read or set the role of one APFS volume while it is NOT mounted, by editing its newest superblock only.
  role.py show IMAGE [VOLUME-UUID]          role.py set IMAGE VOLUME-UUID ROLE(number, 0 none, 64 data)
IMAGE: a raw file or device. Tablet pages come through tablet.py, which imports this. Everything found is checked (magic, checksum, uuid) before a write."""
import struct, sys, uuid
B = 4096
def fletcher(b):
    a = c = 0; M = 0xffffffff
    for (w,) in struct.iter_unpack('<I', b[8:]): a = (a + w) % M; c = (c + a) % M
    lo = M - (a + c) % M; hi = M - (a + lo) % M
    return struct.pack('<II', lo, hi)
def good(b): return len(b) == B and any(b) and fletcher(b) == b[:8]
def need(x, m):
    if not x: raise SystemExit('STOP: ' + m)
class Volume:
    def __init__(self, read, want=None):
        self.read = read; first = read(0); need(first[32:36] == b'NXSB', 'no APFS container')
        n, = struct.unpack_from('<I', first, 104); base, = struct.unpack_from('<Q', first, 112); need(not n >> 31, 'descriptor tree not handled')
        best = None
        for i in range(n):
            b = read(base + i)
            if b[32:36] == b'NXSB' and good(b) and (best is None or b[16:24] and struct.unpack_from('<Q', b, 16)[0] > struct.unpack_from('<Q', best, 16)[0]): best = b
        need(best, 'no sound container superblock'); self.nx = best; self.xid, = struct.unpack_from('<Q', best, 16)
        omap = read(struct.unpack_from('<Q', best, 160)[0]); need(good(omap), 'container map damaged'); self.root, = struct.unpack_from('<Q', omap, 48)
        ids = [x for x in struct.unpack_from('<100Q', best, 184) if x]; self.found = []
        for oid in ids:
            at = self.look(oid); b = read(at); need(b[32:36] == b'APSB' and good(b) and struct.unpack_from('<Q', b, 8)[0] == oid, f'volume {oid} not sound')
            u = str(uuid.UUID(bytes=b[240:256])).upper(); name = b[704:960].split(b'\0')[0].decode(); self.found.append((u, name, struct.unpack_from('<H', b, 964)[0], at, b))
    def look(self, oid):
        node = self.read(self.root)
        while True:
            need(good(node), 'map node damaged'); flags, level, n = struct.unpack_from('<HHI', node, 32); toff, tlen = struct.unpack_from('<HH', node, 40)
            need(flags & 4, 'map node without fixed entries'); t = 56 + toff; k = t + tlen; end = B - (40 if flags & 1 else 0); pick = None
            for i in range(n):
                ko, vo = struct.unpack_from('<HH', node, t + 4 * i); o, x = struct.unpack_from('<QQ', node, k + ko)
                if (o, x) <= (oid, self.xid): pick = (o, end - vo)
            need(pick, f'object {oid} not in the map')
            if level: node = self.read(struct.unpack_from('<Q', node, pick[1])[0]); continue
            need(pick[0] == oid, f'object {oid} not in the map'); fl, size, at = struct.unpack_from('<IIQ', node, pick[1]); need(not fl & 1 and size == B, 'entry deleted'); return at
    def change(self, want, role):
        hit = [v for v in self.found if v[0] == want.upper()]; need(len(hit) == 1, 'volume not found'); u, name, old, at, b = hit[0]
        new = bytearray(b); struct.pack_into('<H', new, 964, role); new[:8] = fletcher(bytes(new)); need(good(bytes(new)), 'checksum'); return at, b, bytes(new), old
if __name__ == '__main__':
    cmd, path = sys.argv[1:3]; f = open(path, 'r+b' if cmd == 'set' else 'rb')
    def read(n): f.seek(n * B); return f.read(B)
    v = Volume(read)
    if cmd == 'set':
        at, old, new, was = v.change(sys.argv[3], int(sys.argv[4])); f.seek(at * B); f.write(new); f.flush(); print(f'block {at}: role {was} -> {sys.argv[4]}'); v = Volume(read)
    for u, name, role, at, b in v.found: print(u, name, 'role', role, 'block', at, 'xid', v.xid)
