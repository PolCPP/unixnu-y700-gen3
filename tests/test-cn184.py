#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline tests for #1 from lab/addon-parts.txt and scripts/tb321fu_cn184.py. No stock files."""
import hashlib
import importlib.util
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


def load(path):
    spec = importlib.util.spec_from_file_location(Path(path).stem, ROOT / path)
    tool = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(tool)
    return tool


def sha(data):
    return hashlib.sha256(data).hexdigest()


if not __debug__:
    raise SystemExit('Run with assertions enabled')
make = load('lab/make-addon.py')
check = load('scripts/check-tb321fu-payload.py')
for purpose, count in (('stay', 27), ('everyday', 37)):
    rows = make.parts(make.PARTS.read_text(), purpose, True)
    assert len(rows) == count == len({row[2] for row in rows})
    assert not any(row[3].startswith('linux:') for row in rows)
    for group, mode, name, where, known in rows:
        if known:
            assert len(known[1]) == 64 and mode == 0o644
            assert make.CN184[name] == (where, int(known[0]), known[1])
assert {r[2] for r in rows if r[4]} == set(make.CN184)
archive = make.prc_board(b'bdf', b'reg')
assert make.board(archive, 'bus=pci,variant=Lenovo_TB321FU_PRC') == b'bdf'
# The regulatory record is type 1. board() reads type 0 entries only.
assert archive.endswith(b'bus=pci\0\x01\0\0\0\x03\0\0\0reg\0')

# Keep the real SQE lengths. Give each other input one distinct test value per version.
gmu, sqe, zap = check.FIRMWARE_STAGES['7k']
names = [sqe[0], zap[0], *check.SOUND_FIRMWARE, *check.VIDEO_FIRMWARE, *check.WIFI_FIRMWARE]
old = {name: b'old' + name.encode() for name in names}
new = {name: b'new' + name.encode() for name in [*names, make.REGDB]}
old[sqe[0]], new[sqe[0]] = bytes(sqe[2]), bytes(check.SQE_184[2])
old[gmu[0]] = new[gmu[0]] = b'shared'
pins = [(k, 0o644, len(v), sha(v)) for k, v in old.items() if k.startswith('firmware/')]
for group in (check.SOUND_FIRMWARE, check.VIDEO_FIRMWARE, check.WIFI_FIRMWARE):
    group.update({k: sha(old[k])[:8] for k in group})
for name, data in new.items():
    check.CN184[name] = (check.CN184[name][0], len(data), sha(data))

# Stub only the program identities. Use the actual packer, parser, jobs and firmware checks.
jobs = [(check.SHIM, 0o755, b'shim'), (check.WIFI_HELPER, 0o755, b'wifi')]
jobs += [(name, 0o644, (ROOT / path).read_bytes()) for name, path in check.WIFI_TEXTS.items()]


def accepted(files):
    blob = make.pack(jobs + [(k, 0o644, v) for k, v in files.items()])
    return not check.shim_failures(blob, b'', firmware=pins)[0]


with patch.object(check, 'trust_entries', return_value={b'id': check.SHA256}), patch.object(check, 'cdhash', return_value=b'id'):
    assert accepted(old) and accepted(new)
    for good, other in ((old, new), (new, old)):
        for name in names:
            assert not accepted(good | {name: other[name]}), name
            assert not accepted(good | {name: good[name][:-1] + b'!'}), name
    assert not accepted({k: v for k, v in new.items() if k != make.REGDB})
    assert not accepted(old | {make.REGDB: new[make.REGDB]})
    # The CN check must reject a pin that matches only the first eight hex digits.
    where, size, digest = check.CN184[make.REGDB]
    with patch.dict(check.CN184, {make.REGDB: (where, size, digest[:8] + '0' * 56)}):
        assert not accepted(new)
print('PASS: both recipes, PRC archive, complete sets, swaps in both directions and single-byte changes')
