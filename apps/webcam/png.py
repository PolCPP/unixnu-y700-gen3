#!/usr/bin/env python3
# png.py IN.yuyv OUT.png - the webcam's 1280x720 picture (YUY2, video range, BT.709) as a half size PNG, and its levels
import sys, zlib, struct
W, H = 1280, 720; d = open(sys.argv[1], 'rb').read(); rows = []; lo, hi, total = 255, 0, 0
c = lambda x: 0 if x < 0 else 255 if x > 255 else int(x)
for j in range(0, H, 2):
    row = bytearray(b'\0'); line = d[j * W * 2:(j + 1) * W * 2]
    for i in range(0, W * 2, 4):
        y0, u, y1, v = line[i:i + 4]; y = (y0 + y1) / 2; lo, hi, total = min(lo, y), max(hi, y), total + y
        y = (y - 16) * 1.164; u -= 128; v -= 128
        row += bytes((c(y + 1.793 * v), c(y - .213 * u - .533 * v), c(y + 2.112 * u)))
    rows.append(bytes(row))
k = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + k(b'IHDR', struct.pack('>IIBBBBB', W // 2, H // 2, 8, 2, 0, 0, 0)) + k(b'IDAT', zlib.compress(b''.join(rows))) + k(b'IEND', b''))
print('brightness lowest', lo, 'average', round(total / (W // 2 * H // 2), 1), 'highest', hi)
