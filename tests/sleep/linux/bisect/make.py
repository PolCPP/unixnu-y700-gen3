#!/usr/bin/env python3
"""make.py OUT LINE... - a start image for `fastboot boot`: this tablet's own Android kernel, /init = init.c, /list = the given lines
(modN = the first N drivers of the recovery's list; a name alone = that driver; @... see init.c)."""
import struct, subprocess, sys, os
H = os.path.dirname(os.path.abspath(__file__)); W = os.path.expanduser('~/unixnu-tb321fu/ws/bisect'); B = '/opt/homebrew/opt/llvm@22/bin/'
T = ['--target=aarch64-linux-gnu', '-O2', '-ffreestanding', '-fno-pic', '-mgeneral-regs-only', '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-fno-common', '-Wall']
run = lambda *a: subprocess.run(a, check=True)
def module(name, source, *flags):
    if source.endswith('.cpp'): flags += ('-std=c++17', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics', '-Wno-unused-function', f'-I{H}/../../../ws/device/package/power')
    glue = open(f'{H}/glue.in').read().replace('NAME', name); open(f'{W}/{name}.S', 'w').write(glue)
    run(B + 'clang', *T, '-ffixed-x18', '-fsanitize=kcfi', '-mbranch-protection=pac-ret+bti', *flags, '-c', f'{H}/{source}', '-o', f'{W}/{name}.1.o')
    run(B + 'clang', T[0], '-c', f'{W}/{name}.S', '-o', f'{W}/{name}.2.o'); run('ld.lld', '-r', f'{W}/{name}.1.o', f'{W}/{name}.2.o', '-o', f'{W}/{name}.ko')
    return open(f'{W}/{name}.ko', 'rb').read()
run(B + 'clang', *T, '-c', f'{H}/init.c', '-o', f'{W}/init.o'); run('ld.lld', '-static', '-e', '_start', f'{W}/init.o', '-o', f'{W}/init')
order = [l.strip() for l in open(f'{W}/v/lib/modules/modules.load.recovery') if l.strip()]
dep = {}
for l in open(f'{W}/v/lib/modules/modules.dep'):
    k, _, d = l.partition(':'); dep[os.path.basename(k)] = [os.path.basename(x) for x in d.split()]
flat, seen = [], set()
def add(m):
    if m in seen: return
    seen.add(m)
    for d in reversed(dep.get(m, [])): add(d)
    flat.append(m)
for m in order: add(m)
files = {'init': open(f'{W}/init', 'rb').read(), 'arm.ko': module('arm', 'arm.c', '-DWATCH=35000'), 'roads5.ko': module('roads5', 'roads2.c', f'-I{H}/../module', '-DMS=5'), 'roads50.ko': module('roads50', 'roads2.c', f'-I{H}/../module', '-DMS=50'), 'roads500.ko': module('roads500', 'roads2.c', f'-I{H}/../module', '-DMS=500')}
PRE = {'all': '0x50014,0x50020,0x50024,0x50038,0x5004c,0x50050,0x50060,0x5003c,0x50040,0x50044,0x50048,0x50034', 'sn': '0x50014,0x50020,0x50024', 'ip': '0x50038,0x5004c,0x50050', 'qup': '0x50060,0x5003c,0x50040,0x50044,0x50048,0x50034',
       'sn1': '0x50014', 'sn4': '0x50020', 'sn5': '0x50024', 'ip0': '0x50038', 'co0': '0x5004c', 'lp0': '0x50050', 'cn1': '0x50060', 'ce0': '0x50034', 'q0': '0x5003c', 'q1': '0x50040', 'q2': '0x50044', 'q3': '0x50048', 'mm': '0x50028,0x5002c', 'cn0': '0x50030', 'sh1': '0x50008', 'acv': '0x50068', 'alc': '0x50054'}
lines = []
for a in sys.argv[2:]:
    if a.startswith('/qdss'): files[a[1:]] = module(a[1:-3], 'qdss.c', '-DSAY=' + a[5:-3])
    if a.startswith('/nap'): files[a[1:]] = module(a[1:-3], 'nap.cpp', *('-D' + {'K': 'KEEP', 'H': 'HOW', 'D': 'DARK', 'N': 'NAP'}[w[0]] + '=' + w[1:] for w in a[4:-3].split('_') if w))   # /napK1_H1.ko
    if a.startswith('/arm') and a != '/arm.ko': files[a[1:]] = module(a[1:-3], 'arm.c', '-DWATCH=' + a[4:-3] + '000')
    if a.startswith('/pre-'): files[a[1:]] = module(a[1:-3], 'roads2.c', f'-I{H}/../module', '-DMS=20', '-DPRE=' + PRE[a[5:-3]])
for a in sys.argv[2:]:
    if a.startswith('mod') and a[3:].isdigit(): lines += ['/lib/modules/' + m for m in flat[:int(a[3:])]]
    elif a[0] == '@' or a[0] == '/': lines.append(a)
    elif a[0] == '-': lines = [l for l in lines if l != '/lib/modules/' + a[1:]]
    else: lines.append('/lib/modules/' + a)
files['list'] = ('\n'.join(lines) + '\n').encode()
out = bytearray(); ino = 1
def put(name, data, mode):
    global ino
    h = '070701' + ''.join('%08X' % x for x in (ino, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(name) + 1, 0)); ino += 1
    out.extend(h.encode() + name.encode() + b'\0'); out.extend(b'\0' * (-len(out) % 4)); out.extend(data); out.extend(b'\0' * (-len(out) % 4))
for d in ('proc', 'sys', 'dev'): put(d, b'', 0o40755)
for n, d in files.items(): put(n, d, 0o100755)
put('TRAILER!!!', b'', 0)
v = open(f'{W}/vrd.cpio', 'rb').read(); open(f'{W}/r.cpio', 'wb').write(v + b'\0' * (-len(v) % 512) + out); run('lz4', '-l', '-1', '-f', '-q', f'{W}/r.cpio', f'{W}/r.lz4'); r = open(f'{W}/r.lz4', 'rb').read()
b = open(os.path.expanduser('~/unixnu-tb321fu/tablet/boot_a'), 'rb').read(); k = struct.unpack_from('<I', b, 8)[0]; kernel = b[4096:4096 + k]; k_size = k; dtb = open(f'{W}/dtb', 'rb').read()
# Header 2, like our macOS images: with 4 the bootloader takes the start program out of init_boot instead of the image.
head = b'ANDROID!' + struct.pack('<10I', k, 0x8000, len(r), 0x4800000, 0, 0, 0x100, 4096, 2, 469762455) + b'\0' * 16 + b'nosoftlockup console=null'.ljust(512, b'\0') + b'\0' * 32 + b'\0' * 1024 + struct.pack('<IQI', 0, 0, 1660) + struct.pack('<IQ', len(dtb), 0x1f00000)
pad = lambda x: x + b'\0' * (-len(x) % 4096)
open(sys.argv[1], 'wb').write(pad(head) + pad(kernel) + pad(r) + pad(dtb))
if '@show' in os.environ.get('SHOW', ''): print('\n'.join(flat))
print(len(flat), 'drivers in order;', len(lines), 'lines;', sys.argv[1])
