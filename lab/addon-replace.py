"""addon-replace.py IN OUT NAME FILE [NAME FILE ...] - replace the content of files an NGPUADD2 add-on already holds; +NAME adds a new one (mode 0644)."""
import struct, sys, zlib
src, out, *rest = sys.argv[1:]
new = dict(zip(rest[::2], rest[1::2]))
d = open(src, 'rb').read()
magic, count, zero, total = struct.unpack_from('<8sIIQ', d)
assert magic == b'NGPUADD2' and total in (len(d), len(d) - 24), (magic, total, len(d))
pad = lambda b: b + bytes(-len(b) % 8)
at, body = 24, b''
for _ in range(count):
    n, mode, size, packed = struct.unpack_from('<IIQQ', d, at); at += 24
    raw = d[at:at + n]; at += n + -n % 8
    data = d[at:at + packed]; at += packed + -packed % 8
    name = raw.rstrip(b'\0').decode()
    if name in new:
        blob = open(new.pop(name), 'rb').read(); size, data = len(blob), zlib.compress(blob, 9)
    body += struct.pack('<IIQQ', n, mode, size, len(data)) + pad(raw) + pad(data)
for name in [n for n in new if n.startswith('+')]:
    blob, raw = open(new.pop(name), 'rb').read(), name[1:].encode() + b'\0'
    data = zlib.compress(blob, 9); count += 1
    body += struct.pack('<IIQQ', len(raw), 0o644, len(blob), len(data)) + pad(raw) + pad(data)
assert at == len(d) and not new, (at, len(d), new)
whole = 24 + len(body)
open(out, 'wb').write(struct.pack('<8sIIQ', magic, count, zero, whole if total == len(d) else len(body)) + body)
print(count, 'files,', whole, 'bytes')
