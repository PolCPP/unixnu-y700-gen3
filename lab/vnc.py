"""vnc.py HOST NAME_FILE PASSWORD_FILE OUT.png [ACTION ...] - look at and use the tablet over macOS Screen Sharing.
ACTIONs run first, in order: click:X,Y  move:X,Y (pixels of the picture)  type:TEXT  key:cmd+space  wait:SECONDS"""
import hashlib, os, socket, struct, subprocess, sys, time, zlib
host, name_file, password_file, out, *actions = sys.argv[1:]
KEYS = {'return': 0xff0d, 'esc': 0xff1b, 'tab': 0xff09, 'space': 0x20, 'delete': 0xff08, 'left': 0xff51, 'up': 0xff52, 'right': 0xff53,
        'down': 0xff54, 'cmd': 0xffeb, 'ctrl': 0xffe3, 'alt': 0xffe9, 'shift': 0xffe1}
s = socket.create_connection((host, 5900), 8); s.settimeout(8); s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
def take(n):
    b = bytearray()
    while len(b) < n:
        c = s.recv(min(1 << 20, n - len(b)))
        if not c: sys.exit('connection closed')
        b += c
    return bytes(b)
take(12); s.sendall(b'RFB 003.889\n')
n = take(1)[0]
if not n: sys.exit('refused: ' + take(struct.unpack('>I', take(4))[0]).decode())
types = list(take(n))
if out == '-': sys.exit(f'login methods {types}')
if 30 not in types: sys.exit(f'no Diffie-Hellman login among {types}')
s.sendall(b'\x1e')
generator, length = struct.unpack('>HH', take(4)); prime = int.from_bytes(take(length), 'big'); peer = int.from_bytes(take(length), 'big')
secret = int.from_bytes(os.urandom(length), 'big') % prime
key = hashlib.md5(pow(peer, secret, prime).to_bytes(length, 'big')).hexdigest()
plain = b''
for f in (name_file, password_file):
    v = open(f).read().strip('\r\n').encode() + b'\0'; plain += v + os.urandom(64 - len(v))
# The key is a one-time one for this login, so it may stand in the arguments; the clear text goes through the pipe.
cipher = subprocess.run(['openssl', 'enc', '-aes-128-ecb', '-nopad', '-K', key], input=plain, capture_output=True, check=True).stdout
s.sendall(cipher + pow(generator, secret, prime).to_bytes(length, 'big'))
if struct.unpack('>I', take(4))[0]:
    try: why = take(struct.unpack('>I', take(4))[0]).decode()
    except SystemExit: why = 'no reason'
    sys.exit('login refused: ' + why)
s.sendall(b'\1'); w, h = struct.unpack('>HH', take(4)); take(16); take(struct.unpack('>I', take(4))[0])
s.sendall(struct.pack('>BxxxBBBBHHHBBBxxx', 0, 32, 24, 0, 1, 255, 255, 255, 0, 8, 16))
s.sendall(struct.pack('>BxHiii', 2, 3, 6, 0, -223))
def press(code, down): s.sendall(struct.pack('>BBxxI', 4, down, code)); time.sleep(0.02)
def pointer(x, y, b): s.sendall(struct.pack('>BBHH', 5, b, x, y)); time.sleep(0.06)
def picture():
    global w, h
    buffer = bytearray(w * h * 4); inflate = zlib.decompressobj(); s.sendall(struct.pack('>BBHHHH', 3, 0, 0, 0, w, h)); seen = 0
    end = time.time() + 25
    while seen < w * h and time.time() < end:
        kind = take(1)[0]
        if kind == 0:
            count = struct.unpack('>xH', take(3))[0]
            for _ in range(count):
                x, y, rw, rh, enc = struct.unpack('>HHHHi', take(12))
                if enc == -223: w, h = rw, rh; buffer = bytearray(w * h * 4); seen = 0; s.sendall(struct.pack('>BBHHHH', 3, 0, 0, 0, w, h)); continue
                if enc == 0: data = take(rw * rh * 4)
                elif enc == 6: data = picture.z.decompress(take(struct.unpack('>I', take(4))[0]))
                else: sys.exit(f'encoding {enc}')
                for r in range(rh):
                    a = ((y + r) * w + x) * 4; buffer[a:a + rw * 4] = data[r * rw * 4:(r + 1) * rw * 4]
                seen += rw * rh
        elif kind == 1: _, c = struct.unpack('>xHH', take(5)); take(c * 6)
        elif kind == 3: take(struct.unpack('>xxxI', take(7))[0])
        elif kind != 2: sys.exit(f'message {kind}')
    return buffer
picture.z = zlib.decompressobj()
if actions: picture(); time.sleep(3)  # input sent right after connecting is lost
for a in actions:
    what, _, v = a.partition(':')
    if what in ('click', 'menu', 'move'):
        x, y = map(int, v.split(',')); pointer(x, y, 0)
        if what == 'click': pointer(x, y, 1); pointer(x, y, 0)
        elif what == 'menu': pointer(x, y, 2); time.sleep(0.15); pointer(x, y, 0)
    elif what == 'type':
        time.sleep(0.6)
        for c in v: press(ord(c), 1); press(ord(c), 0); time.sleep(0.02)  # faster than this, macOS loses some
    elif what == 'key':
        codes = [KEYS.get(k) or ord(k) for k in v.split('+')]
        for c in codes: press(c, 1)
        for c in reversed(codes): press(c, 0)
    elif what == 'drag':                                                  # x1,y1,x2,y2,seconds: held, back and forth every 1.4 s, 120 steps a second
        x, y, x2, y2, secs = (float(k) for k in v.split(',')); pointer(int(x), int(y), 0); time.sleep(.2); pointer(int(x), int(y), 1); t0 = time.time()
        while (t := time.time() - t0) < secs:
            p = t / 1.4 % 2; p = 2 - p if p > 1 else p; pointer(int(x + (x2 - x) * p), int(y + (y2 - y) * p), 1); time.sleep(1 / 120)
        pointer(int(x), int(y), 1); time.sleep(.1); pointer(int(x), int(y), 0)
    elif what == 'wait': time.sleep(float(v))
for _ in range(8):  # the server's first frames are often black
    b = picture()
    if any(b[0:len(b) - 3:3988]) or any(b[1::3988]): break
    time.sleep(0.7)
rgb = bytearray(w * h * 3); rgb[0::3] = b[0::4]; rgb[1::3] = b[1::4]; rgb[2::3] = b[2::4]
rows = b''.join(b'\0' + bytes(rgb[i:i + w * 3]) for i in range(0, len(rgb), w * 3))
part = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(rows, 3)) + part(b'IEND', b''))
print(f'{w}x{h} {out}', 'BLACK' if not any(rgb[::997]) else '')
