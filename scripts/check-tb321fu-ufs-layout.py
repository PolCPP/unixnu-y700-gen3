#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read saved TB321FU inputs on a host. Identify a reference layout, never authorize a write.

Sources: board.toml, docs/llm/hardware.md, docs/STORAGE.md and lab/split.py (12/256), CN .184 rawprogram0.xml
and https://github.com/Nothing1024/y700-gen3-macos/issues/16#issuecomment-8255065556 (16/512).
The two .184 tails were checked before and after a 150 GiB split on the same tablet, the three .136 tails on saved tables of one 12/256 tablet.
"""
import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path

BLOCK = 4096
MIB = 1 << 20
BASES = (0x880000000, 0x8b0000000, 0x8c0000000)
# Reference DTB digests only. An individual DTB does not identify a complete OS build.
DTB_136 = '069b18f2f34da7b81ca95a3459add999d6f6a22e670b0ba2380fdcd27cf9869b'
DTB_184 = '5a371e2f7bf02524113457ff42f134798f1390da880f44632278ab7c1d66bf5b'
# Names and lengths in the CN .184 factory description. Never use these to create entries.
PREFIX = (('proinfo', 768), ('lenovolock', 128), ('lenovocust', 76800), ('lenovoraw', 4096),
          ('ssd', 2), ('persist', 8192), ('misc', 256), ('keystore', 128), ('frp', 128),
          ('super', 3407872), ('vbmeta_system_a', 16), ('vbmeta_system_b', 16),
          ('metadata', 16384), ('rawdump', 65536), ('pstoredump', 32768))


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def upper_runs(reg):
    require(reg and len(reg) % 16 == 0, 'expected /memory/reg with two address and two size cells')
    runs = []
    for base, size in sorted(struct.iter_unpack('>QQ', reg)):
        if not size:
            continue
        require(base + size <= 1 << 64 and (not runs or base >= runs[-1][1]), 'invalid or overlapping RAM')
        if runs and base == runs[-1][1]:
            runs[-1][1] += size
        else:
            runs.append([base, base + size])
    return [(b, end - b) for b, end in runs if end > BASES[0]]


def gpt(data, blocks, backup):
    # UEFI GPT, 6 leading or 5 trailing blocks. The CRC covers the declared array only.
    require(len(data) == (5 if backup else 6) * BLOCK, 'wrong GPT capture length')
    pos = (4 if backup else 1) * BLOCK
    header = bytearray(data[pos:pos + 92])
    magic, revision, size, crc, reserved, here, other, first, last, disk, lba, count, width, array_crc = struct.unpack('<8s4I4Q16sQ3I', header)
    header[16:20] = bytes(4)
    require((magic, revision, size, reserved) == (b'EFI PART', 0x10000, 92, 0) and zlib.crc32(header) == crc, 'bad GPT header or CRC')
    expected = (blocks - 1, 1, blocks - 5) if backup else (1, blocks - 1, 2)
    require((here, other, lba) == expected and (first, last) == (6, blocks - 6), 'GPT addresses disagree with disk size')
    require(any(disk) and count == 32 and width == 128, 'unknown GPT geometry')
    offset = 0 if backup else 2 * BLOCK
    entries = data[offset:offset + count * width]
    require(zlib.crc32(entries) == array_crc, 'bad GPT entry array CRC')
    return disk, entries


def tail(entries, blocks):
    parts = []
    ids = set()
    for slot, (kind, uid, lo, hi, _, name) in enumerate(struct.iter_unpack('<16s16sQQQ72s', entries)):
        if not any(kind):
            continue
        require(slot == len(parts) and any(uid) and uid not in ids, 'missing slot or invalid partition ID')
        ids.add(uid)
        require(6 <= lo <= hi <= blocks - 6, 'partition outside usable LBAs')
        parts.append((name.decode('utf-16le').rstrip('\0'), lo, hi))
    cursor = 6
    for (name, lo, hi), (label, length) in zip(parts, PREFIX):
        require((name, lo, hi) == (label, cursor, cursor + length - 1), 'unrecognized partition prefix')
        cursor = hi + 1
    require(len(parts) >= 16 and parts[15][:2] == ('userdata', cursor), 'expected userdata in slot 16')
    return parts[15:]


def identify(model, reg, digest, disk_bytes, primary, backup):
    require(model in ('TB321FU', 'TB321FU_PRC'), 'unsupported model')
    blocks, remainder = divmod(disk_bytes, BLOCK)
    require(not remainder and blocks in (60884992, 123365376), 'unsupported sda capacity')
    disk, entries = gpt(primary, blocks, False)
    require((disk, entries) == gpt(backup, blocks, True), 'GPT copies disagree')
    parts = tail(entries, blocks)
    sizes, expected = ((759, 143, 13312), DTB_184) if blocks == 123365376 else ((761, 163, 9216), DTB_136)
    require(upper_runs(reg) == [(base, mib * MIB) for base, mib in zip(BASES, sizes)], 'upper RAM does not match disk profile')
    require(digest in (DTB_136, DTB_184), 'unrecognized firmware DTB')
    require(digest == expected, 'known firmware DTB, unverified with this RAM and disk')
    if blocks == 123365376:
        if parts == [('userdata', 3613096, 123365370)]:
            return '16/512', 'CN .184', 'userdata-to-end'
        if parts == [('userdata', 3613096, 84043519), ('unixnu', 84043520, 123365119)]:
            return '16/512', 'CN .184', 'unixnu-present'
    else:
        if parts == [('userdata', 3613096, 60884986)]:
            return '12/256', 'ZUI .136', 'userdata-to-end'
        if parts == [('userdata', 3613096, 34670335), ('unixnu', 34670336, 60884986)]:
            return '12/256', 'ZUI .136', 'unixnu-present'
        if parts == [('userdata', 3613096, 23144447), ('unixnu', 34670336, 60884986), ('unixnu_ext', 23144448, 34670335)]:
            return '12/256', 'ZUI .136', 'unixnu-and-extension-present'
    raise ValueError('unrecognized partition layout')


def read(path, limit):
    require(path.is_file() and not path.is_symlink() and 0 < path.stat().st_size <= limit, 'expected a local capture of the right size')
    return path.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--model', required=True, help='recorded Android model')
    parser.add_argument('--disk-bytes', required=True, type=int, help='independently recorded size of sda in bytes')
    for name in ('memory-reg', 'dtb', 'primary', 'backup'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    result = {'install_allowed': False}
    try:
        profile, dtb, layout = identify(args.model, read(args.memory_reg, BLOCK), hashlib.sha256(read(args.dtb, 16 * MIB)).hexdigest(),
                                        args.disk_bytes, read(args.primary, 6 * BLOCK), read(args.backup, 5 * BLOCK))
    except (OSError, UnicodeError):
        result.update(status='stop', reason='unreadable input or invalid GPT name')
        code = 2
    except ValueError as exc:
        result.update(status='stop', reason=str(exc))
        code = 2
    else:
        occupied = layout != 'userdata-to-end'
        result.update(status='stop-existing' if occupied else 'inventory-only', profile=profile, dtb_reference=dtb, layout=layout)
        code = 3 if occupied else 0
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == '__main__':
    raise SystemExit(main())
