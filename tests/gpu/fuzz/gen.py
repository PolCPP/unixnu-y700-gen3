#!/usr/bin/env python3
# gen.py SEED COUNT - random Metal kernels without undefined behaviour; both GPUs must give the same bits. One kernel per library, split by //----
import random, sys
R = random.Random(int(sys.argv[1])); r = R.random; pick = R.choice
INT = ['int','uint','short','ushort','char','uchar']; BITS = dict(int=32,uint=32,short=16,ushort=16,char=8,uchar=8)
class G:
    def __init__(s): s.v = []; s.n = 0; s.depth = 0; s.mut = []; s.arr = []; s.tg = []; s.helpers = []; s.inloop = 0
    def ty(s):
        t = pick(INT + ['float','half','int','uint','ushort','short']); w = pick([1,1,1,1,2,3,4]); return t, w
    def name(s): s.n += 1; return f'v{s.n}'
    def tn(s, t, w): return t if w == 1 else f'{t}{w}'
    def vars(s, t, w): return [n for n, tt, ww in s.v if tt == t and ww == w]
    def const(s, t, w):
        def c():
            if t in ('float','half'): return pick(['0.0f','1.0f','2.0f','0.5f','-1.0f','3.0f','7.0f','0.25f'])
            if t in ('uint','ushort','uchar'): return str(pick([0,1,2,3,5,7,8,15,31,63,127,200,255] + ([1000,65535,0x8000] if t != 'uchar' else []) + ([0x7fffffff,'0x80000000u','0xffffffffu','0x01010101u'] if t == 'uint' else [])))
            return str(pick([0,1,2,3,-1,-2,5,7,15,31,100,127,-128] + ([1000,-1000,32767] if t != 'char' else [])))
        return f'{s.tn(t,w)}({",".join(c() for _ in range(w if r() < .5 else 1))})'
    def leaf(s, t, w):
        o = s.vars(t, w)
        if o and r() < .75: return pick(o)
        wide = [(n, ww) for n, tt, ww in s.v if tt == t and ww > 1]
        if wide and r() < .6:
            n, ww = pick(wide); return n + '.' + ''.join(pick('xyzw'[:ww]) for _ in range(w))
        if r() < .35: return s.load(t, w)
        return s.const(t, w)
    def load(s, t, w):
        i = f'(({s.e("uint",1,3)})&1023)' if s.depth < 3 else f'((i*{pick([1,3,5,7])}+{R.randrange(99)})&1023)'
        if t in ('float','half'): return s.conv(s.load(pick(['short','uchar','char']), w), pick(['short','char','uchar']), t, w) if r() < .5 else f'{s.tn(t,w)}(X[{i}]&255)'
        src = dict(int=f'int(X[{i}])', uint=f'X[{i}]', short=f'H[{i}]', ushort=f'ushort(H[{i}])', char=f'char(C[{i}])', uchar=f'C[{i}]')[t]
        if w == 1: return src
        if r() < .4 and w != 3 : # packed / reinterpret loads
            if t == 'uchar' and w == 4: return f'as_type<uchar4>(X[{i}])'
            if t == 'char' and w == 4: return f'as_type<char4>(X[{i}])'
            if t in ('short','ushort') and w == 2: return f'as_type<{t}2>(X[{i}])'
            if t == 'uchar': return f'uchar{w}(((device const packed_uchar{w}*)C)[{i}])'
        return f'{s.tn(t,w)}({",".join(dict(int="int(X[%s])",uint="X[%s]",short="H[%s]",ushort="ushort(H[%s])",char="char(C[%s])",uchar="C[%s]")[t] % f"(i*{k*2+1}+{R.randrange(999)})&1023" for k in range(w))})'
    def small(s, e, t, w): # keep floats exact: whole numbers up to 255 in halves, 4095 in floats
        return f'{s.tn(t,w)}({s.tn("int",w)}({e})&{255 if t=="half" else 1023})'
    def conv(s, e, a, t, w):
        if a in ('float','half') and t not in ('float','half'): return f'{s.tn(t,w)}({s.tn("int",w)}({e})&{127})'
        if t in ('float','half') and a not in ('float','half'): return f'{s.tn(t,w)}({s.tn("int",w)}({e})&{255 if t=="half" else 1023})'
        return f'{s.tn(t,w)}({e})'
    def boolean(s, w=1):
        s.depth += 1; t = pick(INT + ['float','half']); a = s.e(t, w); b = s.e(t, w); s.depth -= 1
        c = f'({a} {pick(["<","<=",">",">=","==","!="])} {b})'
        if w > 1: return c
        if r() < .2: return f'({c}{pick(["&&","||"])}{s.boolean()})' if s.depth < 4 else c
        return f'!{c}' if r() < .1 else c
    def e(s, t, w, deep=0):
        s.depth += 1 + deep
        try: return s.ex(t, w)
        finally: s.depth -= 1 + deep
    def ex(s, t, w):
        if s.depth > 4 or r() < .15: return s.leaf(t, w)
        T = s.tn(t, w); k = r()
        if t in ('float','half'):
            a, b = s.e(t,w), s.e(t,w)
            if k < .30: return s.small(f'{a}{pick("+-")}{b}', t, w)
            if k < .45: return s.small(f'{a}*{s.const(t,w)}', t, w)
            if k < .65: return f'{pick(["min","max"])}({a},{b})'
            if k < .75: return f'{pick(["floor","abs","ceil","rint","trunc"])}({a})'
            if k < .85: return f'select({a},{b},{s.boolean(w)})'
            if k < .92: return f'clamp({a},{T}(3),{T}(200))'
            a2 = pick(INT); return s.conv(s.e(a2,w), a2, t, w)
        B = BITS[t]; U = s.tn('uint', w); a = s.e(t,w); b = s.e(t,w)
        if k < .20: return f'{T}({U}({a}){pick("+-*")}{U}({b}))'
        if k < .34: return f'{T}({a}{pick("&|^")}{b})'
        if k < .42: return f'{T}({a}>>{T}({b}&{T}({B-1})))'
        if k < .48: return f'{T}({U}({a})<<({U}({b})&{B-1}))'
        if k < .56: return f'{pick(["min","max"])}({a},{b})'
        if k < .63: return f'select({a},{b},{s.boolean(w)})'
        if k < .69: f = pick(["popcount","clz","ctz","reverse_bits"]); return f'{T}(popcount({U}({a}){"&"+str(2**B-1)+"u" if B<32 else ""}))' if f == 'popcount' else f'{f}({a})'
        if k < .73 and t in ('uint','ushort','uchar'): return f'({a}{pick("/%")}max({b},{T}(1)))' if B == 32 else f'{T}({a}{pick("/%")}max({b},{T}(1)))'
        if k < .73: return f'{T}({s.tn("int",w)}({a}{"&0xffffff" if B==32 else ""}){pick("/%")}{s.tn("int",w)}({pick([3,7,-5,10,255,16])}))'
        if k < .76: return f'{T}(abs({s.tn("int",w)}({a}{"&0xffffff" if B==32 else ""})-{s.tn("int",w)}({b}{"&0xffffff" if B==32 else ""})))'
        if k < .79: return f'{T}({pick(["addsat","subsat","absdiff","hadd","rhadd","mulhi"])}({s.load(t,w)},{b}))' # absdiff gives the unsigned type
        if k < .81: return f'rotate({a},{T}({b}&{T}({B-1})))'
        if k < .83 and B >= 16: return f'{"extract_bits"}({a},{R.randrange(B//2)}u,{R.randrange(1,B//2)}u)'
        if k < .85 and t == 'uint' and w == 1: return f'as_type<uint>({pick(["uchar","char"])}4({s.e(pick(["uchar","char"]),4)}))' if r()<.5 else f'as_type<uint>({s.e("ushort",2)})'
        if k < .87 and w == 1: x = s.boolean(); return f'{T}({x}?{a}:{b})'
        if k < .89 and w == 1 and t in('int','uint'): return f'{t}({pick(["any","all"])}{s.boolean(pick([2,3,4]))})'
        if s.arr and k < .93 and w == 1:
            n, tt, m = pick(s.arr)
            return s.conv(f'{n}[({s.e("uint",1)}+0u)&{m-1}]', tt, t, 1)
        a2 = pick(INT + ['float']); return s.conv(s.e(a2,w), a2, t, w)
    def block(s, d, k):
        sv, sm, sa = len(s.v), len(s.mut), len(s.arr); o = ''.join('  '*d + s.stmt(d) + '\n' for _ in range(k)); del s.v[sv:]; del s.mut[sm:]; del s.arr[sa:]; return o
    def stmt(s, d):
        k = r(); P = '  '*d
        if k < .38 or not s.mut:
            t, w = s.ty(); e = s.e(t, w); n = s.name(); s.v.append((n,t,w)); s.mut.append((n,t,w)); return f'{s.tn(t,w)} {n}={e};'
        if k < .60:
            n, t, w = pick(s.mut)
            if w > 1 and r() < .4:
                c = ''.join(R.sample('xyzw'[:w], R.randint(1,w))); return f'{n}.{c}={s.e(t,len(c))};'
            return f'{n}={s.e(t,w)};'
        if k < .72 and d < 4: return f'if({s.boolean()}){{\n{s.block(d+1,R.randint(1,3))}{P}}}' + (f'else{{\n{s.block(d+1,R.randint(1,2))}{P}}}' if r() < .5 else '')
        if k < .82 and d < 3:
            n = s.name(); lim = pick(['3','5','8','16',f'int(({s.e("uint",1)})&7)',f'int(({s.e("uint",1)})&15)']); s.v.append((n,'int',1)); s.inloop += 1; b = s.block(d+1, R.randint(1,4)); s.inloop -= 1
            brk = f'{P}  if({s.boolean()}){pick(["break","continue"])};\n' if r() < .5 else ''; s.v.pop(); return f'for(int {n}=0;{n}<{lim};{n}++){{\n{brk if r()<.5 else ""}{b}{brk if r()<.5 else ""}{P}}}'
        if k < .88:
            n = s.name(); t = pick(INT + ['float']); m = pick([4,8,16,32]); j = s.name(); s.v.append((j,'int',1)); e = s.e(t,1); s.v.pop(); s.arr.append((n,t,m))
            return f'{t} {n}[{m}];for(int {j}=0;{j}<{m};{j}++){n}[{j}]={e};'
        if k < .94 and s.arr: n, t, m = pick(s.arr); return f'{n}[({s.e("uint",1)})&{m-1}]={s.e(t,1)};'
        if k < .97 and d < 3:
            n, t, w = pick([v for v in s.mut if v[2] == 1] or s.mut)
            if w == 1: return f'switch(({s.e("uint",1)}+0u)&3){{' + ''.join(f'case {c}:{n}={s.e(t,1)};{pick(["break;","break;",""])}' for c in range(3)) + f'default:{n}={s.e(t,1)};}}'
        n, t, w = pick(s.mut); return f'{n}={s.e(t,w)};'
def kernel(k):
    s = G(); s.v += [('i0','uint',1),('l0','uint',1)]; body = s.block(1, 0); body = ''
    for _ in range(R.randint(4, 12)): body += '  ' + s.stmt(1) + '\n'
    tg = ''; args = ''
    if r() < .45: # shared memory in the group
        t = pick(INT); e = s.e(t,1); m = 64; body += f'  G[l]={t}({e});threadgroup_barrier(mem_flags::mem_threadgroup);\n  int g0=int(G[(l*{pick([1,3,5])}+{R.randrange(64)})&63]);threadgroup_barrier(mem_flags::mem_threadgroup);\n'; s.v.append(('g0','int',1)); s.mut.append(('g0','int',1)); args = f',threadgroup {t}*G[[threadgroup(0)]]'
        for _ in range(R.randint(1,4)): body += '  ' + s.stmt(1) + '\n'
    out = 'uint z=0;'
    for n, t, w in s.v:
        if n in ('i0','l0'): continue
        for c in ('xyzw'[:w] if w > 1 else ['']): out += f'z=rotate(z,5u)^uint(int({n}{"."+c if c else ""}));'
    q = r()
    if q < .2: out += 'O8[i*2+1]=uchar(z>>3);'
    elif q < .4: out += 'O16[i*2+1]=ushort(z>>7);'
    if r() < .3: out += 'atomic_fetch_add_explicit(A+(z&7),z>>8,memory_order_relaxed);' + pick(['atomic_fetch_max_explicit(A+8,z,memory_order_relaxed);','atomic_fetch_xor_explicit(A+9,z,memory_order_relaxed);','atomic_fetch_min_explicit(A+10,z|1u,memory_order_relaxed);'])
    return f'#include <metal_stdlib>\nusing namespace metal;\nkernel void k(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],device const short*H[[buffer(2)]],device const uchar*C[[buffer(3)]],device uchar*O8[[buffer(4)]],device ushort*O16[[buffer(5)]],device atomic_uint*A[[buffer(6)]]{args},uint i[[thread_position_in_grid]],uint l[[thread_index_in_threadgroup]]){{\n  uint i0=i,l0=l;\n{body}  {out}\n  O[i]=z;\n}}\n'
if __name__ == '__main__': print('//----\n'.join(kernel(k) for k in range(int(sys.argv[2]))), end='')
