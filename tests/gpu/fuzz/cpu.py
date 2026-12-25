#!/usr/bin/env python3
# cpu.py F.metal [N...] - run the kernels on the processor and write F.cpu in the same layout as F.ref; with F.ref there, list where the Mac's GPU differs.
import re, sys, subprocess, os, struct, concurrent.futures as cf
quiet = '-q' in sys.argv; sys.argv = [a for a in sys.argv if a != '-q']; f = sys.argv[1]; b = f[:-6]; K = open(f).read().split('//----\n'); want = list(map(int, sys.argv[2:])) or list(range(len(K))); D = os.path.abspath(os.path.dirname(__file__)); W = f'/tmp/cpuoracle-{os.getpid()}'; os.makedirs(W)
def conv(n):
    k = K[n]; tg = re.search(r'threadgroup (\w+)\s*\*\s*G', k); kv = k.index('kernel void'); body = k[k.index('{\n', kv) + 2:]; body = body[:body.rindex('}')]
    pre = re.sub(r'#.*\n|using namespace metal;\n', '', k[:kv]); mark = '/*@@*/'; rec = 'TR[[threadgroup' in k
    s = (pre + mark + body).replace('threadgroup_barrier(mem_flags::mem_threadgroup)', 'BAR->arrive_and_wait()')
    s = re.sub(r'uchar([24])\(\(\(device const packed_uchar\1\*\)C\)\[', r'uchar\1(((const pu\1*)C)[', s)
    s = re.sub(r'\buchar([24])\(\(\(const pu', r'(uchar\1)(((const pu', s)
    s = re.sub(r'\b(int|uint|short|ushort|char|uchar|float|half)([234])\(', r'mk<\1\2>(', s)
    s = re.sub(r'\bQ\(', 'Qv(', s)
    s = re.sub(r'\b(min|max|clamp|select|popcount|clz|ctz|reverse_bits|extract_bits|rotate|addsat|subsat|absdiff|hadd|rhadd|mulhi|abs|floor|ceil|rint|trunc|any|all|as_type)\s*(?=[(<])', r'm::\1', s)
    s = re.sub(r'\bfma\(', 'fmaf_(', s); s = s.replace('uint n=atomic_fetch_add_explicit(TA,1u,memory_order_relaxed)', 'uint n=fetch_add(TA,1u)').replace('uint>(', 'uint>(')
    s = re.sub(r'(?<![\w<])(int|uint|short|ushort|char|uchar|float|half|bool)\(', r'cv<\1>(', s)
    pre, s = s.split(mark); local = (f"{tg[1]} G[64*4]={{}};" if tg else '') + ('atomic_uint TA[3]={};static Rec TR[2048/sizeof(Rec)];' if rec else ''); bar = 'true' if tg or rec else 'false'
    return f'namespace n{n}{{\n{pre}static void k(ARGS){{{local}groups({bar},[&](uint i,uint l){{\n{s}}});}}}}\n'
def run(part):
    p, ns = part; src = f'{W}/{p}.cc'; open(src, 'w').write('#include "cpu.h"\n' + ''.join(conv(n) for n in ns) + '''int main(){static uint X[N];static short H[N];static uchar C[4*N];unsigned r=1;for(int i=0;i<N;i++){r=r*1664525+1013904223;X[i]=i%7?r^r>>13:(r>>28);H[i]=r>>11;}for(int i=0;i<4*N;i++){r=r*1664525+1013904223;C[i]=r>>19;}
''' + ''.join(f'{{static uint o[N+16+N*2];n{n}::k(o,X,H,C,(uchar*)(o+N+16),(ushort*)(o+N+16+N/2),(atomic_uint*)(o+N));fwrite(o,sizeof o,1,stdout);}}\n' for n in ns) + '}')
    text = open(src).read().split('\n'); start = [i + 1 for i, l in enumerate(text) if l.startswith('namespace n')]
    e = subprocess.run(['clang++', '-std=c++20', '-O1', '-w', '-fwrapv', '-ffp-contract=off', '-ferror-limit=0', '-I', D, src, '-o', src[:-3]], capture_output=True, text=True)
    if e.returncode: # leave out the kernels that do not compile
        bad = {max(j for j, a in enumerate(start) if a <= int(m)) for m in re.findall(r'^%s:(\d+):\d+: error' % re.escape(src), e.stderr, re.M)}; good = [n for j, n in enumerate(ns) if j not in bad]
        if not bad or not good or not quiet: return ns, None, e.stderr
        g, o, x = run((p, good)); at = {n: i for i, n in enumerate(g)}
        return ns, (None if o is None else b''.join(o[at[n]*S:(at[n]+1)*S] if n in at else bytes(S) for n in ns)), x
    return ns, subprocess.run([src[:-3]], capture_output=True).stdout, ''
S = 4 * (1024 + 16 + 2048); C = 12; parts = [(i, want[i::C]) for i in range(C) if want[i::C]]; res = {}
with cf.ThreadPoolExecutor(5) as ex:
    for ns, o, err in ex.map(run, parts):
        if o is None: print(err[:1500]); continue
        for j, n in enumerate(ns): res[n] = o[j*S:(j+1)*S]
open(b + '.cpu', 'wb').write(b''.join(res.get(n, bytes(S)) for n in range(len(K))))
if os.path.exists(b + '.ref'):
    R = open(b + '.ref', 'rb').read(); bad = 0; L = 4 * (1024 + 16 + 1536)
    for n in want:
        if n not in res: continue
        a = struct.unpack(f'<{L//4}I', res[n][:L]); m = struct.unpack(f'<{L//4}I', R[n*S:n*S+L]); d = [i for i in range(L//4) if a[i] != m[i]]
        if d: bad += 1
        if d and any(m[:1024]): print(f'{n} Mac GPU differs in {len(d)}, first at {d[0]}: processor {a[d[0]]:08x} Mac {m[d[0]]:08x}')
    print(len(res), 'kernels run,', bad, 'where the Mac differs from the processor')
subprocess.run(['rm', '-rf', W])
