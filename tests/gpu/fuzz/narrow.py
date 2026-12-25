#!/usr/bin/env python3
# narrow.py F.metal N... > OUT.metal - for each kernel N, one variant per variable that outputs only that variable. OUT.idx names them.
import re, sys
K = open(sys.argv[1]).read().split('//----\n'); out = []; idx = []
for n in map(int, sys.argv[2:]):
    k = K[n]; a = k.rindex('  uint z=0;'); tail = k[a:]; body = k[:a]
    for m in re.finditer(r'z=rotate\(z,5u\)\^uint\(int\(([\w.]+)\)\);', tail):
        out.append(body + f'  O[i]=uint(int({m[1]}));\n}}\n'); idx.append(f'{n} {m[1]}')
    if 'atomic' in tail or 'O8' in tail or 'O16' in tail: out.append(k); idx.append(f'{n} all')
open('n.idx','w').write('\n'.join(idx)); print('//----\n'.join(out), end='')
