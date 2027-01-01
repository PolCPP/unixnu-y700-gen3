# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic /memory/reg and GPT records for scripts/check-tb321fu-ufs-layout.py. See that file for sources."""
import contextlib
import hashlib
import importlib.util
import io
import json
import sys
import tempfile
import struct
import unittest
import zlib
from pathlib import Path
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('variant', Path(__file__).with_name('check-tb321fu-ufs-layout.py'))
v = importlib.util.module_from_spec(spec)
spec.loader.exec_module(v)
BLOCK = 4096
SMALL, LARGE = 60884992, 123365376
FACTORY = [('userdata', 3613096, 123365370)]
SPLIT = [('userdata', 3613096, 84043519), ('unixnu', 84043520, 123365119)]
FACTORY_SMALL = [('userdata', 3613096, 60884986)]
ORIGINAL = [('userdata', 3613096, 34670335), ('unixnu', 34670336, 60884986)]
EXTENDED = [('userdata', 3613096, 23144447), ('unixnu', 34670336, 60884986), ('unixnu_ext', 23144448, 34670335)]


def ram(a=759, b=143, c=13312):
    # The last run is split in two. The zero-length record and order do not matter.
    return b''.join(struct.pack('>QQ', base, mib << 20) for base, mib in
                    [(0xa00000000, c - 5120), (0x880000000, a), (0, 0), (0x8c0000000, 5120), (0x8b0000000, b)])


def pair(parts=FACTORY, blocks=LARGE, disk=b'd' * 16, alter=None, count=32):
    rows = []
    first = 6
    for name, length in v.PREFIX:
        rows.append((name, first, first + length - 1))
        first += length
    rows.extend(parts)
    if alter:
        rows[alter[0]] = alter[1]
    entries = b''.join(struct.pack('<16s16sQQQ72s', b't' * 16, bytes([i + 1]) * 16, start, end, 0,
                                   name.encode('utf-16le')) for i, (name, start, end) in enumerate(rows)).ljust(count * 128, b'\0')

    def header(here, other, lba):
        data = bytearray(struct.pack('<8s4I4Q16sQ3I', b'EFI PART', 65536, 92, 0, 0, here, other, 6, blocks - 6,
                                     disk, lba, count, 128, zlib.crc32(entries)))
        struct.pack_into('<I', data, 16, zlib.crc32(data))
        return data.ljust(BLOCK, b'\0')

    return (bytes(BLOCK) + header(1, blocks - 1, 2) + entries.ljust(4 * BLOCK, b'\0'),
            entries.ljust(4 * BLOCK, b'\0') + header(blocks - 1, 1, blocks - 5))


class Variant(unittest.TestCase):
    def test_inventory_never_grants_write_access(self):
        with tempfile.TemporaryDirectory() as tmp:
            argv = ['check', '--model', 'TB321FU_PRC']
            files = [Path(tmp) / s for s in ('memory-reg', 'dtb', 'primary', 'backup')]
            for path in files:
                argv += ['--' + path.name, str(path)]
            dtb = b'fixture'
            for size, parts, code, status in (
                (LARGE, FACTORY, 0, 'inventory-only'), (LARGE, SPLIT, 3, 'stop-existing'),
                (SMALL, ORIGINAL, 3, 'stop-existing'), (SMALL, EXTENDED, 3, 'stop-existing'),
                (SMALL, FACTORY_SMALL, 0, 'inventory-only'), (SMALL, [('userdata', 3613096, 60884985)], 2, 'stop'),
                (LARGE, [('private-name', 3613096, 123365370)], 2, 'stop'),
            ):
                reg, pin = (ram(), 'DTB_184') if size == LARGE else (ram(761, 163, 9216), 'DTB_136')
                inputs = (reg, dtb, *pair(parts, size))
                for path, data in zip(files, inputs):
                    path.write_bytes(data)
                out = io.StringIO()
                call = argv + ['--disk-bytes', str(size * BLOCK)]
                with self.subTest(size=size, parts=parts), patch.object(sys, 'argv', call), contextlib.redirect_stdout(out), \
                        patch.object(v, pin, hashlib.sha256(dtb).hexdigest()):
                    self.assertEqual(v.main(), code)
                    record = json.loads(out.getvalue())
                    self.assertIs(record['install_allowed'], False)
                    self.assertEqual(record['status'], status)
                    if code != 2:
                        self.assertEqual(record['profile'], '16/512' if size == LARGE else '12/256')
                    self.assertNotIn(tmp, out.getvalue())
                    self.assertNotIn('private-name', out.getvalue())
                    self.assertEqual(set(Path(tmp).iterdir()), set(files))
                    self.assertEqual(tuple(p.read_bytes() for p in files), inputs)

    def test_examples(self):
        for parts, size, reg, digest, layout in (
            (FACTORY, LARGE, ram(), v.DTB_184, 'userdata-to-end'),
            (SPLIT, LARGE, ram(), v.DTB_184, 'unixnu-present'),
            (FACTORY_SMALL, SMALL, ram(761, 163, 9216), v.DTB_136, 'userdata-to-end'),
            (ORIGINAL, SMALL, ram(761, 163, 9216), v.DTB_136, 'unixnu-present'),
            (EXTENDED, SMALL, ram(761, 163, 9216), v.DTB_136, 'unixnu-and-extension-present'),
        ):
            with self.subTest(layout=layout):
                self.assertEqual(v.identify('TB321FU_PRC', reg, digest, size * BLOCK, *pair(parts, size))[2], layout)

    def test_model_and_firmware_reasons(self):
        unknown = '0' * 64
        with self.assertRaisesRegex(ValueError, '^unsupported model$'):
            v.identify('other', ram(), unknown, LARGE * BLOCK, *pair())
        for size, reg, parts, other in (
            (LARGE, ram(), FACTORY, v.DTB_136),
            (SMALL, ram(761, 163, 9216), FACTORY_SMALL, v.DTB_184),
        ):
            with self.subTest(size=size), self.assertRaisesRegex(ValueError, '^unrecognized firmware DTB$'):
                v.identify('TB321FU_PRC', reg, unknown, size * BLOCK, *pair(parts, size))
            with self.subTest(size=size), self.assertRaisesRegex(ValueError, '^known firmware DTB, unverified with this RAM and disk$'):
                v.identify('TB321FU', reg, other, size * BLOCK, *pair(parts, size))

    def test_disagree_or_unknown(self):
        first, last = pair()
        for name, kwargs in [
            ('model', dict(model='unknown')), ('1TB', dict(disk_bytes=1 << 40)),
            ('other capacity', dict(disk_bytes=SMALL * BLOCK)), ('unaligned', dict(disk_bytes=LARGE * BLOCK + 1)),
            ('DTB', dict(digest=v.DTB_136)), ('unknown DTB', dict(digest='0' * 64)),
            ('bank1', dict(reg=ram(a=761))), ('bank2', dict(reg=ram(b=163))), ('high', dict(reg=ram(c=9216))),
            ('overlap', dict(reg=ram() + ram()[:16])), ('short RAM', dict(reg=ram()[:-1])),
            ('short primary', dict(primary=first[:-1])), ('short backup', dict(backup=last[:-1])),
            ('different disk', dict(backup=pair(disk=b'e' * 16)[1])), ('different entries', dict(backup=pair(SPLIT)[1])),
        ]:
            args = dict(model='TB321FU_PRC', reg=ram(), digest=v.DTB_184, disk_bytes=LARGE * BLOCK, primary=first, backup=last)
            with self.subTest(name=name), self.assertRaises(ValueError):
                v.identify(**(args | kwargs))

    def test_unobserved_slot_count(self):
        with self.assertRaisesRegex(ValueError, 'geometry'):
            v.identify('TB321FU', ram(), v.DTB_184, LARGE * BLOCK, *pair(count=128))

    def test_bad_crcs(self):
        for index, offset in [(0, BLOCK + 16), (0, 2 * BLOCK + 48), (1, 4 * BLOCK + 16), (1, 48)]:
            data = [bytearray(b) for b in pair()]
            data[index][offset] ^= 1
            with self.subTest(copy=index, offset=offset), self.assertRaisesRegex(ValueError, 'CRC'):
                v.identify('TB321FU', ram(), v.DTB_184, LARGE * BLOCK, *data)

    def test_valid_crcs_wrong_geometry(self):
        for change in [(0, ('different', 6, 773)), (15, ('userdata', 3613095, 123365370)),
                       (15, ('userdata', 3613096, 123365371)), (15, ('userdata', 3613096, 123365369)),
                       (15, ('other', 3613096, 123365370))]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                v.identify('TB321FU', ram(), v.DTB_184, LARGE * BLOCK, *pair(alter=change))
        with self.assertRaises(ValueError):
            v.identify('TB321FU', ram(), v.DTB_184, LARGE * BLOCK, *pair(SPLIT + [('extra', 123365120, 123365370)]))


if __name__ == '__main__':
    unittest.main()
