import sys; sys.path.insert(0, __file__.rsplit('/', 1)[0])
from cam import *
b = Bench(); supplies(b); clocks(b); s = control(b); c0 = bus0(b)
for name in ('rear', 'macro'):
    cam = CAMERAS[name]; power(b, s, cam)
    for a in (cam['addr'], 0x10, 0x20, 0x30, 0x31, 0x36, 0x37, 0x3c):
        r = c0.read(cam['line'], a, cam['ident'], 2); print(name, hex(a), r if isinstance(r, str) else 'ID ' + r.hex())
        if not isinstance(r, str): break
