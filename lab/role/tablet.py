#!/usr/bin/env python3
"""tablet.py - role.py for the macOS Data disk on the tablet, from TWRP over USB. For when macOS does not start with the new role.
  tablet.py show            only reads
  tablet.py set ROLE        writes one 4 KiB block (the volume's newest superblock) after saving the old one here, and reads it back"""
import os, pathlib, struct, subprocess, sys, time
from role import Volume, B, need
ADB = [str(pathlib.Path.home() / 'Library/Android/sdk/platform-tools/adb'), '-s', os.environ['TB321FU_SERIAL']]
UUID = '9AC218C0-A26E-4A6B-BDEF-D9BEAD254AA2'
OLD, OLDPAGES, EXT, EXTPAGES = 39650682, 20971520, 23144448, 11520000        # 4 KiB blocks of sda, see docs/STORAGE.md
MAPOLD, MAPNEW = 640, (OLDPAGES + EXTPAGES + 32767) // 32768
def out(cmd):
    for attempt in range(20):                         # TWRP drops the cable for some seconds after its start
        r = subprocess.run([*ADB, 'exec-out', cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if not r.returncode: return r.stdout
        time.sleep(1.5)
    need(False, 'no answer from TWRP')
def raw(at, n=1):
    b = out(f'dd if=/dev/block/sda bs=4096 skip={at} count={n} 2>/dev/null'); need(len(b) == n * B, f'short read at {at}'); return b
def place(p):
    need(0 <= p < OLDPAGES + EXTPAGES, f'page {p} outside'); return OLD + 1 + MAPOLD + p if p < OLDPAGES else EXT + 1 + MAPNEW + p - OLDPAGES
need(subprocess.run([*ADB, 'get-state'], stdout=subprocess.PIPE).stdout.strip() == b'recovery', 'the tablet is not in TWRP')
for name, first, size in (('unixnu', 34670336, 26214651), ('unixnu_ext', 23144448, 11525888)):
    n = out(f'readlink -f /dev/block/by-name/{name}').decode().strip().split('/')[-1]
    need(int(out(f'cat /sys/class/block/{n}/start')) == first * 8 and int(out(f'cat /sys/class/block/{n}/size')) == size * 8, f'{name} is elsewhere')
head = raw(EXT); need(head[:8] == b'SHNGDATA' and struct.unpack_from('<Q', head, 16)[0] == OLDPAGES + EXTPAGES, 'no Data store'); bits = raw(EXT + 1, MAPNEW)
def read(p): need(bits[p >> 3] >> (p & 7) & 1, f'page {p} only exists in the start image'); return raw(place(p))
v = Volume(read)
def show():
    for u, name, role, at, b in v.found: print(u, name, 'role', role, 'page', at, 'block', place(at), 'xid', v.xid)
show()
if sys.argv[1] == 'set':
    at, old, new, was = v.change(UUID, int(sys.argv[2])); keep = pathlib.Path(__file__).with_name(f'superblock-{int(time.time())}-page{at}.bin'); keep.write_bytes(old)
    if new == old and 'again' not in sys.argv: print('already so'); sys.exit()      # 'again' writes the same block, to try the way
    f = keep.with_suffix('.new'); f.write_bytes(new); subprocess.run([*ADB, 'push', str(f), '/tmp/new.bin'], check=True, stdout=subprocess.DEVNULL)
    out(f'dd if=/tmp/new.bin of=/dev/block/sda bs=4096 seek={place(at)} count=1 conv=notrunc 2>/dev/null; sync; echo 3 > /proc/sys/vm/drop_caches'); need(raw(place(at)) == new, 'the block reads back differently')
    print(f'role {was} -> {sys.argv[2]}, old block kept in {keep}'); v = Volume(read); show()
