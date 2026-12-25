#!/usr/bin/env python3
# probe.py F.metal N:VAR... > OUT.metal - for the first top-level statement that sets VAR (or G for g0), one variant per sub-expression. n.idx names them.
import re, sys
K = open(sys.argv[1]).read().split('//----\n'); out = []; idx = []
HELP = ''.join(f'static uint Q({t} x){{return uint(int(x));}}\n' + ''.join(f'static uint Q({t}{w} x){{uint z=0;for(int k=0;k<{w};k++)z=rotate(z,7u)^uint(int(x[k]));return z;}}\n' for w in (2,3,4)) for t in ('bool','char','uchar','short','ushort','int','uint','half','float'))
def subs(e):
    r = set()
    for m in re.finditer(r'(?<![\w.])(as_type<\w+>|[a-zA-Z_]\w*)?\(', e):
        d = 0
        for j in range(m.end()-1, len(e)):
            d += e[j] == '('; d -= e[j] == ')'
            if d == 0: break
        x = e[m.start():j+1]
        if d == 0 and ',' not in (x if x[0]=='(' else ''): r.add(x)
    for m in re.finditer(r'(?<![\w.])([a-zA-Z_]\w*)\[', e):
        d = 0
        for j in range(m.end()-1, len(e)):
            d += e[j] == '['; d -= e[j] == ']'
            if d == 0: break
        r.add(e[m.start():j+1])
    return sorted(r, key=len)
for a in sys.argv[2:]:
    n, v = a.split(':'); n = int(n); v = v.split('.')[0]; k = K[n]; a0 = k.index('{\n') + 2; head = k[:a0].replace('using namespace metal;\n', 'using namespace metal;\n' + HELP); L = k[a0:].split('\n'); pre = []
    for l in L:
        s = l.strip(); top = re.match(r'  \S', l)
        if v == 'g0' and s.startswith('G[l]='): e = s[5:s.index(';threadgroup_barrier')]; break
        m = re.match(r'(?:\w+ )?%s(?:\.\w+)?=(.*);$' % v, s)
        if m and top: e = m[1]; break
        pre.append(l)
    else: continue
    for x in subs(e): out.append(head + '\n'.join(pre) + f'\n  O[i]=Q({x});\n}}\n'); idx.append(f'{n}:{v} {x}')
open('n.idx','w').write('\n'.join(idx)); print('//----\n'.join(out), end='')
