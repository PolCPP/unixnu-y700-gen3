#!/usr/bin/env python3
# steps.py F.metal N... > OUT.metal - for each kernel, cut after each top-level statement and output every variable known there. n.idx names them.
import re, sys
from probe_help import HELP
K = open(sys.argv[1]).read().split('//----\n'); out = []; idx = []
def tops(body): # top-level statements as text blocks
    r = []; cur = ''
    for l in body.split('\n'):
        if not l.strip(): continue
        cur += l + '\n'
        if re.match(r'  (?!  )', l) and (cur.count('{') - cur.count('}')) == 0: r.append(cur); cur = ''
        elif (cur.count('{') - cur.count('}')) == 0: r.append(cur); cur = ''
    return r
for n in map(int, sys.argv[2:]):
    k = K[n]; a = k.index('{\n') + 2; head = k[:a].replace('using namespace metal;\n', 'using namespace metal;\n' + HELP); T = tops(k[a:k.rindex('  uint z=0;')]); vs = []; pre = ''
    for i, t in enumerate(T):
        pre += t; m = re.match(r'  (?:u?int|u?short|u?char|half|float)([234]?) (v\d+|g0)=', t); mm = re.search(r'\bint (g0)=', t)
        if m: vs.append(m[2])
        elif mm: vs.append('g0')
        m = re.match(r'  (\w+) (v\d+)\[(\d+)\];', t)
        if m: vs.append((m[2], int(m[3])))
        o = 'uint zz=0;' + ''.join(f'zz=rotate(zz,3u)^Q({v});' if isinstance(v, str) else f'for(int q=0;q<{v[1]};q++)zz=rotate(zz,3u)^Q({v[0]}[q]);' for v in vs)
        out.append(head + pre + f'  {o}O[i]=zz;\n}}\n'); idx.append(f'{n} step {i} {t.strip()[:1500]!r}')
open('n.idx','w').write('\n'.join(idx)); print('//----\n'.join(out), end='')
