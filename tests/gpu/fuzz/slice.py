#!/usr/bin/env python3
# slice.py F.metal N:STEP... > OUT - kernel N up to STEP, only the statements that feed the variable STEP sets, which alone is output
import re, sys
from probe_help import HELP
import importlib.util
src = open('steps.py').read(); exec(src[src.index('def tops'):src.index('for n in map')])
K = open(sys.argv[1]).read().split('//----\n'); out = []
for a in sys.argv[2:]:
    n, st = map(int, a.split(':')); k = K[n]; at = k.index('{\n') + 2; head = k[:at].replace('using namespace metal;\n', 'using namespace metal;\n' + HELP); T = tops(k[at:k.rindex('  uint z=0;')])[:st+1]
    sets = lambda t: set(re.findall(r'\b(v\d+|g0|G)(?:\.\w+|\[[^;=]*?\])?=(?!=)', t)) | set(re.findall(r'\b(?:u?int|u?short|u?char|half|float)[234]? (v\d+)\[', t))
    last = T[-1]; tgt = [v for v in re.findall(r'\b(v\d+|g0|G)(?:\.\w+|\[[^;=]*?\])?=(?!=)', last)]
    decl = lambda v: any(re.search(r'^  (?:u?int|u?short|u?char|half|float)[234]? %s\b' % v, t) for t in T)
    tgt = [v for v in dict.fromkeys(tgt) if decl(v) or v == 'g0'] or ['v1']
    for v in tgt[:3]:
        need = {v}; keep = []
        for t in reversed([t for t in T if 'i0=i' not in t]):
            if sets(t) & need: keep.append(t); need |= set(re.findall(r'\b(v\d+|g0|G)\b', t))
        arr = re.search(r'\b%s\[(\d+)\];' % v, ''.join(T)); o = f'uint zz=0;for(int q=0;q<{arr[1]};q++)zz=rotate(zz,3u)^Q({v}[q]);O[i]=zz;' if arr else f'O[i]=Q({v});'
        out.append(head + '  uint i0=i,l0=l;\n' + ''.join(reversed(keep)) + f'  {o}\n}}\n')
print('//----\n'.join(out), end='')
