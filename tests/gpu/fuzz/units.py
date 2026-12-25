#!/usr/bin/env python3
# units.py > units.metal - every integer operation on every small type and width, one kernel each; units.idx names them
from probe_help import HELP
ts = dict(char=8, uchar=8, short=16, ushort=16, int=32, uint=32); K = []; I = []
U1 = ['popcount(a)','clz(a)','ctz(a)','reverse_bits(a)','T(~a)','T(-a)','T(abs(IW(a)))','extract_bits(a,2u,3u)','T(a>>T(B-1))','T(UW(a)<<1)','T(reverse_bits(a)>>T(3))','T(uint(a)*uint(popcount(a)))','T(int(a)/7)','T(int(a)%7)','T(int(a)>>2)','T(float(a)*0.5f)','T(half(int(a)&255))']
U2 = ['T(UW(a)+UW(b))','T(UW(a)-UW(b))','T(UW(a)*UW(b))','T(a&b)','T(a|b)','T(a^b)','min(a,b)','max(a,b)','mulhi(a,b)','addsat(a,b)','subsat(a,b)','absdiff(a,b)','hadd(a,b)','rhadd(a,b)','rotate(a,T(b&T(B-1)))','T(a>>T(b&T(B-1)))','T(UW(a)<<(UW(b)&(B-1)))','select(a,b,a<b)','T(a/max(b,T(1)))','T(a%max(b,T(1)))','insert_bits(a,b,3u,4u)','T(max(T(a&T(3)),T(31)))','T(min(T(a&T(3)),T(31)))','clamp(a,T(3),T(100))','T(uint(a<b)+uint(a==b)*2)','T(abs(IW(a)-IW(b)))','T(reverse_bits(a)^b)','T(popcount(a)-clz(b))','madhi(a,b,a)','T(a<b?a:T(a&b))']
for t, B in ts.items():
    for w in (1, 2, 4):
        T = t + (str(w) if w > 1 else ''); UW = 'uint' + (str(w) if w > 1 else ''); IW = 'int' + (str(w) if w > 1 else '')
        for e in U1 + U2:
            if w > 1 and ('?' in e or 'int(a' in e or 'uint(' in e or 'float(a' in e or 'half(' in e): continue
            src = {8:'C[(i*%d+%d)&1023]', 16:'H[(i*%d+%d)&1023]', 32:'X[(i*%d+%d)&1023]'}[B]
            ld = lambda o: f'{T}(' + ','.join(f'{t}({src % (2*k+1, o+77*k)})' for k in range(w)) + ')'
            K.append(f'#include <metal_stdlib>\nusing namespace metal;\n{HELP}typedef {T} T;typedef {UW} UW;typedef {IW} IW;constant int B={B};\nkernel void k(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],device const short*H[[buffer(2)]],device const uchar*C[[buffer(3)]],uint i[[thread_position_in_grid]]){{\n  T a={ld(5)};T b={ld(400)};\n  O[i]=Q({e});\n}}\n'); I.append(f'{T}: {e}')
open('n.idx','w').write('\n'.join(I)); print('//----\n'.join(K), end='')
