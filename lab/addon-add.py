"""addon-add.py IN OUT NAME=FILE[:MODE] ... - add new files to an NGPUADD2 add-on, in name order at its end."""
import struct, sys, zlib
src, out, *rest = sys.argv[1:]
d = open(src, 'rb').read()
magic, count, zero, total = struct.unpack_from('<8sIIQ', d)
assert magic == b'NGPUADD2' and not zero and total == len(d), (magic, zero, total, len(d))
pad = lambda b: b + bytes(-len(b) % 8)
names, at = set(), 24
for _ in range(count):
    n, _mode, _size, packed = struct.unpack_from('<IIQQ', d, at); at += 24
    names.add(d[at:at + n].rstrip(b'\0').decode()); at += n + -n % 8 + packed + -packed % 8
assert at == len(d)
body = d[24:]
for item in rest:
    name, _, path = item.partition('=')
    path, _, mode = path.partition(':')
    assert name not in names, name
    names.add(name)
    blob, raw = open(path, 'rb').read(), name.encode() + b'\0'
    data = zlib.compress(blob, 9)
    assert zlib.decompress(data) == blob
    body += struct.pack('<IIQQ', len(raw), int(mode or '644', 8), len(blob), len(data)) + pad(raw) + pad(data)
    print(name, len(blob), '->', len(data))
open(out, 'wb').write(struct.pack('<8sIIQ', magic, count + len(rest), 0, 24 + len(body)) + body)
print(count + len(rest), 'files,', 24 + len(body), 'bytes')
