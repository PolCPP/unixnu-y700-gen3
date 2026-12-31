#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""series.py A B [--pairs 12] [--rest 5] [--rate 120] [--swipe 0.4] [--pid N] [--out DIR] [--after "NAME=V ..."] [--dry]
Many short sequences in place of a few long ones. A and B are settings of the cable, "curve=1" "curve=2" or "warm=0" "warm=5,beat=1"; "" for nothing.
Each sequence: the settings, so many seconds of rest, a mark, one swipe moved by the tablet's own kernel at `rate` reports a second, its run-out. A and B
stand in random order within each pair, every pair scrolls down and up again. The tablet records by itself (~/tools/late) and sends nothing meanwhile.
Then late.py judges every missed refresh, and a permutation test over the pairs says whether A and B differ. Afterwards A's settings, or --after.
Needs: cable, screen unlocked, a long list in front at X Y (environment, as frametest2.sh: X=.684 Y=.8625 Y2=.5875), nobody touching.
Time: pairs * 2 * (rest + 2) s: 12 pairs of 5 s rest are 3 minutes, 5 pairs of 4 s one minute. Start it in the background."""
import argparse, importlib.util, os, random, statistics as st, subprocess, sys, time; from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import late
TOP = Path.home() / 'unixnu-tb321fu'
NAMES = {'touch', 'fast', 'early', 'prime', 'slowtouch', 'steady', 'mem', 'rest', 'l3', 'quick', 'cpu', 'curve', 'curvelow', 'warm', 'beat', 'light', 'llcc'}      # nothing here that charges, restarts or sleeps

def settings(text):
    out = []
    for part in filter(None, text.replace(' ', ',').split(',')):
        name, _, value = part.partition('=')
        if name not in NAMES or not value.isdigit() or int(value) > 100: sys.exit(f'not a setting for this test: {part}')
        out.append((name, value))
    return out

def first(rows, fingers, t0, t1):
    """From the finger's first report to the first picture on the panel, ms."""
    down = next((t for t, v in fingers if t0 <= t < t1 and v & 255), None); shown = next((r[5] for r in rows if down and r[5] > down + 2000), None)
    return (shown - down) / 1000 if shown and shown - down < 200000 else None

def judge(r, names, margin=1.0):
    rows, m = late.judge(r); seqs = late.sequences(r, rows); o = []; got = {}
    if not seqs: return 'no marks in the recording: did the cable reach the tablet?'
    marks = [(t, v & 255) for t, v in r['mark'] if v >> 8 == 7]
    for i, (v, part) in enumerate(seqs):
        end = marks[i + 1][0] if i + 1 < len(marks) else 1 << 62
        got.setdefault((v >> 1, v & 1), dict(share=late.share(part), rows=part, first=first(part, r['finger'], marks[i][0], end)))
    for side in (0, 1):
        both = [x for (n, s), q in got.items() if s == side for x in q['rows']]; ph = late.table(both); q = {}
        for name in ('finger down', 'run-out', 'no finger'):
            for w, k in ph.get(name, [0, {}])[1].items(): q[w] = q.get(w, 0) + k
        n = sum(ph.get(name, [0])[0] for name in ('finger down', 'run-out', 'no finger')); k = sum(q.values())
        o.append(f'{"AB"[side]} {names[side] or "as it is":18} {n:5} pictures, {k:4} refreshes missed ({100 * k / max(n + k, 1):.1f} %): ' + (', '.join(f'{w} {c}' for w, c in sorted(q.items(), key=lambda x: -x[1])) or 'none'))
    for what, unit in (('share', 'missed refreshes, %'), ('first', 'finger to first picture, ms')):
        pairs = [(got[(n, 0)][what], got[(n, 1)][what]) for n, s in got if s == 0 and (n, 1) in got and got[(n, 0)][what] is not None and got[(n, 1)][what] is not None]
        if not pairs: continue
        a, b = zip(*pairs); c = late.compare(a, b, margin)
        o.append(f'{unit}: A {st.mean(a):.2f}, B {st.mean(b):.2f}; B - A {c["mean"]:+.2f}, 95 % range {c["low"]:+.2f} to {c["high"]:+.2f}, p {c["p"]:.3f}, {c["n"]} pairs, would notice {c["see"]:.1f}: {c["says"]}')
    return '\n'.join(o)

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); p.add_argument('A'); p.add_argument('B'); p.add_argument('--pairs', type=int, default=12); p.add_argument('--rest', type=float, default=5)
    p.add_argument('--rate', type=int, default=120); p.add_argument('--swipe', type=float, default=.4); p.add_argument('--pid', type=int, default=0); p.add_argument('--out', default=str(TOP / 'ws/out/series')); p.add_argument('--after'); p.add_argument('--margin', type=float, default=1.0); p.add_argument('--seed', type=int, default=0); p.add_argument('--dry', action='store_true')
    a = p.parse_args(); sides = settings(a.A), settings(a.B); after = settings(a.after) if a.after is not None else sides[0]
    if not 1 <= a.pairs <= 60 or not 1 <= a.rest <= 60 or not 30 <= a.rate <= 250 or not .05 <= a.swipe <= 2: sys.exit('out of range')
    rnd = random.Random(a.seed or time.time_ns()); plan = [(n, s) for n in range(a.pairs) for s in rnd.sample((0, 1), 2)]; whole = len(plan) * (a.rest + a.swipe + 1.6) + 4
    print(f'{a.pairs} pairs, {whole / 60:.1f} minutes, afterwards {after or "nothing is set"}', flush=True)
    if a.dry: sys.exit(print(plan) or 0)
    if whole > 890: sys.exit('longer than a recording may be (15 minutes): fewer pairs')
    X, Y, Y2 = (float(os.environ.get(k, d)) for k, d in (('X', .684), ('Y', .8625), ('Y2', .5875)))
    spec = importlib.util.spec_from_file_location('remote', TOP / 'remote.py'); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m); tablet = m.Tablet()
    names = 'touch fast early frames prime slowtouch steady mark mem rest l3 quick cpu curve full curvelow light cover usb night airdrop warm beat'.split() + ['', 'ufs', 'ufscheck', 'ufsspin', 'video', 'camera', 'llcc', 'gpu', 'deep', 'screen', 'gpurest']
    put = lambda name, value: tablet.send(m.frame('C', (names.index(name), int(value))), .02)
    folder = Path(a.out); folder.mkdir(parents=True, exist_ok=True); file = folder / f'{time.strftime("%H%M%S")}-{a.A or "asis"}-{a.B or "asis"}.txt'.replace(' ', ',')
    with open(file, 'w') as out: rec = subprocess.Popen([str(TOP / 't.sh'), f'~/tools/late {int(whole) + 2} {a.pid or ""}'], stdout=out, stdin=subprocess.DEVNULL)
    try:
        time.sleep(2)
        for i, (n, s) in enumerate(plan):
            if rec.poll() is not None: sys.exit('the recording ended early: ' + open(file).read(300))
            for name, value in sides[s]: put(name, value)
            time.sleep(a.rest); put('mark', (n % 128) << 1 | s); down = n % 2 == 0      # both sides of a pair scroll the same way
            tablet.glide(1, 1 - (Y if down else Y2), X, 1 - (Y2 if down else Y), X, a.swipe, a.rate); time.sleep(a.swipe + 1.6)
        rec.wait(60)
    finally:
        for name, value in after: put(name, value)
        if rec.poll() is None: rec.terminate()
    r = late.read(open(file)); print(late.report(r)); print(judge(r, (a.A, a.B), a.margin)); print(file)
