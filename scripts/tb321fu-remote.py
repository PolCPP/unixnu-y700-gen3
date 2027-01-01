#!/usr/bin/env python3
# Copyright (c) 2026, UniXNU contributors. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Type and point on the tablet over its USB console (tb321fu-remote=1).

  tb321fu-remote.py type "some text"     type it (US keyboard)
  tb321fu-remote.py key cmd+space        press one key: names below, or a character, with cmd, ctrl, alt, shift
  tb321fu-remote.py move X Y             move the pointer; X and Y from 0 to 1 over the screen
  tb321fu-remote.py click X Y [N]        press there, N times
  tb321fu-remote.py drag X Y X2 Y2       press at one place, let go at another
  tb321fu-remote.py scroll X Y N         turn the wheel there, N steps, below 0 for down
  tb321fu-remote.py swipe N X Y X2 Y2 [S]  N fingers on the touch screen, at most 3, from one place to the other in S seconds
  tb321fu-remote.py glide N X Y X2 Y2 S R   the same, but the tablet's kernel moves them, R reports a second (120 as the touch chip; swipe has 60)
  tb321fu-remote.py pinch X Y D D2       two fingers around a place, from one distance to another
  tb321fu-remote.py secret               type a line that is not shown here
  tb321fu-remote.py stay MINUTES         keep macOS running that long from now, at most 40, then restart
  tb321fu-remote.py restart              restart now, into fastboot
  tb321fu-remote.py button power|volup|voldown  press one of the tablet's buttons
  tb321fu-remote.py wake SECONDS         a sleep ends by itself after that long, for tests; 0 never
  tb321fu-remote.py set NAME 0|1         touch: fingers are a touch screen, not a pointer; fast: no work on the two small cores;
                                         curve 0-3: the graphics slow down at rest (1 only measures); curvelow 2-12: how far (101 measures a change, 105-160 changes at random for 5-60 s); full 0-120: seconds of full performance;
                                         mem, rest, l3, quick, cpu 0-8: package/power/Tb321fuClocks.h; light, cover, usb 0-7: Tb321fuExtras.h;
                                         ufs 0-3, ufscheck N, ufsspin N: StorageSwitch.c; video 0-6: package/video;
                                         limit 0|50-95: charging rests at that percentage; bypass: the battery rests, the charger feeds the tablet;
                                         asleep: such a rest goes on in a sleep (Tb321fuChargeLimit.h; reading: sysctl kern.tb321fu_charge);
                                         watch 0-2: a limit not reached yet is watched in a sleep (Tb321fuChargeWatch.h)
                                         ipi 0-5: how the cores call each other, a test (Tb321fuExtras.h; reading: sysctl debug.tb321fu_ipi)
                                         btrest 0-2: the Bluetooth link in a sleep: 1 rests and is set up anew, 0 is left alone, 2 a test (Tb321fuBluetooth.cpp)
                                         warm 0-50: the compositor's core wakes so many 0.1 ms before each picture; beat 1: fingers in step with the pictures;
                                         mark 0-255: a number for the recording (late.c); early: frames retire before the panel shows them; frames 1: list the last frames
  tb321fu-remote.py live                 pass this terminal's keys on; Ctrl-] ends it
"""
import getpass
import glob
import os
import sys
import time

NAMES = {'return': 40, 'enter': 40, 'esc': 41, 'delete': 42, 'tab': 43, 'space': 44, 'right': 79, 'left': 80, 'down': 81,
         'up': 82, 'home': 74, 'pageup': 75, 'forwarddelete': 76, 'end': 77, 'pagedown': 78,
         **{f'f{n}': 57 + n for n in range(1, 13)}}
MODS = {'ctrl': 1, 'shift': 2, 'alt': 4, 'option': 4, 'cmd': 8}
KEYS = {chr(97 + n): (4 + n, 0) for n in range(26)} | {chr(65 + n): (4 + n, 2) for n in range(26)}
KEYS |= {c: (30 + n, 0) for n, c in enumerate('1234567890')} | {c: (30 + n, 2) for n, c in enumerate('!@#$%^&*()')}
for plain, shifted, code in zip("-=[]\\;'`,./", '_+{}|:"~<>?', (45, 46, 47, 48, 49, 51, 52, 53, 54, 55, 56)):
    KEYS |= {plain: (code, 0), shifted: (code, 2)}
KEYS |= {' ': (44, 0), '\n': (40, 0), '\r': (40, 0), '\t': (43, 0), '\x7f': (42, 0), '\x1b': (41, 0)}
ESCAPES = {'[A': 82, '[B': 81, '[C': 79, '[D': 80, '[H': 74, '[F': 77, '[3~': 76, '[5~': 75, '[6~': 78}


def frame(kind, body):
    inner = bytes((ord(kind), len(body))) + bytes(body)
    return b'\xa5' + inner + bytes((sum(inner) & 255,))


class Tablet:
    def __init__(self):
        ports = [p for p in glob.glob('/dev/cu.usbmodem*') if 'TB321FU' in p.upper()]
        if not ports:
            sys.exit('The tablet is not running macOS on this cable.')
        self.fd = os.open(ports[0], os.O_WRONLY | os.O_NOCTTY)

    def send(self, data, wait=0.012):
        while data:
            data = data[os.write(self.fd, data):]
        time.sleep(wait)

    def press(self, code, mods=0):
        if mods:
            self.send(frame('K', (mods, 0, 0, 0, 0, 0, 0, 0)))
        self.send(frame('K', (mods, 0, code, 0, 0, 0, 0, 0)), 0.03)
        self.send(frame('K', bytes(8)), 0.02)

    def text(self, text):
        missing = sorted({c for c in text if c not in KEYS})
        if missing:
            sys.exit('No key for: ' + ' '.join(map(repr, missing)))
        for c in text:  # down and up in one piece: if this Mac stalls between them, the tablet repeats the key
            code, mods = KEYS[c]
            self.send((frame('K', (mods, 0, 0, 0, 0, 0, 0, 0)) if mods else b'') + frame('K', (mods, 0, code, 0, 0, 0, 0, 0)) + frame('K', bytes(8)), 0.012)

    def fingers(self, places):
        """Fingers on the touch screen at once, at most three, by their places on the upright panel; none: all up."""
        body = b''.join(bytes((n + 1,)) + b''.join(min(max(round(v * 0x7fff), 0), 0x7fff).to_bytes(2, 'little') for v in place)
                        for n, place in enumerate(places))
        self.send(frame('T', body or b'\0'), 1 / 60)

    def glide(self, count, x, y, x2, y2, seconds, rate=120):
        self.send(frame('S', b''.join(min(max(round(v * 0x7fff), 0), 0x7fff).to_bytes(2, 'little') for v in (x, y, x2, y2)) + round(seconds * 1000).to_bytes(2, 'little') + bytes((rate, count))))

    def point(self, x, y, buttons=0, wheel=0, wait=0.02):
        x, y = (max(0, min(0x7fff, round(v * 0x7fff))) for v in (x, y))
        self.send(frame('P', (buttons, x & 255, x >> 8, y & 255, y >> 8, wheel & 255)), wait)


def chord(text):
    *mods, key = [text] if len(text) == 1 else text.split('+') if not text.endswith('++') else [*text[:-2].split('+'), '+']
    held = sum(MODS[m.lower()] for m in mods)
    if key.lower() in NAMES:
        return NAMES[key.lower()], held
    if key not in KEYS:
        sys.exit(f'No key named {key!r}')
    code, shift = KEYS[key]
    return code, held | shift


def live(tablet):
    import select
    import termios
    import tty
    print('Keys go to the tablet. Ctrl-] ends it.', flush=True)
    before = termios.tcgetattr(0)
    try:
        tty.setraw(0)
        while True:
            c = os.read(0, 1).decode(errors='ignore')
            if c == '\x1d':
                break
            if c == '\x1b' and select.select([0], [], [], 0.03)[0]:
                rest = os.read(0, 8).decode(errors='ignore')
                if rest in ESCAPES:
                    tablet.press(ESCAPES[rest])
            elif c in KEYS:
                tablet.press(*KEYS[c])
            elif c and ord(c) < 27:
                tablet.press(3 + ord(c), MODS['ctrl'])
    finally:
        termios.tcsetattr(0, termios.TCSADRAIN, before)
        print()


def main(argv):
    if not argv or argv[0] not in ('type', 'key', 'move', 'click', 'drag', 'scroll', 'secret', 'live', 'stay', 'restart', 'set', 'swipe', 'glide', 'pinch', 'button', 'wake'):
        sys.exit(__doc__)
    what, rest = argv[0], argv[1:]
    spot = [float(v) for v in rest] if what in ('move', 'click', 'drag', 'scroll', 'swipe', 'glide', 'pinch') else []
    if len(rest) not in {'type': (1,), 'key': (1,), 'move': (2,), 'click': (2, 3), 'drag': (4,), 'scroll': (3,), 'stay': (1,), 'set': (2,), 'button': (1,), 'wake': (1,), 'swipe': (5, 6), 'glide': (7,), 'pinch': (4,)}.get(what, (0,)):
        sys.exit(__doc__)
    combination = chord(rest[0]) if what == 'key' else None
    seconds = round(float(rest[0]) * 60) if what == 'stay' else 0
    if not 0 <= seconds <= 2400:
        sys.exit('At most 40 minutes.')
    press = {'power': 2, 'volup': 4, 'voldown': 8}[rest[0]] if what == 'button' else 0
    tablet = Tablet()
    if what in ('stay', 'restart'):
        tablet.send(frame('R', (seconds & 255, seconds >> 8)), 0.05)
    elif what == 'button':
        tablet.send(frame('B', (press,)), 0.05)
    elif what == 'wake':
        tablet.send(frame('W', min(int(rest[0]), 65535).to_bytes(2, 'little')), 0.05)
    elif what == 'set':
        names = ['touch', 'fast', 'early', 'frames', 'prime', 'slowtouch', 'steady', 'mark', 'mem', 'rest', 'l3', 'quick', 'cpu', 'curve', 'full', 'curvelow', 'light', 'cover', 'usb', 'night', 'airdrop', 'warm', 'beat', '', 'ufs', 'ufscheck', 'ufsspin', 'video', 'camera', 'llcc', 'gpu', 'deep', 'screen', 'gpurest', 'supply', 'buses', 'alarm', 'keep', 'order', 'tasks', 'limit', 'bypass', 'asleep', 'ipi', 'watch', 'btrest']; n = names.index(rest[0])
        tablet.send(frame('C', (n, int(rest[1]) if n in (4, 6) or n > 6 else int(rest[1] == '1'))), 0.05)
    elif what == 'type':
        tablet.text(rest[0])
    elif what == 'key':
        tablet.press(*combination)
    elif what == 'secret':
        tablet.text(getpass.getpass('Text for the tablet (not shown): '))
    elif what == 'live':
        live(tablet)
    elif what == 'move':
        tablet.point(*spot)
    elif what == 'click':
        tablet.point(*spot[:2], wait=0.15)
        for _ in range(int(spot[2]) if len(spot) > 2 else 1):
            tablet.point(*spot[:2], 1, wait=0.08)
            tablet.point(*spot[:2], wait=0.08)
    elif what == 'drag':
        x, y, x2, y2 = spot
        tablet.point(x, y, wait=0.15)
        for n in range(31):
            tablet.point(x + (x2 - x) * n / 30, y + (y2 - y) * n / 30, 1)
        tablet.point(x2, y2, wait=0.05)
    elif what == 'swipe':     # that many fingers side by side, from one place to the other in so many seconds
        count, (x, y, x2, y2), steps = int(spot[0]), spot[1:5], round((spot[5] if len(spot) > 5 else 0.4) * 60)
        for n in range(steps + 1):
            tablet.fingers([(x + (x2 - x) * n / steps + 0.1 * k, y + (y2 - y) * n / steps) for k in range(count)])
        tablet.fingers([])
    elif what == 'glide':
        tablet.glide(int(spot[0]), *spot[1:6], int(spot[6]))
    elif what == 'pinch':     # two fingers around a place, from one distance to another
        x, y, near, far = spot
        for n in range(37):
            d = (near + (far - near) * n / 36) / 2
            tablet.fingers([(x, y - d), (x, y + d)])
        tablet.fingers([])
    elif what == 'scroll':
        tablet.point(*spot[:2], wait=0.1)
        for _ in range(abs(int(spot[2]))):
            tablet.point(*spot[:2], wheel=1 if spot[2] > 0 else -1, wait=0.04)


if __name__ == '__main__':
    main(sys.argv[1:])
