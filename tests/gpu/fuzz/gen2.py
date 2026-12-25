#!/usr/bin/env python3
# gen2.py SEED COUNT - like gen.py with more of the language: exact floats, 64-bit numbers, constant tables, functions by reference, structures, small stores, counters in shared memory.
import sys, random
a = sys.argv; import gen, io
R = gen.R; r = R.random; pick = R.choice; INT = gen.INT
class H2(gen.G):
    def __init__(s): super().__init__(); s.pre = ''; s.np = 0; s.f64 = []; s.fx = []; s.busy = 0
    def table(s):
        t = pick(['char','uchar','short','ushort','int','uint','float','char2','short2','int4','uchar4']); b = t.rstrip('24'); w = int(t[len(b):] or 1); m = pick([8,16,32,64,256]); s.np += 1; n = f't{s.np}'
        rng = dict(char=(-128,127), uchar=(0,255), short=(-32768,32767), ushort=(0,65535), int=(-99999,99999), uint=(0,99999), float=(0,250))[b]
        one = lambda: ','.join(str(R.randint(*rng)) for _ in range(w)); s.pre += f'static constant {t} {n}[{m}]={{{",".join(one() if w == 1 else f"{t}({one()})" for _ in range(m))}}};\n'
        return n, b, w, m
    def ex(s, t, w):
        if s.busy < 3 and s.depth < 5 and r() < .16:
            s.busy += 1
            try:
                k = r()
                if k < .4: # constant table
                    n, b, tw, m = s.table(); e = f'{n}[({s.e("uint",1)}+0u)&{m-1}]'
                    if tw > 1: e += '.' + ''.join(pick('xyzw'[:tw]) for _ in range(w)) if w > 1 or True else ''
                    return s.conv(e, b, t, w) if tw > 1 or w == 1 else f'{s.tn(t,w)}({s.conv(e, b, t, 1)})'
                if k < .75 and w == 1 and t not in ('half',): # function, sometimes changing a caller's variable
                    s.np += 1; n = f'f{s.np}'; q = H2.__new__(H2); q.__dict__.update(s.__dict__); q.v = [('a','int',1),('b',t,1),('i0','uint',1),('l0','uint',1)]; q.mut = []; q.arr = []; q.depth = 3
                    e1 = q.e(t,1); e2 = q.e(t,1); s.np = q.np; s.pre = q.pre
                    at = pick(['', '__attribute__((noinline)) ']); s.pre += f'static {at}{t} {n}(int a,{t} b,uint i,device const uint*X,device const short*H,device const uchar*C,uint i0,uint l0){{ {t} c={e1}; if(a>{R.randint(-50,50)}) return {e2}; return c; }}\n'
                    return f'{n}({s.e("int",1)},{s.e(t,1)},i,X,H,C,i0,l0)'
                if w == 1 and t in ('int','uint','short','ushort'): # 64 bits
                    A = f'ulong({s.e("uint",1)})'; Bb = f'({pick(["ulong","long"])}({s.e(pick(["int","uint","short"]),1)}){pick(["+","*","^","-","|"])}{pick(["ulong","long"])}({s.e(pick(["int","uint"]),1)}))'
                    return f'{t}(({A}{pick(["+","*","^","-","&"])}ulong({Bb}))>>{pick([0,7,16,31,32,33,48])})'
            finally: s.busy -= 1
        return super().ex(t, w)
    def fe(s, d=0): # exact float
        k = r(); o = s.fx
        if d > 3 or k < .2: return pick(o) if o and r() < .7 else pick([f'(float(int({s.e("int",1,2)}))*{pick(["0.0625f","0.00390625f","1.0f","3.0f"])})', f'float({s.e(pick(["short","uchar","char","ushort","uint"]),1,2)})', pick(['0.5f','1.0f','(-2.0f)','3.14159f','0.1f','255.0f','(-0.3f)'])])
        a, b, c = s.fe(d+1), s.fe(d+1), s.fe(d+1)
        if k < .4: return f'fl({a}{pick(["+"," - "])}{b})'
        if k < .55: return f'fl({a}*{b})'
        if k < .63: return f'fl(fma({a},{b},{c}))'
        if k < .73: return f'{pick(["min","max"])}({a},{b})'
        if k < .80: return f'({a}{pick(["<","<=",">",">=","==","!="])}{b}?{a}:{c})'
        if k < .90: return f'{pick(["floor","ceil","abs","rint","trunc"])}({a})'
        if k < .95: return f'select({a},{b},{a}{pick(["<",">="])}{c})'
        return f'float(half(clamp({a},-2000.0f,2000.0f)))'
def kernel(k):
    s = H2(); s.v += [('i0','uint',1),('l0','uint',1)]; body = ''; args = ''; tail = ''
    for _ in range(R.randint(2, 6)):
        q = r()
        if q < .45:
            n = f'w{len(s.fx)}'; body += f'  float {n}={s.fe()};\n'; s.fx.append(n)
        elif q < .55 and s.fx: body += f'  for(int q=0;q<{R.randint(2,9)};q++){{{pick(s.fx)}=fl({s.fe(2)}+{pick(s.fx)}*0.5f);}}\n'
        else: body += '  ' + s.stmt(1) + '\n'
    if r() < .35: # list of records in shared memory, filled through a counter, then summed in any order
        m = pick([32,64]); t = pick(['short','uchar','ushort','int']); args = f',threadgroup atomic_uint*TA[[threadgroup(0)]],threadgroup Rec*TR[[threadgroup(1)]]'
        s.pre += f'struct Rec {{ {t} a; {pick(["uchar","short","int"])} b; float c; {pick(["char2 d","ushort2 d","int2 d"])}; }};\n'
        body += f'  if(l0<3)atomic_store_explicit(TA+l0,0u,memory_order_relaxed);\n  threadgroup_barrier(mem_flags::mem_threadgroup);\n  if({s.boolean()}){{uint n=atomic_fetch_add_explicit(TA,1u,memory_order_relaxed);TR[n].a={s.e(t,1)};TR[n].b={s.e("short",1)};TR[n].c={s.conv(s.e("ushort",1),"ushort","float",1)};TR[n].d.x={s.e("char",1)};TR[n].d.y={s.e("char",1)};}}\n  atomic_fetch_max_explicit(TA+1,uint({s.e("ushort",1)}),memory_order_relaxed);\n  threadgroup_barrier(mem_flags::mem_threadgroup);\n'
        body += '  uint tn=atomic_load_explicit(TA,memory_order_relaxed),ts=0;for(uint q=0;q<tn;q++){Rec e=TR[q];ts+=uint(int(e.a))*3u+uint(int(e.b))*7u+uint(int(e.c))*11u+uint(int(e.d.x))*13u+uint(int(e.d.y));ts^=0u;}ts=ts*31u+tn*17u+atomic_load_explicit(TA+1,memory_order_relaxed);\n'
        tail += 'z=rotate(z,5u)^ts;'
    for n in s.fx: tail += f'z=rotate(z,5u)^as_type<uint>({n}+0.0f);'
    for n, t, w in s.v:
        if n in ('i0','l0'): continue
        for c in ('xyzw'[:w] if w > 1 else ['']): tail += f'z=rotate(z,5u)^uint(int({n}{"."+c if c else ""}));'
    q = r()
    if q < .15: tail += 'O8[i*2+1]=uchar(z>>3);'
    elif q < .3: tail += 'O16[i*2+1]=ushort(z>>7);'
    elif q < .4: tail += '((device packed_uchar3*)O8)[i%600]=packed_uchar3(uchar3(uchar(i%600),7,uchar((i%600)>>3)));'
    tr = 'float fl(float x){return abs(x)<0.000001f?0.0f:clamp(x,-1000000.0f,1000000.0f);}\n'
    return f'#include <metal_stdlib>\nusing namespace metal;\n#pragma METAL fp math_mode(safe)\n#pragma METAL fp contract(off)\nstatic {tr}{s.pre}kernel void k(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],device const short*H[[buffer(2)]],device const uchar*C[[buffer(3)]],device uchar*O8[[buffer(4)]],device ushort*O16[[buffer(5)]],device atomic_uint*A[[buffer(6)]]{args},uint i[[thread_position_in_grid]],uint l[[thread_index_in_threadgroup]]){{\n  uint i0=i,l0=l;\n{body}  uint z=0;{tail}\n  O[i]=z;\n}}\n'
if __name__ == '__main__': print('//----\n'.join(kernel(k) for k in range(int(sys.argv[2]))), end='')
