#!/usr/bin/env python3
# reduce.py IN.metal ROUNDS - shrink every kernel of IN.metal while the tablet and this Mac still disagree. Result: red.metal
import re, subprocess, sys, random
def spans(e):
    r = []
    for m in re.finditer(r'(?<![\w.])(as_type<\w+>|[a-zA-Z_]\w*)?([(\[])', e):
        d = 0; o = m[2]; c = ')' if o == '(' else ']'; cuts = [m.end()]
        for j in range(m.end()-1, len(e)):
            if e[j] in '([': d += 1
            if e[j] in ')]': d -= 1
            if e[j] == ',' and d == 1: cuts.append(j+1)
            if d == 0: break
            if e[j] in ';{}': break
        if d == 0:
            cuts.append(j+1); args = [e[cuts[k]:cuts[k+1]-1] for k in range(len(cuts)-1)]; r.append((m.start(), j+1, m[1] or '', o, args))
    return r
def cands(k):
    a = k.index('{\n', k.index('kernel void')) + 2; h, b = k[:a], k[a:]; out = set(); L = b.split('\n')
    for i, l in enumerate(L): # drop statements or blocks
        if not l.strip() or l.strip() == '}' : continue
        if l.count('{') == l.count('}'): out.add('\n'.join(L[:i] + L[i+1:]))
        elif l.rstrip().endswith('{'):
            d = 0
            for j in range(i, len(L)):
                d += L[j].count('{') - L[j].count('}')
                if d == 0: break
            out.add('\n'.join(L[:i] + L[j+1:])); out.add('\n'.join(L[:i] + L[i+1:j] + L[j+1:]))
    for s, e, f, o, args in spans(b):
        if e - s < 4: continue
        for x in args:
            if len(x) < e - s: out.add(b[:s] + x + b[e:]); 
            if f and o == '(' and len(args) == 1 and False: pass
        m = re.match(r'(u?int|u?short|u?char|half|float|bool)([234]?)$', f)
        if m and e - s > len(f) + 3: out.add(b[:s] + f + '(1)' + b[e:]); out.add(b[:s] + f + '(X[i])' + b[e:]) if not m[2] else out.add(b[:s] + f + f'(as_type<uchar4>(X[i]).{"xyzw"[:int(m[2])]})' + b[e:])
        if f in ('', 'min', 'max', 'select', 'clamp'): out.add(b[:s] + '1' + b[e:])
        if o == '(' and f == '':
            m = re.match(r'(.*) (<|<=|>|>=|==|!=) (.*)$', args[0], re.S) if len(args) == 1 else None
            if m: out.add(b[:s] + '(true)' + b[e:]); out.add(b[:s] + '(false)' + b[e:])
    out = {x for x in out if len(x) < len(b)}; return h, out
def run(ks):
    open('r.metal', 'w').write('//----\n'.join(ks)); t = subprocess.run(['./cycle.sh', 'r.metal', '45', '0', '900'], capture_output=True, text=True).stdout
    if ' kernels,' not in t: print('INCOMPLETE', t[-200:]); return set()
    return {int(l.split()[0]) for l in t.split('\n') if re.match(r'\d+ (WRONG|PIPE)', l)}
def main():
    cur = open(sys.argv[1]).read().split('//----\n'); cur = [k for k in cur if k.strip()]; done = [0]*len(cur)
    for r in range(int(sys.argv[2])):
        ks = []; own = []; live = [n for n in range(len(cur)) if not done[n]]
        if not live: break
        for n in live:
            h, c = cands(cur[n]); c = list(c); random.shuffle(c); c.sort(key=len) if len(c) < 40 else None
            for b in c[:600 // len(live)]: ks.append(h + b); own.append((n, len(c)))
        bad = run(ks); 
        for n in live:
            w = [ks[i] for i in bad if own[i][0] == n]
            if w: cur[n] = min(w, key=len)
            elif next(o[1] for o in own if o[0] == n) <= 600 // len(live): done[n] = 1
        open('red.metal', 'w').write('//----\n'.join(cur)); print('round', r, [len(k) for k in cur], done, flush=True)
main()
