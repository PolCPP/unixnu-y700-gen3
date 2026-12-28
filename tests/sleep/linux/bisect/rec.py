#!/usr/bin/env python3
"""rec.py OUT - the tablet's whole recovery as a start image from memory, without the drivers that keep a frozen tablet from coming back
(watchdog, dump, restart reason), and with mark.ko first (restart mark = bootloader, no watchdog)."""
import os, re, struct, subprocess, sys
sys.argv, out_path = [sys.argv[0], '/dev/null', '@end'], sys.argv[1]
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'make.py')).read())     # module(), put(), W, H, kernel, dtb, pad
X = 'qcom-dload-mode gh_virt_wdt qcom_wdt_core qcom-reboot-reason reboot-mode qcom-pon core_hang_detect dmesg_dumper'.split(); X = {x + '.ko' for x in X}
M = f'{W}/v/lib/modules/'
deps = {l.split(':')[0]: l for l in open(M + 'modules.dep')}
bad = {k for k, l in deps.items() if {os.path.basename(p) for p in re.split(r'[:\s]+', l.strip())} & X}; names = {os.path.basename(b) for b in bad}
print('left out:', ' '.join(sorted(names)))
load = ['mark.ko'] + [l.strip() for l in open(M + 'modules.load.recovery') if l.strip() and l.strip() not in names]
pre = next(iter(deps)); base = pre[:pre.rindex('/') + 1] if '/' in pre else ''
print('path style', pre)
out = bytearray(); ino = 900000
real = open(f'{W}/init.twrp', 'rb').read(); key = b'androidboot.force_normal_boot'; print('patched', real.count(key), 'places'); real = real.replace(key, b'androidboot.force_normal_booX')
put('system/bin/init', real, 0o100755)
put('lib/modules/mark.ko', module('mark', 'arm.c', '-DWATCH=0'), 0o100644)
put('lib/modules/modules.load.recovery', ('\n'.join(load) + '\n').encode(), 0o100644)
put('lib/modules/modules.dep', (''.join(l for k, l in deps.items() if k not in bad) + f'{base}mark.ko:\n').encode(), 0o100644)
for k in ('arm.ko', 'roads5.ko', 'roads50.ko', 'roads500.ko'): put('lib/modules/' + k, files[k], 0o100644)
put('TRAILER!!!', b'', 0)
p512 = lambda b: b + b'\0' * (-len(b) % 512)
open(f'{W}/rr.cpio', 'wb').write(p512(open(f'{W}/vrd.cpio', 'rb').read()) + p512(open(f'{W}/rd.cpio', 'rb').read()) + out); run('lz4', '-l', '-9', '-f', '-q', f'{W}/rr.cpio', f'{W}/rr.lz4'); r = open(f'{W}/rr.lz4', 'rb').read()
cmd = b'nosoftlockup video=vfb:640x400,bpp=32,memsize=3072000 androidboot.hardware=qcom androidboot.memcg=1 androidboot.usbcontroller=a600000.dwc3 androidboot.hypervisor.protected_vm.supported=true androidboot.console=0'
head = b'ANDROID!' + struct.pack('<10I', k_size, 0x8000, len(r), 0x4800000, 0, 0, 0x100, 4096, 2, 469762455) + b'\0' * 16 + cmd.ljust(512, b'\0') + b'\0' * 32 + b'\0' * 1024 + struct.pack('<IQI', 0, 0, 1660) + struct.pack('<IQ', len(dtb), 0x1f00000)
open(out_path, 'wb').write(pad(head) + pad(kernel) + pad(r) + pad(dtb)); print(len(r) >> 20, 'MB start disk', out_path)
