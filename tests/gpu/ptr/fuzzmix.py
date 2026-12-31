#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# fuzzmix.py SEED COUNT: kernels whose variables hold pointers to device memory, to threadgroup memory or none, side by side and in the same place
import random,sys
r=random.Random(int(sys.argv[1])*7919+5); n=int(sys.argv[2])
print('''#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
union Any { device uint *d; threadgroup uint *t; ulong z; };
struct Tag { Any at; uint kind; }; // 0 none, 1 threadgroup, 2 device
struct W { device uint *d; threadgroup uint *t; Tag g; uint n; device uint *e; };
struct V { uint k; threadgroup uint *t; float4 pad; W w[2]; };
static uint get(Tag g, uint j) { return g.kind == 0 ? j : g.kind == 1 ? g.at.t[j] : g.at.d[j]; }
static void put(Tag g, uint j, uint v) { if (g.kind == 1) g.at.t[j] = v; else if (g.kind == 2) g.at.d[j] = v; }
static uint add(Tag g, uint j, uint v) { return g.kind == 0 ? v : g.kind == 1 ? atomic_fetch_add_explicit((threadgroup atomic_uint *)(g.at.t + j), v, memory_order_relaxed) : atomic_fetch_add_explicit((device atomic_uint *)(g.at.d + j), v, memory_order_relaxed); }
static Tag T(threadgroup uint *t) { Tag g; g.at.t = t; g.kind = 1; return g; }
static Tag D(device uint *d) { Tag g; g.at.d = d; g.kind = 2; return g; }
static Tag None() { Tag g; g.at.d = nullptr; g.kind = 0; return g; }
static Tag up(Tag g, uint n) { if (g.kind == 1) g.at.t += n; else if (g.kind == 2) g.at.d += n; return g; }
static Tag num(Tag g, uint n) { if (g.kind) g.at.z += n * 4ul; return g; }
static Tag cast(Tag g) { if (g.kind == 1) { ulong z = (ulong)g.at.t; g.at.t = (threadgroup uint *)z; } else if (g.kind == 2) { ulong z = (ulong)g.at.d; g.at.d = (device uint *)z; } return g; }
__attribute__((noinline)) static uint get2(thread Tag &g, uint j) { return get(g, j); }
__attribute__((noinline)) static void put2(thread Tag &g, uint j, uint v) { put(g, j, v); }
__attribute__((noinline)) static Tag pick(Tag x, Tag y, uint n) { for (uint j = 0; j < n; j++) { if (get(x, j) & 1) return y; x = j & 1 ? y : up(x, 1); } return x; }
__attribute__((noinline)) static void work(thread W &w, uint n) { for (uint j = 0; j < n; j++) { w.t[j] += w.d[j + 1]; if (w.t[j] & 1) { w.g = T(w.t + 1); w.d = w.e; } else { w.e = w.d + 1; } w.n += get(w.g, j); } }
__attribute__((noinline)) static threadgroup uint *own(W w, uint n) { return n & 1 ? w.t : w.t + (n & 7); }''')
def kernel(q):
    out=[];ind=1;c0=[0];tags=['g','h'];ws=['w'];arr=[('q',4)];loops=0
    def w(s): out.append('  '*ind+s)
    def nm(p): c0[0]+=1; return p+str(c0[0])
    def X(): return r.choice(['u[i]','u[j]','k.x','k.y','j','1','2','3','s','u[k.z]','u[j+1]'])
    def I(m=7): return '((%s)&%d)'%(X(),m)
    def C(): return r.choice(['u[%s] & 1','u[%s] > 3','u[%s] == 2','(u[%s] ^ s) & 1'])%I()
    def Q(): a,s=r.choice(arr); return '%s[%s]'%(a,I(s-1) if s in(2,4) else '(%s)%%%d'%(X(),s))
    def WW(): return r.choice(ws+['v.w[%s]'%I(1),'v.w[0]'])
    def G():
        c=r.random()
        return r.choice(tags) if c<.5 else Q() if c<.75 else WW()+'.g'
    def Tp(): return r.choice(['tu + %s'%I(15),WW()+'.t','v.t','(%s ? %s.t : tu + 32)'%(C(),WW()),'own(%s, %s)'%(WW(),I()),'(%s.t + %s)'%(WW(),I(3))])
    def Dp(): return r.choice(['au + %s'%I(15),'bu + %s'%I(15),WW()+'.d',WW()+'.e','(%s ? %s.d : bu)'%(C(),WW()),'(%s.e + %s)'%(WW(),I(3))])
    def GE():
        c=r.random()
        if c<.2: return 'T(%s)'%Tp()
        if c<.4: return 'D(%s)'%Dp()
        if c<.46: return 'None()'
        if c<.56: return 'up(%s, %s)'%(G(),I(3))
        if c<.62: return 'num(%s, %s)'%(G(),I(3))
        if c<.68: return 'cast(%s)'%G()
        if c<.76: return 'pick(%s, %s, %s)'%(G(),G(),I(3))
        if c<.92: return '(%s ? %s : %s)'%(C(),G(),G())
        return G()
    def stmt(d,loop):
        nonlocal ind,loops
        c=r.random()
        if c<.16: w('%s = %s;'%(G(),GE()))
        elif c<.21: v=nm('g'); w('Tag %s = %s;'%(v,GE())); tags.append(v)
        elif c<.27: x=WW(); f=r.choice('tde'); w('%s.%s = %s;'%(x,f,Tp() if f=='t' else Dp()))
        elif c<.30: w('v.t = %s;'%Tp())
        elif c<.34: w('%s = %s;'%(WW(),r.choice([WW(),'(%s ? %s : %s)'%(C(),WW(),WW())])))
        elif c<.36: w('%s = %s;'%tuple(r.sample(['v','v2'],2)))
        elif c<.46: w('%s(%s, %s, %s);'%('put',G(),I(),X()))
        elif c<.50: w('put2(%s, %s, %s);'%(r.choice(tags),I(),X()))
        elif c<.58: w('s = s * 3 + get(%s, %s);'%(G(),I()))
        elif c<.61: w('s += get2(%s, %s);'%(r.choice(tags),I()))
        elif c<.66: w('s ^= add(%s, %s, %s);'%(G(),I(),X()))
        elif c<.70: w('%s.t[%s] ^= %s.d[%s];'%(WW(),I(),WW(),I()))
        elif c<.73: w('*(%s) = s;'%r.choice([Tp(),Dp()]))
        elif c<.76: w('work(%s, %s);'%(r.choice(ws),I(3)))
        elif c<.78: w('%s = {};'%r.choice(['g','h']))
        elif c<.81 and loop: w('if (%s) %s;'%(C(),r.choice(['break','continue'])))
        elif c<.82: w('if (%s.at.z) s++;'%r.choice(tags))
        elif d<4:
            k=r.random(); s=len(tags); L=loop
            if k<.45 and loops<2: v='j' ; w('for (uint j = 0; j < %s; j++) {'%r.choice(['k.x','4','6','u[i]'])); L=True; loops+=1; lp=1
            else: w('if (%s) {'%C()); lp=0
            ind+=1
            for _ in range(r.randint(1,5)): stmt(d+1,L)
            ind-=1; del tags[s:]; loops-=lp
            if not lp and r.random()<.5:
                w('} else {'); ind+=1
                for _ in range(r.randint(1,4)): stmt(d+1,loop)
                ind-=1; del tags[s:]
            w('}')
    w('threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;')
    w('Tag g = %s, h = %s, q[4];'%(r.choice(['T(tu)','D(au)']),r.choice(['None()','D(bu)','T(tu + 5)'])))
    out[-1] += (' for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }')
    w('W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;')
    if r.random()<.5: x=nm('w'); w('W %s = { au + 1, tu + 1, h, 5, bu };'%x); ws.append(x)
    if r.random()<.3: w('Tag qq[3] = { g, h, g };'); arr.append(('qq',3))
    for _ in range(r.randint(4,10)): stmt(0,False)
    w('put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];')
    return 'kernel void f%d(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {\n'%q+'\n'.join(out)+'\n}'
for q in range(n): print(kernel(q))
