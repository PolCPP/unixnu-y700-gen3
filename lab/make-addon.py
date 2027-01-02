#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make-addon.py - make the add-on (NGPUADD2) from nothing: your tablet's own firmware, linux-firmware and what you built. No older add-on is needed.

  make-addon.py make --stock DIR (--linux DIR | --cn-184) --built DIR [--for stay|everyday] [--without GROUP,...] [--other-firmware] OUT
  make-addon.py list ADDON                 mode, size, start of the sha256 and name of each file in it
  make-addon.py compare ADDON ADDON        what differs
  make-addon.py check                      tests itself with made-up files

What goes in stands in addon-parts.txt beside this script. --for stay (the default) makes what lab/pack-metal.sh wants as addon-stay.bin, everyday all of it.

--stock   your tablet's partitions, each as an image or as a folder with its files: vendor_a.img or vendor_a/, modem_a.img or modem_a/,
          bluetooth_a.img or bluetooth_a/. They are only read. vendor_a.img (EROFS) needs dump.erofs from erofs-utils.
--linux   ZUI 17.0.12.136 with amss.bin, m3.bin and board-2.bin of linux-firmware
--cn-184  CN 1.5.10.184_ST_260208, including the tablet's own PRC Wi-Fi files. No linux-firmware.
--built   what you built, see docs/llm/addon.md
--other-firmware   with --linux only, allow unrecognized firmware of the expected form at packing time.
          The payload and kernel checks still apply.

The add-on holds files of Lenovo and Qualcomm. Do not share it, nor an image made with it."""
import argparse
import contextlib
import hashlib
import importlib.util
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO, PARTS = HERE.parent, HERE / 'addon-parts.txt'
sys.path.insert(0, str(REPO / 'scripts'))
from tb321fu_cn184 import ARCHIVE, BOARD, CN184, REGDB

NEEDED = ('start', 'jobs', 'graphics')


class Stop(Exception):
    pass


def need(ok, text):
    if not ok:
        raise Stop(text)


def pad(data):
    return data + bytes(-len(data) % 8)


def start_of_sum(data):
    return hashlib.sha256(data).hexdigest()[:8]


# ---- the add-on ----
def pack(files):
    body = b''
    for name, mode, data in files:
        raw, packed = name.encode() + b'\0', zlib.compress(data, 9)
        need(len(raw) <= 160, f'{name}: the name is too long')
        body += struct.pack('<IIQQ', len(raw), mode, len(data), len(packed)) + pad(raw) + pad(packed)
    return b'NGPUADD2' + struct.pack('<IIQ', len(files), 0, 24 + len(body)) + body


def unpack(path):
    need(Path(path).is_file(), f'{path} is not there')
    data = Path(path).read_bytes()
    need(data[:8] == b'NGPUADD2' and struct.unpack_from('<Q', data, 16)[0] == len(data), f'{path} is no add-on')
    files, at = [], 24
    for _ in range(struct.unpack_from('<I', data, 8)[0]):
        length, mode, size, packed = struct.unpack_from('<IIQQ', data, at)
        at += 24
        name = data[at:at + length].rstrip(b'\0').decode()
        at += length + -length % 8
        body = zlib.decompress(data[at:at + packed])
        need(len(body) == size, f'{name}: wrong size')
        files.append((name, mode, body))
        at += packed + -packed % 8
    return files


# ---- where files come from ----
def fat16(image, wanted):
    """The files of a FAT16 image whose path matches, read only."""
    data = Path(image).read_bytes()
    sector, per, reserved, tables, roots = struct.unpack_from('<HBHBH', data, 11)
    need(data[510:512] == b'\x55\xaa' and data[54:59] == b'FAT16' and sector and per, f'{image} is no FAT16 image')
    table = reserved * sector
    root = table + tables * struct.unpack_from('<H', data, 22)[0] * sector
    first, cluster = root + (roots * 32 + sector - 1) // sector * sector, sector * per

    def chain(number):
        out, seen = [], set()
        while 2 <= number < 0xfff8:
            need(number not in seen, f'{image}: a file goes round in circles')
            seen.add(number)
            out.append(data[first + (number - 2) * cluster:first + (number - 1) * cluster])
            number, = struct.unpack_from('<H', data, table + 2 * number)
        return b''.join(out)

    def walk(folder, where):
        long = ''
        for at in range(0, len(folder) - 31, 32):
            entry = folder[at:at + 32]
            if entry[0] == 0:
                return
            if entry[0] == 0xe5:
                long = ''
            elif entry[11] == 15:
                long = (entry[1:11] + entry[14:26] + entry[28:32]).decode('utf-16-le').split('\0')[0].replace('\uffff', '') + long
            else:
                name = where + (long or (entry[:8].decode('latin1').strip() + '.' + entry[8:11].decode('latin1').strip()).strip('.').lower())
                long, (number, size) = '', struct.unpack_from('<HI', entry, 26)
                if entry[11] & 8 or entry[0] == 0x2e:
                    continue
                if entry[11] & 16:
                    yield from walk(chain(number), name + '/')
                elif wanted(name):
                    body = chain(number)[:size]
                    need(len(body) == size, f'{image}: {name} ends too early')
                    yield name, body
    return dict(walk(data[root:root + roots * 32], '/'))


class Stock:
    def __init__(self, folder):
        self.folder = Path(folder)

    def read(self, partition, path):
        """{path: contents}: the file, or for NAME.* the parts NAME.mdt, NAME.b00 ..."""
        image, folder = self.folder / f'{partition}.img', self.folder / partition
        parts = path.endswith('.*')
        fits = re.compile(re.escape(path[:-2]) + r'\.(mdt|b\d\d)' if parts else re.escape(path)).fullmatch
        if folder.is_dir():
            at = folder / path.lstrip('/')
            return {'/' + str(f.relative_to(folder)): f.read_bytes() for f in (sorted(at.parent.glob('*')) if at.parent.is_dir() else []) if fits('/' + str(f.relative_to(folder)))}
        need(image.is_file(), f'neither {image} nor the folder {folder} is there')
        if partition != 'vendor_a':
            return fat16(image, fits)
        need(shutil.which('dump.erofs'), 'dump.erofs is missing (erofs-utils), or give vendor_a as a folder')
        got = subprocess.run(['dump.erofs', f'--path={path}', '--cat', str(image)], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        return {path: got.stdout} if got.returncode == 0 and got.stdout else {}


def join(name, parts):
    """NAME.mdt and NAME.bNN -> the one file they were: each part where the program headers say."""
    table = parts.get(f'{name}.mdt', b'')
    need(table[:4] == b'\x7fELF' and len(table) > 64 and table[4] in (1, 2) and table[5] == 1, f'{name}.mdt is missing or no ELF file')
    wide = table[4] == 2
    at, = struct.unpack_from('<Q' if wide else '<I', table, 32 if wide else 28)
    each, count = struct.unpack_from('<HH', table, 54 if wide else 42)
    need(count and at + each * count <= len(table), f'{name}.mdt: strange program headers')
    whole, used = bytearray(), {f'{name}.mdt'}
    for n in range(count):
        if wide:
            place, = struct.unpack_from('<Q', table, at + n * each + 8)
            size, = struct.unpack_from('<Q', table, at + n * each + 32)
        else:
            place, = struct.unpack_from('<I', table, at + n * each + 4)
            size, = struct.unpack_from('<I', table, at + n * each + 16)
        part = parts.get(f'{name}.b{n:02d}', b'')
        used.add(f'{name}.b{n:02d}')
        need(len(part) == size, f'{name}.b{n:02d} has {len(part)} bytes, the header says {size}')
        need(place + size <= 1 << 28, f'{name}: strange place of part {n}')
        whole.extend(bytes(max(0, place + size - len(whole))))
        whole[place:place + size] = part
    need(not set(parts) - used, f'{name}: parts the header does not know: {sorted(set(parts) - used)}')
    return bytes(whole)


def board(data, name):
    """One entry of an ath12k board-2.bin."""
    need(data[:16] == b'QCA-ATH12K-BOARD', 'board-2.bin is no ath12k board file')

    def pieces(block, at=0):
        while at + 8 <= len(block):
            kind, size = struct.unpack_from('<II', block, at)
            yield kind, block[at + 8:at + 8 + size]
            at += 8 + size + -size % 4
    for kind, block in pieces(data, 20):
        names = [] if kind else [body for what, body in pieces(block) if what == 0]
        if name.encode() in names:
            return next(body for what, body in pieces(block) if what == 1)
    raise Stop(f'board-2.bin has no entry {name}')


def prc_board(bdf, regdb):
    # Same API 2 archive as 8gkgcom's radio.py. board.bin is the API 1 fallback.
    def item(kind, data):
        return struct.pack('<II', kind, len(data)) + data + bytes(-len(data) % 4)

    board = item(0, b'bus=pci,variant=Lenovo_TB321FU_PRC') + item(1, bdf)
    regulatory = item(0, b'bus=pci') + item(1, regdb)
    return b'QCA-ATH12K-BOARD\0\0\0\0' + item(0, board) + item(1, regulatory)


def fetch(where, stock, linux, built):
    if where == 'prc-board':
        return prc_board(*(fetch(CN184[name][0], stock, linux, built) for name in (BOARD, REGDB)))
    kind, _, rest = where.partition(':')
    if where == 'empty':
        return b''
    if kind == 'join modem_a':
        return join(rest, stock.read('modem_a', rest + '.*'))
    if kind in ('vendor_a', 'modem_a', 'bluetooth_a'):
        got = stock.read(kind, rest)
        need(rest in got, f'{kind} has no {rest}')
        return got[rest]
    file, _, entry = rest.partition('#')
    path = Path({'linux': linux, 'built': built, 'repo': REPO}[kind]) / file
    need(path.is_file(), f'{path} is not there')
    return board(path.read_bytes(), entry) if entry else path.read_bytes()


# ---- the list ----
def parts(text, purpose, cn184=False):
    rows = []
    for line in text.splitlines():
        if line.strip() and not line.startswith('#'):
            group, when, mode, name, where, known = (word.strip() for word in line.split('|'))
            if when == 'stay' or purpose == 'everyday':
                if cn184 and known:
                    for part in ((name, REGDB) if name == ARCHIVE else (name,)):
                        origin, size, digest = CN184[part]
                        need(len(digest) == 64, f'{part} needs a full SHA-256 for CN .184')
                        rows.append((group, int(mode, 8), part, origin, [str(size), digest]))
                else:
                    rows.append((group, int(mode, 8), name, where, known.split()))
    return rows


def form(name, data):
    """What can be said of a firmware file whose sum is not known."""
    if name.endswith('.mbn'):
        return data[:4] == b'\x7fELF'
    return bool(data) and len(data) < 1 << 26


def make(rows, without, stock, linux, built, other):
    groups = {row[0] for row in rows}
    need(set(without) <= groups, f'no such group here: {sorted(set(without) - groups)}')
    need(not set(without) & set(NEEDED), f'needed for the desktop: {sorted(set(without) & set(NEEDED))}')
    files, wrong, foreign = [], [], []
    for group, mode, name, where, known in rows:
        if group in without:
            continue
        try:
            data = fetch(where, stock, linux, built)
        except Stop as why:
            wrong.append(f'{group}: {name}: {why}')
            continue
        if name.endswith('.txt') and not data.startswith(b'#'):
            wrong.append(f'{group}: {name} must begin with a line of comment (#)')
        if known and len(known[1]) == 64:
            if len(data) != int(known[0]) or hashlib.sha256(data).hexdigest() != known[1]:
                wrong.append(f'{group}: {name} does not match CN .184 ({known[0]} bytes, {known[1][:16]})')
        elif known and (len(data), start_of_sum(data)) != (int(known[0]), known[1]):
            foreign.append(f'{group}: {name}: {len(data)} bytes, {start_of_sum(data)}; the author\'s: {known[0]} bytes, {known[1]}')
            if not form(name, data):
                wrong.append(f'{group}: {name} does not even have the form of such a file')
        files.append((name, mode, data))
    if foreign:
        print('Other firmware than the author\'s, never tried:', *foreign, sep='\n  ')
        need(other or wrong, 'stopped. --other-firmware packs it all the same; or leave the group out with --without')
    need(not wrong, 'nothing written:\n  ' + '\n  '.join(wrong))
    return files


def code_hashes(files):
    spec = importlib.util.spec_from_file_location('payload', REPO / 'scripts/check-tb321fu-payload.py')
    payload = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(payload)
    return [(name, payload.cdhash(data)) for name, mode, data in files if data[:4] == b'\xcf\xfa\xed\xfe']


# ---- its own test ----
def made_up_fat(contents):
    """A FAT16 image with these files in /image, clusters of 512 bytes."""
    clusters, fat = [b''], [0xfff8, 0xffff]

    def put(data):
        first = len(fat)
        blocks = [data[n:n + 512].ljust(512, b'\0') for n in range(0, len(data), 512)] or [b'\0' * 512]
        for n, block in enumerate(blocks):
            clusters.append(block)
            fat.append(0xffff if n == len(blocks) - 1 else first + n + 1)
        return first

    def entry(name, kind, data):
        raw, out = name.encode('utf-16-le') + b'\0\0', []
        raw += b'\xff' * (-len(raw) % 26)
        for n in range(0, len(raw), 26):
            piece = raw[n:n + 26]
            out.append(bytes([n // 26 + 1]) + piece[:10] + b'\x0f\0\0' + piece[10:22] + b'\0\0' + piece[22:])
        return b''.join(reversed(out)) + b'SHORT   BIN' + bytes([kind]) + bytes(14) + struct.pack('<HI', put(data), 0 if kind == 16 else len(data))
    root = entry('image', 16, b''.join(entry(name, 32, data) for name, data in contents.items()))
    table = struct.pack(f'<{len(fat)}H', *fat)
    table += bytes(-len(table) % 512)
    head = bytearray(512)
    struct.pack_into('<HBHBH', head, 11, 512, 1, 1, 1, 512)
    struct.pack_into('<H', head, 22, len(table) // 512)
    head[54:59], head[510:512] = b'FAT16', b'\x55\xaa'
    return bytes(head) + table + root.ljust(512 * 32, b'\0') + b''.join(clusters)


def made_up_elf(wide, blobs):
    each, at = (56, 64) if wide else (32, 52)
    sizes, place, rows = [at + each * (len(blobs) + 1), *map(len, blobs)], 0, b''
    for size in sizes:
        rows += struct.pack('<IIQQQQQQ', 1, 0, place, 0, 0, size, size, 0) if wide else struct.pack('<8I', 1, place, 0, 0, size, size, 0, 0)
        place += size + 100
    head = bytearray(at)
    head[:6] = b'\x7fELF' + bytes([2 if wide else 1, 1])
    struct.pack_into('<Q' if wide else '<I', head, 32 if wide else 28, at)
    struct.pack_into('<HH', head, 54 if wide else 42, each, len(blobs) + 1)
    whole, place, split = b'', 0, [bytes(head) + rows, *blobs]
    for n, blob in enumerate(split):
        whole = whole.ljust(place, b'\0') + blob
        place += len(blob) + 100
    return whole, {'mdt': split[0], **{f'b{n:02d}': blob for n, blob in enumerate(split)}}


def check():
    wrong = []

    def expect(text, got):
        if not got:
            wrong.append(text)
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        stock, linux, built = (root / name for name in ('stock', 'linux', 'built'))
        for folder in (stock / 'vendor_a/firmware', linux, built):
            folder.mkdir(parents=True)
        inside, wholes = {}, []
        for name, wide in (('adsp', False), ('adsp_dtb', True)):
            whole, split = made_up_elf(wide, [os.urandom(700), b'', os.urandom(1300)])
            wholes.append(whole)
            inside |= {f'{name}.{end}': blob for end, blob in split.items() if blob}
        (stock / 'modem_a.img').write_bytes(made_up_fat(inside))
        (stock / 'bluetooth_a.img').write_bytes(made_up_fat({'hm_Long_Name_prc.bin': b'n' * 1025}))
        (stock / 'vendor_a/firmware/a.fw').write_bytes(b'a' * 9)

        def piece(kind, data):
            return struct.pack('<II', kind, len(data)) + data + bytes(-len(data) % 4)
        (linux / 'board-2.bin').write_bytes(b'QCA-ATH12K-BOARD\0mmm' + b''.join(piece(0, piece(0, n) + piece(1, d)) for n, d in ((b'other', b'1'), (b'mine=1,x', b'22'))))
        (built / 'tool').write_bytes(b'#!/bin/sh\n')
        known = f'9 {start_of_sum(b"a" * 9)}'
        text = (f'# made up\nstart | stay | 755 | b/tool | built:tool |\ngraphics | stay | 644 | f/a.fw | vendor_a:/firmware/a.fw | {known}\njobs | stay | 644 | e | empty |\n'
                'sound | stay | 644 | s/adsp.mbn | join modem_a:/image/adsp |\nsound | stay | 644 | s/dtb.mbn | join modem_a:/image/adsp_dtb |\n'
                'bluetooth | stay | 644 | b/nv.bin | bluetooth_a:/image/hm_Long_Name_prc.bin |\nwifi | stay | 644 | w/board.bin | linux:board-2.bin#mine=1,x |\n'
                'late | everyday | 644 | l | repo:lab/addon-parts.txt |\n')

        def attempt(purpose='stay', without=(), other=False):
            quiet = io.StringIO()
            try:
                with contextlib.redirect_stdout(quiet):
                    return make(parts(text, purpose), without, Stock(stock), linux, built, other)
            except Stop as why:
                return str(why)
        good = attempt()
        want = [('b/tool', 0o755, b'#!/bin/sh\n'), ('f/a.fw', 0o644, b'a' * 9), ('e', 0o644, b''), ('s/adsp.mbn', 0o644, wholes[0]), ('s/dtb.mbn', 0o644, wholes[1]),
                ('b/nv.bin', 0o644, b'n' * 1025), ('w/board.bin', 0o644, b'22')]
        expect(f'not the files put in: {good if isinstance(good, str) else [f[0] for f in good]}', good == want)
        (root / 'out').write_bytes(pack(want))
        expect('written and read again it is not the same', unpack(root / 'out') == want)
        expect('everyday has not one file more', len(attempt('everyday')) == len(want) + 1)
        expect('a group cannot be left out', [f[0] for f in attempt(without=['sound'])] == [f[0] for f in want if f[0][0] != 's'])
        expect('a needed group can be left out', isinstance(attempt(without=['graphics']), str))
        expect('an unknown group is taken', isinstance(attempt(without=['nothing']), str))
        (stock / 'vendor_a/firmware/a.fw').write_bytes(b'b' * 9)
        expect('other firmware is taken without being asked', 'stopped' in str(attempt()))
        expect('other firmware is not taken when asked', isinstance(attempt(other=True), list))
        (stock / 'vendor_a/firmware/a.fw').unlink()
        expect('a missing file is no reason to stop', 'nothing written' in str(attempt()))
        (stock / 'vendor_a/firmware/a.fw').write_bytes(b'a' * 9)
        for reason, change in (('a part of the sound firmware is missing', {'adsp.b03': None}), ('a part is too short', {'adsp.b01': b'x'}), ('a part too many', {'adsp.b09': b'x'})):
            (stock / 'modem_a.img').write_bytes(made_up_fat({k: v for k, v in (inside | change).items() if v is not None}))
            expect(f'taken although {reason}', 'nothing written' in str(attempt()))
    for purpose, count in (('stay', 26), ('everyday', 36)):
        rows = parts(PARTS.read_text(), purpose)
        expect(f'{PARTS.name}: {len(rows)} files for {purpose}', len(rows) == count == len({row[2] for row in rows}))
        for row in rows:
            expect(f'{row[3]} is not in this repository', not row[3].startswith('repo:') or (REPO / row[3][5:]).is_file())
    print('\n'.join(wrong) or 'check passed')
    return bool(wrong)


def main():
    if sys.argv[1:] == ['check']:
        return check()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest='what', required=True)
    one = commands.add_parser('make')
    profile = one.add_mutually_exclusive_group(required=True)
    profile.add_argument('--linux')
    profile.add_argument('--cn-184', action='store_true')
    for name in ('stock', 'built'):
        one.add_argument(f'--{name}', required=True)
    one.add_argument('--for', dest='purpose', choices=('stay', 'everyday'), default='stay')
    one.add_argument('--without', default='', help='groups, with commas')
    one.add_argument('--other-firmware', action='store_true')
    one.add_argument('out')
    commands.add_parser('list').add_argument('addon')
    two = commands.add_parser('compare')
    two.add_argument('first')
    two.add_argument('second')
    args = parser.parse_args()
    if args.what == 'list':
        for name, mode, data in unpack(args.addon):
            print(f'{mode:o} {len(data):9d} {start_of_sum(data)} {name}')
        return 0
    if args.what == 'compare':
        first, second = unpack(args.first), unpack(args.second)
        a, b = ({name: (mode, data) for name, mode, data in files} for files in (first, second))
        for name in sorted(a.keys() | b.keys()):
            if a.get(name) != b.get(name):
                says = [f'{x[name][0]:o} {len(x[name][1])} {start_of_sum(x[name][1])}' if name in x else 'not there' for x in (a, b)]
                print(f'{name}: {says[0]} / {says[1]}')
        same = sum(a[name] == b.get(name) for name in a)
        print(f'{same} files the same, of {len(a)} and {len(b)}; order {"the same" if [f[0] for f in first] == [f[0] for f in second] else "different"}; '
              f'the whole file {"the same" if Path(args.first).read_bytes() == Path(args.second).read_bytes() else "different"}')
        return int(a != b)
    need(not (args.cn_184 and args.other_firmware), '--cn-184 requires the complete pinned set and cannot take --other-firmware')
    files = make(parts(PARTS.read_text(), args.purpose, args.cn_184), [g for g in args.without.split(',') if g], Stock(args.stock), args.linux, args.built, args.other_firmware)
    hashes = code_hashes(files)
    need(all(value for _, value in hashes), 'without a signature: ' + ', '.join(name for name, value in hashes if not value))
    data = pack(files)
    with os.fdopen(os.open(args.out, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), 'wb') as out:
        out.write(data)
    print(f'{args.out}: {len(files)} files, {len(data)} bytes. Do not share it.')
    print('These programs must be in the trust cache (UniXNU: scripts/trust-append-module.py IN OUT HASH...):')
    for name, value in hashes:
        print(f'  {value.hex()} {name}')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Stop as why:
        sys.exit(f'make-addon.py: {why}')
