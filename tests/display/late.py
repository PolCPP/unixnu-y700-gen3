#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""late.py FILE [-v]   who was late, for every refresh of the panel that got no new picture (FILE from late.c on the tablet).

  finger      no new place from the finger in one of the two refreshes before: the test's or the touch chip's beat
  app         places (or a run-out) were there, the compositor had nothing to draw
  tail        the same in the last 0.4 s of a run-out, where a list moves less than a pixel a picture: natural
  start       the compositor came onto its core more than 1 ms after the panel's tick
  compositor  it came in time and worked too long (more than 1.3 times its usual)
  waiting     it came in time and did not work long, but waited for somebody in between
  graphics    handed over in time, the graphics finished after the edge
  handover    the graphics had finished before the edge, the driver looked (every 0.2 ms) after it
  display     flipped before the edge, shown a refresh later"""
import random, statistics as st, sys
from bisect import bisect_right
WHO = ('finger', 'app', 'tail', 'start', 'compositor', 'waiting', 'graphics', 'handover', 'display')
PAUSE, TAIL, RUNOUT = 100000, 400000, 3000000

def read(lines):
    r = dict(tick=[], finger=[], arrival=[], job=[], done=[], mark=[], swipe=[], pic=[], app=[], head='', lost=(0, 0))
    kind = {1: 'tick', 2: 'finger', 3: 'arrival', 4: 'job', 5: 'done', 6: 'mark', 7: 'swipe'}
    for l in lines:
        f = l.split()
        if not f: continue
        if f[0] == 'E': r[kind[int(f[2])]].append((int(f[1]), int(f[3]))) if int(f[2]) in kind else None
        elif f[0] == 'P': r['pic'].append(tuple(map(int, f[1:])))
        elif f[0] == 'C': r['app'].append(tuple(map(int, f[1:])))
        elif f[0] == 'H': r['head'] = l.strip()
        elif f[0] == 'L': r['lost'] = (int(f[1]), int(f[2]))
    for k in ('tick', 'finger', 'arrival', 'job', 'done', 'mark', 'swipe'): r[k].sort()
    return r

def grid(shown):
    """The panel's edges (first, length) from the moments the driver saw a new picture, each 0 to 0.5 ms late: a straight line through them. None: too few."""
    T = 1e6 / 120; xs = sorted(set(shown)); runs = []
    if len(xs) < 20: return None
    for a, b in zip(xs, xs[1:]):                      # the length first, from neighbours only; then across the pauses
        if b - a < 40 * T: runs.append((b - a, round((b - a) / T)))
    if sum(n for _, n in runs) < 20: return None
    for _ in range(3): T = sum(d for d, _ in runs) / sum(round(d / T) for d, _ in runs)
    for _ in range(3):
        n = [0]
        for a, b in zip(xs, xs[1:]): n.append(n[-1] + round((b - a) / T))
        mn, mx = st.mean(n), st.mean(xs); T = sum((i - mn) * (x - mx) for i, x in zip(n, xs)) / sum((i - mn) ** 2 for i in n)
    rest = sorted(x - mx - (i - mn) * T for i, x in zip(n, xs))
    return mx - mn * T + rest[len(rest) // 50] - 100, T      # the earliest ones are the true edge; a little before it, so that none falls on the line

def judge(r):
    """[(time, missed refreshes [(who, phase)], phase of the picture, arrival, flip, shown)], medians"""
    T = 1e6 / 120; ticks = [t for t, _ in r['tick']]; line = grid([p[3] for p in r['pic'] if p[3]])
    if len(ticks) < 10 and not line: return [], {}
    gaps = [b - a for a, b in zip(ticks, ticks[1:]) if 6000 < b - a < 11000]; T = st.median(gaps) if gaps else T
    edges = []                                        # the panel's own edges, 0.1 ms before each tick; between two ticks far apart they are counted on
    for t in ticks:
        e = t - 100
        while edges and e - edges[-1] > 1.5 * T: edges.append(edges[-1] + (e - edges[-1]) / round((e - edges[-1]) / T))
        if not edges or e - edges[-1] > .5 * T: edges.append(e)
    off = None
    if line:                                          # better than the ticks, and there also when the kernel gave none
        first, T = line; end = max(p[3] for p in r['pic']); off = st.median(((t - first + T / 2) % T) - T / 2 for t in ticks) if ticks else None
        edges = [first + i * T for i in range(-2, int((end - first) / T) + 3)]
    index = lambda t: bisect_right(edges, t) - 1
    fingers, times = r['finger'], [t for t, _ in r['finger']]
    count_at = lambda t: (fingers[i][1] & 255) if (i := bisect_right(times, t) - 1) >= 0 else 0
    ups = [t for t, v in fingers if not v & 255]; dones = [t for t, _ in r['done']]; arrivals = r['arrival']; at = [t for t, _ in arrivals]
    pics = [(n, a, f, s or f + T / 2, rt, core) for n, a, f, s, rt, core, _ in sorted(r['pic']) if a and f and edges and edges[0] < a < edges[-1]]
    pics = [p for i, p in enumerate(pics) if not i or p[3] > pics[i - 1][3]]
    if len(pics) < 5: return [], {}
    gpu = st.median(p[2] - p[1] for p in pics); works = [b[4] - a[4] for a, b in zip(pics, pics[1:]) if b[3] - a[3] < PAUSE and 0 < b[4] - a[4] < 50000]; work = st.median(works) if works else 0
    def last(a): m = bisect_right(at, a + 60) - 1; return arrivals[m][1] & 0xffffff if m >= 0 and abs(at[m] - a) < 400 else 0      # noted a moment before the picture's own time
    whole = [last(b[1]) / (b[4] - a[4]) for a, b in zip(pics, pics[1:]) if b[3] - a[3] < PAUSE and 0 < b[4] - a[4] < 50000]; whole = st.median(whole) if whole else 1     # usual part of its work after the last wait
    plain = whole >= .5                               # one stretch a picture; with short waits (the tablet: the last stretch is 0.08 ms of 4.3) its processor time says when it began
    lean = [((a - work - edges[0] + T / 2) % T) - T / 2 for _, a, *_ in pics] if work else [0]; lean = st.median(lean)      # it begins so long after the edge as a rule
    def phase(t, i):
        if count_at(t): return 'finger down'
        k = bisect_right(ups, t) - 1
        if k < 0 or t - ups[k] > RUNOUT: return 'no finger'
        j = i                                         # the tail: soon a pause
        while j + 1 < len(pics) and pics[j + 1][3] - pics[j][3] < PAUSE and pics[j][3] - t < TAIL: j += 1
        return 'tail' if pics[j][3] - t < TAIL else 'run-out'
    out = []
    for i in range(1, len(pics)):
        (_, _, _, s0, r0, _), (_, a, f, s, r1, _) = pics[i - 1], pics[i]
        if s - s0 >= PAUSE: out.append((s, None, phase(s, i), a, f, s)); continue
        k0, k1 = index(s0), index(s); missed = []
        for j in range(k0 + 1, k1):
            e, before = edges[j], edges[j - 1]; ph = phase(e, i); normal = f - a <= 1.3 * gpu + 200
            if f < e - 50: who = 'display'
            elif a < e and not (normal and a > e - gpu - 100):
                d = bisect_right(dones, f) - 1
                who = 'handover' if d >= 0 and a < dones[d] < e - 50 else 'graphics'
            else:
                since = last(a) if plain else r1 - r0; start = a - since; twice = since < .7 * whole * (r1 - r0) if plain else False      # it had been at this picture before its last wait
                if work and r1 - r0 > 1.3 * work + 200 and a - (r1 - r0) < e - gpu: who = 'compositor' if a - (r1 - r0) < before + lean + 1500 else 'start'
                elif start < before + lean + 1000 and a - before < 2 * T and start > before - T: who = 'waiting' if plain else 'start'
                elif before + lean + 1000 <= start < e + lean - 1000: who = 'waiting' if twice else 'start'
                elif start < before + lean: who = 'waiting' if plain else 'start'
                else:                                 # it did not touch this picture before the edge
                    if ph == 'finger down':
                        fresh = [any(edges[q - 1] < t <= edges[q] for t in times[bisect_right(times, edges[q - 1]):bisect_right(times, edges[q]) + 1]) for q in (j - 1, j) if q > 0]
                        who = 'app' if all(fresh) else 'finger'
                    else: who = 'tail' if ph == 'tail' else 'app'
            missed.append((who, ph))
        out.append((s, missed, phase(s, i), a, f, s))
    medians = dict(T=T, gpu=gpu, work=work, hold=st.median(p[3] - p[2] for p in pics), lean=lean, plain=plain, pictures=len(pics), off=off)
    return out, medians

def table(rows):
    phases = {}
    for _, missed, ph, *_ in rows:
        if missed is None: continue
        phases.setdefault(ph, [0, {}])[0] += 1
        for who, p in missed: q = phases.setdefault(p, [0, {}])[1]; q[who] = q.get(who, 0) + 1
    return phases

def share(rows):
    """Refreshes without a new picture, in per cent of all while something moved, without the tails."""
    n = m = 0
    for _, missed, ph, *_ in rows:
        if missed is None: continue
        n += ph != 'tail'; m += sum(p != 'tail' for _, p in missed)
    return 100 * m / (n + m) if n + m >= 20 else None

def sequences(r, rows):
    """[(number of the mark, rows)] from each mark to the next"""
    marks = [(t, v & 255) for t, v in r['mark'] if v >> 8 == 7]
    return [(v, [x for x in rows if t <= x[0] < (marks[i + 1][0] if i + 1 < len(marks) else 1 << 62)]) for i, (t, v) in enumerate(marks)]

def compare(a, b, margin=1.0, seed=1):
    """Pairs of numbers: is b different from a? Every sign of the differences is as likely if not (permutation test); the range is a bootstrap's."""
    d = [y - x for x, y in zip(a, b)]; n = len(d); rnd = random.Random(seed)
    if n < 4: return dict(n=n, mean=st.mean(d) if d else 0, p=1.0, low=float('-inf'), high=float('inf'), see=float('inf'), says='too few pairs to say anything')
    mean = st.mean(d)
    if n <= 14: sums = [sum(x if k >> i & 1 else -x for i, x in enumerate(d)) for k in range(1 << n)]; hit = sum(abs(s) >= abs(mean * n) - 1e-9 for s in sums); p = hit / len(sums)
    else:
        parts = [[sum(x if k >> i & 1 else -x for i, x in enumerate(d[q:q + 8])) for k in range(1 << len(d[q:q + 8]))] for q in range(0, n, 8)]; rounds = 20000      # eight signs at a throw
        hit = sum(abs(sum(map(rnd.choice, parts))) >= abs(mean * n) - 1e-9 for _ in range(rounds)); p = (hit + 1) / (rounds + 1)
    boot = sorted(st.mean(rnd.choices(d, k=n)) for _ in range(4000)); wide = 1 + 1.0 / n      # the bootstrap is a little too sure of few pairs
    low, high = (mean + (q - mean) * wide for q in (boot[100], boot[3899])); see = 2.8 * st.stdev(d) / n ** .5
    says = (f'DIFFERENT: B is {abs(mean):.2f} points {"worse" if mean > 0 else "better"}' if p < .05 else f'no difference seen; B is at most {max(high, 0):.2f} points worse' + (' (within the margin)' if high < margin else f', which is more than the margin of {margin}: more pairs needed'))
    return dict(n=n, mean=mean, p=p, low=low, high=high, see=see, says=says)

def report(r, verbose=False):
    rows, m = judge(r)
    if not rows: return 'too few pictures or no ticks in the recording'
    none = [k for k in ('tick', 'finger', 'arrival', 'job', 'done') if not r[k]]
    o = [f'NOT in the recording: {", ".join(none)} (what blames them is not to be trusted)'] if none else []
    if m['off'] is not None: o.append(f'{len(r["tick"])} ticks of the kernel, {m["off"] / 1000:+.2f} ms from the panel\'s edge' + ('' if -500 < m['off'] < 700 else ': WRONG, beat and warm cannot work'))
    o += [f'{r["head"]}; lost {r["lost"][0]} moments, {r["lost"][1]} pictures', f'{m["pictures"]} pictures, a refresh {m["T"] / 1000:.3f} ms; usual: compositor works {m["work"] / 1000:.2f} ms, begins {m["lean"] / 1000:+.2f} ms from the edge, to the flip {m["gpu"] / 1000:.2f} ms, waits for the panel {m["hold"] / 1000:.2f} ms']
    if not m['plain']: o.append('the compositor waits shortly within each picture: "start" here means it began late OR waited for somebody in between')
    ph = table(rows); o.append(f'{"":12} {"pictures":>8} {"missed":>7} {"%":>5}   ' + ' '.join(f'{w:>10}' for w in WHO))
    for name in ('finger down', 'run-out', 'tail', 'no finger'):
        if name in ph: n, q = ph[name]; k = sum(q.values()); o.append(f'{name:12} {n:8} {k:7} {100 * k / max(n + k, 1):5.1f}   ' + ' '.join(f'{q.get(w, 0) or "":>10}' for w in WHO))
    if r['app']: a, b = r['app'][0], r['app'][-1]; o.append(f'the program: {(b[1] - a[1]) / 1000 / max(m["pictures"], 1):.2f} ms of processor time a picture, {(b[2] - a[2]) / max((b[0] - a[0]) / 1e6, 1):.0f} wakes a second')
    if r['job']: comp = r['head'].split(); pid = int(comp[3]) if len(comp) > 3 else 0; mine = sum(v == pid for _, v in r['job']); o.append(f'graphics jobs a picture: {mine / m["pictures"]:.2f} of the compositor, {(len(r["job"]) - mine) / m["pictures"]:.2f} of others; interrupts {len(r["done"]) / m["pictures"]:.2f}')
    if verbose: o += [f'{s / 1e6:.4f} {ph}: ' + ', '.join(w for w, _ in missed) for s, missed, ph, *_ in rows if missed]
    return '\n'.join(o)

if __name__ == '__main__':
    if len(sys.argv) < 2: sys.exit(__doc__)
    print(report(read(open(sys.argv[1])), '-v' in sys.argv))
