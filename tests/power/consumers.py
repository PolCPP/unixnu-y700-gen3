#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""consumers.py [NAME ...] [--rounds 2] [--s 11] [--all] [--list] [--reset]     where do the watts go? On the Mac, cable in, screen lit and unlocked, nobody touching.
Each part alone, A (as usual) B (without it) A B, about a minute each. The battery rests meanwhile (`set bypass 1`: the port feeds everything), so charging and its
losses are not in the figures. Everything is put back at the end, also when it is broken off (Ctrl-C, kill); after a crash of this Mac: consumers.py --reset.
Brightness needs ~/tools/bright (bench/bright.c), the readings ~/tools/watts.sh, Wi-Fi ~/tools/wifi-alone.sh on the tablet."""
import argparse, json, signal, statistics as st, subprocess, sys, time; from pathlib import Path
TOP = Path.home() / 'unixnu-tb321fu'; STATE = TOP / 'ws/out/consumers-state.json'
# name: (what it is, settings A, settings B, how B is reached). "light" in a setting is the brightness from 0 to 1.
PARTS = {
    'light-half': ('backlight: half against lowest', {'light': .5}, {'light': 0}, ''),
    'light-full': ('backlight: full against half', {'light': 1}, {'light': .5}, ''),
    'savers':     ('memory, shared cache and cores always as found, against following the work', dict(mem=0, rest=0, l3=0, cpu=0), dict(mem=2, rest=3, l3=1, cpu=2), ''),
    'curve':      ('graphics always at 903 MHz, against the curve', {'curve': 1}, {'curve': 2}, ''),
    'smallcores': ('the two small cores left out of work, against all eight', {'fast': 1}, {'fast': 0}, ''),
    'airdrop':    ('the way AirDrop sends (4), against 0', {'airdrop': 4}, {'airdrop': 0}, ''),
    'wifi':       ('Wi-Fi altogether, AirDrop with it', {}, {}, 'tablet'),
    'graphics':   ('the graphics powered at all, against off for 20 s', {}, {'gpurest': 148}, 'short'),
    'calm':       ('the graphics held in calm (171), against off in calm (172): only with ifpc.patch, only by name, and only after 172 -> 170 was seen to work; it stays at 171', {'gpurest': 171, 'curve': 1}, {'gpurest': 172}, ''),
    'panel':      ('panel and its link (needs the light off to be seen alone), against lying down for 3 s', {}, {'screen': 129}, 'blink'),
}
USUAL = ['light-half', 'light-full', 'savers', 'curve', 'smallcores', 'airdrop', 'wifi']            # the last two stop a part of the tablet for a moment: --all
NAMES = 'touch fast early frames prime slowtouch steady mark mem rest l3 quick cpu curve full curvelow lightsensor cover usb night airdropmode warm beat'.split()

class Real:
    def __init__(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location('remote', TOP / 'remote.py'); self.m = importlib.util.module_from_spec(spec); spec.loader.exec_module(self.m); self.cable = self.m.Tablet()
    def put(self, name, value):
        n = {'airdrop': 20, 'gpurest': 33, 'screen': 32, 'bypass': 41}.get(name) or NAMES.index(name); self.cable.send(self.m.frame('C', (n, int(value))), .05)
    def sh(self, command, wait=90):
        r = subprocess.run([str(TOP / 't.sh'), command], text=True, capture_output=True, stdin=subprocess.DEVNULL, timeout=wait)
        return r.stdout.strip()
    def sleep(self, s): time.sleep(s)

def number(text):
    try: return int(text.split()[-1])
    except (ValueError, IndexError): return None

def look(t):
    """The settings as they are now, so that they can be put back."""
    out = t.sh('for n in debug.tb321fu_mem debug.tb321fu_mem_rest debug.tb321fu_l3 debug.tb321fu_cpu debug.tb321fu_curve kern.tb321fu_charge_bypass; do sysctl -n $n || echo none; done; ~/tools/bright || echo none').splitlines()
    if len(out) != 7: raise SystemExit('the tablet does not answer as expected: ' + ' | '.join(out)[:300])
    was = {k: number(v) for k, v in zip(('mem', 'rest', 'l3', 'cpu', 'curve', 'bypass'), out)}; light = out[6].split()
    was['light'] = float(light[0]) if len(light) == 2 and light[0] != 'none' else None; was['auto'] = light[-1] == 'auto'; was['fast'] = 1; was['airdrop'] = 4         # these two cannot be read; 1 and 4 are what the start sets
    return was

def put(t, settings):
    for name, value in settings.items():
        if name == 'light': t.sh(f'~/tools/bright {value}')
        else: t.put(name, value)

def shield():
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP): signal.signal(s, signal.SIG_IGN)      # putting back is never broken off

def back(t, was):
    shield(); bad = []
    for name in ('mem', 'rest', 'l3', 'cpu', 'curve', 'fast', 'airdrop'):
        if was.get(name) is not None:
            try: t.put(name, was[name])
            except Exception as e: bad.append(f'{name}: {e}')
    if was.get('calm'):                                      # held again; 170 would start the graphics anew
        try: t.put('gpurest', 171)
        except Exception as e: bad.append(f'gpurest: {e}')
    try: t.put('bypass', was.get('bypass') or 0)
    except Exception as e: bad.append(f'bypass: {e}')
    for _ in range(4):                                       # Wi-Fi may just be coming back
        try:
            if was.get('light') is not None:
                t.sh(f'~/tools/bright {was["light"]}' + ('; ~/tools/bright auto' if was.get('auto') else ''), 20)
            break
        except Exception as e: last = e; t.sleep(5)
    else: bad.append(f'brightness: {last}')
    print('everything is back as it was' if not bad else 'NOT back: ' + '; '.join(bad), flush=True); return not bad

def reading(t, settle, s):
    v = t.sh(f'~/tools/watts.sh {settle} {s}', settle + s + 40).split()
    if len(v) != 7: raise SystemExit('no power reading: ' + ' '.join(v)[:200])
    return dict(zip(('n', 'mean', 'median', 'spread', 'port', 'battery', 'charge'), map(float, v)))

def say(name, a, b):
    d = [x['median'] - y['median'] for x, y in zip(a, b)]; mean = st.mean(d); noise = max([abs(x['median'] - mm) for s in (a, b) for mm in [st.mean(q['median'] for q in s)] for x in s] + [15])
    sure = all(v * mean > 0 for v in d) and abs(mean) > 2 * noise; rest = max(abs(q['battery']) for q in a + b)
    return f'{name:11} {mean:+6.0f} mW {"" if sure else "(not sure: "}each pair {" ".join(f"{v:+.0f}" for v in d)}, noise {noise:.0f}{"" if sure else ")"}   A {st.mean(q["median"] for q in a):.0f} B {st.mean(q["median"] for q in b):.0f}   {PARTS[name][0]}' + (f'   BATTERY MOVED {rest:.0f} mW' if rest > 60 else '')

def run(t, names, rounds, s):
    was = look(t); STATE.parent.mkdir(parents=True, exist_ok=True); STATE.write_text(json.dumps(was)); print('as found:', was, flush=True); done = []
    try:
        t.put('bypass', 1)
        if was['auto']: t.sh('~/tools/bright manual')
        t.sleep(25)                                          # the port takes over in up to 20 to 40 s
        for _ in range(4):
            first = reading(t, 1, 5)
            if abs(first['battery']) < 60: break
            t.sleep(8)
        else: print(f'the battery still moves {first["battery"]:.0f} mW (below 20 %, or the port is too weak): the figures hold only as differences', flush=True)
        print(f'the whole tablet: {first["median"]:.0f} mW from the port', flush=True)
        for name in names:
            _, a0, b0, how = PARTS[name]; a, b = [], []; was['calm'] = was.get('calm') or name == 'calm'
            if how == 'tablet':
                t.sh('nohup ~/tools/wifi-alone.sh %d < /dev/null > /dev/null 2>&1 &' % s); t.sleep(2 + 2 * (5 + 12 + 2 * s + 4) + 6); text = ''
                for _ in range(6):
                    try: text = t.sh('cat /tmp/wifi-watts.txt', 20)
                    except Exception: pass
                    if 'done' in text or 'refused' in text: break
                    t.sleep(10)
                for l in text.splitlines():
                    f = l.split()
                    if len(f) == 8: (a if f[0] == 'A' else b).append(dict(zip(('n', 'mean', 'median', 'spread', 'port', 'battery', 'charge'), map(float, f[1:]))))
                if len(a) != 2 or len(b) != 2: print(f'{name:11} no result: {text[:200]!r}', flush=True); continue
            else:
                for _ in range(rounds if how != 'blink' else rounds * 2):
                    if a0: put(t, a0)
                    a.append(reading(t, 7 if how else 4, 2 if how == 'blink' else s)); put(t, b0)
                    b.append(reading(t, 1 if how == 'blink' else 4, 1 if how == 'blink' else s))
                    if how == 'short': t.sleep(8)
                put(t, {k: was[k] for k in a0 if was.get(k) is not None})
            done.append(say(name, a, b)); print(done[-1], flush=True)
    finally: back(t, was)
    return done

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); p.add_argument('names', nargs='*'); p.add_argument('--rounds', type=int, default=2); p.add_argument('--s', type=int, default=11); p.add_argument('--all', action='store_true'); p.add_argument('--list', action='store_true'); p.add_argument('--reset', action='store_true')
    o = p.parse_args(); names = o.names or ([n for n in PARTS if n != 'calm'] if o.all else USUAL)
    if o.list: sys.exit(print('\n'.join(f'{k:11} {v[0]}' for k, v in PARTS.items())) or 0)
    if unknown := [n for n in names if n not in PARTS]: sys.exit(f'not known: {unknown}; --list')
    def stop(*_): signal.signal(signal.SIGINT, signal.SIG_IGN); signal.signal(signal.SIGTERM, signal.SIG_IGN); raise SystemExit('broken off')
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP): signal.signal(s, stop)
    t = Real()
    if o.reset: sys.exit(not back(t, json.loads(STATE.read_text())))
    run(t, names, o.rounds, o.s)
