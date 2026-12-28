#!/usr/bin/env python3
"""peek.py ADDR[:COUNT] ... - read registers (32 bit) in the recovery's Linux: a kprobe event on uptime_proc_show
fetches them out of areas that some driver has mapped (ws/out/ref/vmalloc.txt, new after each start of the recovery).
Only areas whose clock runs: anything else stops the recovery."""
import re, subprocess, sys, os
R = os.path.expanduser('~/unixnu-tb321fu/ws/out/ref/vmalloc.txt'); ADB = os.path.expanduser('~/Library/Android/sdk/platform-tools/adb'); T = '/sys/kernel/tracing'
maps = []
for l in open(R):
    m = re.match(r'0x([0-9a-f]+)-0x[0-9a-f]+\s+(\d+) .*phys=0x([0-9a-f]+)', l)
    if m: maps.append((int(m[3], 16), int(m[2]) - 4096, int(m[1], 16)))
def va(p):
    for b, n, v in maps:
        if b <= p < b + n: return v + p - b
def peek(addrs):
    out = {}
    addrs = [a for a in addrs if va(a) or print('not mapped %x' % a)]
    for i in range(0, len(addrs), 40):
        part = addrs[i:i + 40]
        ev = 'p:peek uptime_proc_show ' + ' '.join('r%x=@0x%x:x32' % (a, va(a)) for a in part)
        sh = f"cd {T}; echo 0 > events/kprobes/peek/enable 2>/dev/null; echo > kprobe_events; echo > trace; echo '{ev}' > kprobe_events && echo 1 > events/kprobes/peek/enable && cat /proc/uptime > /dev/null; echo 0 > events/kprobes/peek/enable; grep peek: trace; echo > kprobe_events"
        r = subprocess.run([ADB, 'shell', sh], capture_output=True, text=True, timeout=30)
        got = re.findall(r' r([0-9a-f]+)=(\S+)', r.stdout)
        if not got: print('nothing back:', r.stdout[-300:], r.stderr[-300:]); return out
        out.update((int(a, 16), v) for a, v in got)
    return out
if __name__ == '__main__':
    l = []
    for x in sys.argv[1:]:
        a, _, n = x.partition(':'); l += [int(a, 16) + 4 * k for k in range(int(n or '1', 0))]
    for a, v in peek(l).items(): print('%08x %s' % (a, v))
