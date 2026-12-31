#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# fuzz.py SEED COUNT: kernels with pointers to buffers in variables of every kind, for the watch ("no base at all" must never be said)
import random,sys
r=random.Random(int(sys.argv[1])); n=int(sys.argv[2])
print('''#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct S1 { device M *x; device M *y; }; struct S2 { uint k; device M *x; float4 v; device M *y; }; struct S3 { S1 s[2]; S2 t; device M *x; device M *y; };
struct S4 { device M *l[8]; device M *x; device M *y; }; struct S5 { float4 pad[3]; device M *x; device M *y; };
static M val(uint i) { return { float4(i), float4(i+1), float4(i+2), float4(i+3) }; }
static uint side(uint x) { return x * 7u + 3u; }
__attribute__((noinline)) static device M *h1(device M *p, device M *q, device uint *u, uint n) { for (uint j = 0; j < n; j++) { if (u[j] == 5) return p + j; if (u[j] == 6) { q += 2; continue; } p = q + u[j]; } return n > 3 ? q : p; }
__attribute__((noinline)) static S1 h2(thread S1 &s, device M *q, uint n) { S1 t = s; if (n & 1) { s.x = q; t.y = s.x + 1; } else t.x = t.y; return t; }
__attribute__((noinline)) static void h3(thread S1 *s, uint n, uint i) { for (uint j = 0; j < n; j++) { s[j & 3].x[i] = val(j); s[j & 3].y = s[(j + 1) & 3].x; } }
static device M &h4(device M *p, uint n) { return p[n]; }
__attribute__((noinline)) static void h5(device M *p, uint n) { if (n > 8) return; p->a = float4(n); }''')
T=['S1','S2','S3','S4','S5']
def kernel(q):
    out=[];ind=1;vars=['a','b'];arr=[];st=[];mats=[]
    def w(s): out.append('  '*ind+s)
    cnt=[0]
    def nm(p): cnt[0]+=1; return p+str(cnt[0])
    def I(): return r.choice(['i','l','k.x','k.y','u[i]','u[l]','(u[k.z]&7)','j','3','0','atomic_fetch_add_explicit(at,1u,memory_order_relaxed)'] if not nojs else ['i','l','k.x','u[i]','u[l]','2'])
    def P():
        c=r.random()
        if arr and c<.25: a,s=r.choice(arr); return '%s[(%s)%%%d]'%(a,I(),s)
        if st and c<.5: return r.choice(st)+'.'+r.choice('xy')
        return r.choice(vars)
    def PE():
        c=r.random()
        if c<.5: return P()
        if c<.7: return '(%s + %s)'%(P(),I())
        if c<.75: return 'h1(%s, %s, u, %s)'%(P(),P(),I())
        if c<.78: return '&h4(%s, %s)'%(P(),I())
        if c<.82 and s1(): return 'h2(%s, %s, %s).%s'%(s1(),P(),I(),r.choice('xy'))
        return '(%s ? %s : %s)'%(C(),P(),P())
    def s1():
        t=[z for z in st if ty.get(z)=='S1']; return r.choice(t) if t else None
    def C(): return r.choice(['u[%s] == %s'%(I(),I()),'%s < k.y'%I(),'(u[%s] & 1)'%I(),'%s > 2'%I()])
    nojs=False
    def stmt(d,loop):
        nonlocal ind
        c=r.random()
        if c<.12: v=nm('p'); w('device M *%s = %s;'%(v,PE())); loc.append(v); vars.append(v)
        elif c<.32: 
            t=[x for x in vars if x not in 'ab']
            t=(r.choice(t) if t else None) if r.random()<.5 else (r.choice(st)+'.'+r.choice('xy') if st else None)
            if arr and r.random()<.3: a,s=r.choice(arr); t='%s[(%s)%%%d]'%(a,I(),s)
            if t: w('%s = %s;'%(t,PE()))
        elif c<.42 and st: x=r.choice(st); y=[z for z in st if ty[z]==ty[x]]; w('%s = %s;'%(x,r.choice(y)))
        elif c<.62: w(r.choice(['%s[%s] = val(%s);','(%s + %s)->b = float4(%s);'])%(P(),I(),I()))
        elif c<.64: w('h5(%s, %s);'%(PE(),I()))
        elif c<.66: w('w[(%s)&3] = %s; h3(w, %s, i);'%(I(),s1(),I()) if s1() else 'h3(w, %s, l);'%I())
        elif c<.68: w('%s[%s] = m[(%s)&%d]; m[(%s)&%d] = %s[%s];'%(P(),I(),I(),ms-1,I(),ms-1,P(),I()))
        elif c<.71 and loop: w('if (%s) %s;'%(C(),r.choice(['break','continue'])))
        elif c<.73 and d>1: w('if (%s) return;'%C())
        elif c<.75 and d==0: w('threadgroup_barrier(mem_flags::mem_threadgroup);')
        elif d<4:
            k=r.random(); s=(len(vars),len(st)); 
            if k<.45: w('for (uint j = %s; j < %s; j++) {'%(r.choice(['0','k.w']),r.choice(['k.x','4','32','8','u[i]']))); L=True
            elif k<.9: w('if (%s) {'%C()); L=loop
            else: w('switch (u[%s]) { case 0: %s[i] = val(1); break; case 5: { '%(I(),P())); L=False
            ind+=1
            for _ in range(r.randint(1,5)): stmt(d+1,L)
            ind-=1; del vars[s[0]:]
            if k>=.9: w('} break; default: break; }')
            elif k>=.45 and r.random()<.4:
                w('} else {'); ind+=1
                for _ in range(r.randint(1,4)): stmt(d+1,loop)
                ind-=1; del vars[s[0]:]; w('}')
            else: w('}')
    loc=[];ty={}
    tier=r.random()<.35
    w('uint j = side(i);')
    ms=r.choice([4,8,32]); w('M m[%d]; for (uint z = 0; z < %d; z++) m[z] = b[z];'%(ms,ms))
    for _ in range(r.randint(0,2)):
        v=nm('s'); t=r.choice(T); ty[v]=t
        w('%s %s = {};'%(t,v)) if r.random()<.4 else w('%s %s;'%(t,v))
        w('%s.x = %s; %s.y = %s;'%(v,PE(),v,PE())); st.append(v)
    for _ in range(r.randint(0,2)):
        v=nm('q'); s=r.choice([2,4,8,32]); w('device M *%s[%d]; for (uint j = 0; j < %d; j++) %s[j] = %s;'%(v,s,s,v,PE())); arr.append((v,s))
    if tier: w('S1 g0 = *g; '); st.append('g0'); ty['g0']='S1'
    w('S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }')
    for _ in range(r.randint(3,9)): stmt(0,False)
    out0='kernel void f%d(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], %sdevice atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {'%(q,'constant S1 *g [[buffer(4)]], ' if tier else '')
    return out0+'\n'+'\n'.join(out)+'\n}'
for q in range(n): print(kernel(q))
