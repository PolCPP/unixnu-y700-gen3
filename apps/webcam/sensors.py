#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""sensors.py FRONT.bin REAR.bin OUT.txt   the webcam's settings, from your own tablet's camera files
sensors.py check                        the same with two made-up files, to see that this program works

The two files lie in Android's vendor partition, folder /lib64/camera (in Android /vendor/lib64/camera):
    com.qti.sensormodule.kirby_txd_sc820cs_front.bin    front, SmartSens SC820CS
    com.qti.sensormodule.kirby_lce_gc13a0_main.bin      rear, GalaxyCore GC13A0
Give - for a camera you leave out. This program only reads them. It holds no setting of a sensor: it finds the lists by what is in them,
and stops when there is not exactly one that fits. What it writes is Lenovo's: keep it to yourself.

Not in the result: the part [rear lens]. Without it the lens stays at rest and the camera works. Its far and near positions are in a memory of your
camera, not in these files. Other sensors (there are files for more) are not supported by camera.c, so they are refused here.

The file: at 0x98 the number of sections, then for each its kind, place and size. Kind 3 is an index of pieces (number, place in the data, size, number
again), kind 1 the data. A list of settings is a piece of ten words a row: slave address (count, piece), register, value (count, piece), two kinds,
what to do (0: write), pause in microseconds (count, piece). Where the two numbers of an index entry differ, it stands for another piece's data."""
import os
import struct
import sys
import tempfile
from pathlib import Path

# name in camera.c, part of the file's name, registers of the picture's width and height, the size camera.c expects
CAMERAS = (('front', 'sc820cs', 0x3208, 0x320a, (1632, 1224)), ('rear', 'gc13a0', 0x034c, 0x034e, (2104, 1560)))
RESET, STREAM = 0x0103, 0x0100


def need(ok, text):
    if not ok:
        raise SystemExit(f'sensors.py: {text}')


def words(data, at, count):
    need(0 <= at and at + 4 * count <= len(data), 'the file ends too early')
    return struct.unpack_from(f'<{count}I', data, at)


def lists(data):
    """-> {piece: [(register, value, pause)]}, only lists that do nothing but write one byte to a 16-bit register."""
    need(data[:16] == b'QTI Chromatix He', 'not a camera file of this kind')
    count, = words(data, 0x98, 1)
    need(2 <= count <= 16, f'{count} sections')
    parts = [words(data, 0x9c + 12 * n, 3) for n in range(count)]
    index, body = ([(at, size) for kind, at, size in parts if kind == want] for want in (3, 1))
    need(len(index) == len(body) == 1, 'not one index and one data section')
    (index, size), (base, room) = index[0], body[0]
    need(size % 16 == 0 and base + room <= len(data), 'strange sections')
    pieces, own = {}, []
    for at in range(index, index + size, 16):
        number, place, length, again = words(data, at, 4)
        if number in pieces:
            continue
        need(place + length <= room, f'piece {number} lies outside')
        pieces[number] = data[base + place:base + place + length]
        if number == again:
            own.append(number)

    def value(many, piece):
        return words(pieces[piece], 0, 1)[0] if many == 1 and len(pieces.get(piece, b'')) >= 4 else None

    found = {}
    for number in own:
        piece, rows = pieces[number], []
        if not piece or len(piece) % 40:
            continue
        for at in range(0, len(piece), 40):
            _, _, register, many, where, wide, size, what, pauses, pause = words(piece, at, 10)
            got, wait = value(many, where), value(pauses, pause) if pauses else 0
            if (wide, size, what) != (2, 1, 0) or got is None or wait is None or not 0 < register <= 0xffff or got > 0xff or wait > 1000000:
                break
            rows.append((register, got, wait))
        else:
            found[number] = rows
    return found


def one(what, fitting):
    need(fitting, f'no list for {what}')
    need(all(rows == fitting[0] for rows in fitting), f'{len(fitting)} different lists for {what}: which one is right has to be looked up by hand')
    return fitting[0]


def choose(name, data, width, height, size):
    """-> (settings for the picture, the start). The first may need the sensor's basic settings before it: the longest list."""
    every = list(lists(data).values())

    def shown(rows):
        last = {register: value for register, value, _ in rows}
        return tuple(last.get(at, 0) << 8 | last.get(at + 1, 0) for at in (width, height))

    mode = one(f'{name}, {size[0]} x {size[1]}', [rows for rows in every if shown(rows) == size])
    if not any(row[:2] == (RESET, 1) for row in mode[:4]):
        most = max(len(rows) for rows in every)
        need(most > len(mode), f'{name}: no basic settings')
        mode = one(f'{name}, basic settings', [rows for rows in every if len(rows) == most]) + mode
    start = one(f'{name}, start', [rows for rows in every if len(rows) < 8 and any(row[:2] == (STREAM, 1) for row in rows)])
    return mode, start


def convert(files):
    text = ["# The cameras' own settings, from the tablet: not for sharing."]
    for (name, sensor, width, height, size), file in zip(CAMERAS, files):
        if file == '-':
            continue
        need(sensor in Path(file).name, f'{file} is not the file of the {name} sensor {sensor.upper()}; no other is supported')
        mode, start = choose(name, Path(file).read_bytes(), width, height, size)
        print(f'{name}: {len(mode)} settings for {size[0]} x {size[1]}, {len(start)} for the start')
        for title, rows in ((name, mode), (f'{name} on', start)):
            text += [f'[{title}]', *(f'{register:x} {value:x} {pause}' for register, value, pause in rows), '']
    need(len(text) > 1, 'no camera given')
    return '\n'.join(text)


def made_up(everything):
    """A file with these lists [(register, value, pause)], all numbers invented."""
    data, index = b'', b''
    number = 1

    def add(piece):
        nonlocal data, index, number
        index += struct.pack('<4I', number, len(data), len(piece), number)
        data += piece
        number += 1
        return number - 1
    for rows in everything:
        add(b''.join(struct.pack('<10I', 0, add(b''), r, 1, add(struct.pack('<I', v)), 2, 1, 0, int(p > 0), add(struct.pack('<I', p))) for r, v, p in rows))
    head = b'QTI Chromatix Header'.ljust(0x98, b'\0') + struct.pack('<7I', 2, 3, 0xb4, len(index), 1, 0xb4 + len(index), len(data))
    return head + index + data


def check():
    def sized(at, width, height):
        return [(at, width >> 8, 0), (at + 1, width & 255, 0), (at + 2, height >> 8, 0), (at + 3, height & 255, 0)]
    front = [(RESET, 1, 5000), (0x3101, 7, 0), *sized(0x3208, 1632, 1224)]
    basic, rear = [(0x3000 + n, n, 0) for n in range(40)], [(0x0301, 3, 20), *sized(0x034c, 2104, 1560)]
    start, stop = [(STREAM, 1, 0), (0x0200, 9, 30)], [(STREAM, 0, 0)]
    good = ([front, [(RESET, 1, 0), *sized(0x3208, 3264, 1836)], start, stop], [basic, rear, [(0x0301, 3, 0), *sized(0x034c, 4208, 3120)], start[:1], stop])
    with tempfile.TemporaryDirectory() as folder:
        names = [os.path.join(folder, n) for n in ('x_sc820cs_front.bin', 'x_gc13a0_main.bin')]

        def run(contents, order=(0, 1)):
            for name, rows in zip(names, contents):
                Path(name).write_bytes(rows if isinstance(rows, bytes) else made_up(rows))
            try:
                return convert([names[n] for n in order])
            except SystemExit as why:
                return f'STOP {why}'
        part, read = None, {}
        for line in run(good).splitlines():
            if line.startswith('['):
                part = read.setdefault(line[1:-1], [])
            elif line and line[0] != '#':
                a, b, c = line.split()
                part.append((int(a, 16), int(b, 16), int(c)))
        wrong = [] if read == {'front': front, 'front on': start, 'rear': basic + rear, 'rear on': start[:1]} else ['the lists are not those put in']
        other = [(RESET, 1, 0), (0x3101, 8, 0), *sized(0x3208, 1632, 1224)]
        whole = made_up(good[0])
        for text, contents, order in (('two different lists of one size', ([*good[0], other], good[1]), (0, 1)), ('no list of that size', (good[0][1:], good[1]), (0, 1)),
                                      ('no start', (good[0], good[1][:3]), (0, 1)), ('files the wrong way round', good, (1, 0)),
                                      ('half a file', (whole[:len(whole) // 2], good[1]), (0, 1)), ('another kind of file', (b'x' * 500, good[1]), (0, 1))):
            if not run(contents, order).startswith('STOP'):
                wrong.append(f'taken although wrong: {text}')
    print('\n'.join(wrong) or 'check passed: 4 lists right, 6 wrong inputs refused')
    return bool(wrong)


if __name__ == '__main__':
    if sys.argv[1:] == ['check']:
        sys.exit(check())
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    result = convert(sys.argv[1:3])
    with os.fdopen(os.open(sys.argv[3], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), 'w') as out:
        out.write(result)
    print(f'{sys.argv[3]}: written, readable only by you. Do not share it.')
