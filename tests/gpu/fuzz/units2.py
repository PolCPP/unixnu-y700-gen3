# units2.py - one kernel per feature of gen2.py
P='#include <metal_stdlib>\nusing namespace metal;\n#pragma METAL fp math_mode(safe)\n#pragma METAL fp contract(off)\nstatic float fl(float x){return abs(x)<0.000001f?0.0f:clamp(x,-1000000.0f,1000000.0f);}\n'
S='kernel void k(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],device const short*H[[buffer(2)]],device const uchar*C[[buffer(3)]],device uchar*O8[[buffer(4)]],device ushort*O16[[buffer(5)]],device atomic_uint*A[[buffer(6)]],uint i[[thread_position_in_grid]],uint l[[thread_index_in_threadgroup]]){\n  uint i0=i,l0=l;\n'
a='float(int(X[(i*3+5)&1023]))*0.00390625f'; b='float(H[(i*5+9)&1023])*0.0625f'; c='float(int(X[(i*7+1)&1023]))*0.0625f'; d='float(int(H[(i+3)&1023]))*3.14159f'
U={}
for n,e in dict(cvt=a,cvtu='float(X[i])',mul3='float(int(X[i]))*3.0f',add='vA+vB',add2='vC+vD',sub='vA-vD',mul='vA*vB',mulsmall='vB*vD',fma='fma(vB,vD,vC)',fma2='fma(vA,vB,-vC)',fma3='fma(vD,vD,vB)',madsep='vB*vD+vC',mn='min(vA,vB)',mx='max(vA,vD)',fl_='floor(vB)',ce='ceil(vD)',ri='rint(vB)',tr='trunc(vD)',ab='abs(vD)',cl='clamp(vA,-1000000.0f,1000000.0f)',flA='fl(vA*vB)',flz='fl(vB*0.00000001f)',cmp='(vA<vB?vA:vD)',sel='select(vA,vB,vD>=vB)',hf='float(half(clamp(vD,-2000.0f,2000.0f)))',hf2='float(half(clamp(vB*0.3f,-2000.0f,2000.0f)))',half5='(vB*vD)*0.5f',neg='vA-(-0.3f)',ab2='abs(vB)-abs(vD)',flmul='floor(vB*vD*0.001f)').items(): U[n]=('',f'  float vA={a},vB={b},vC={c},vD={d};O[i]=as_type<uint>({e}+0.0f);')
for t in ['char','uchar','short','ushort','int','uint','float','char2','short2','int4','uchar4']:
    bs=t.rstrip('24'); w=int(t[len(bs):] or 1)
    for m in (8,64,256):
        f=lambda q:(q*7919+13)%251-(125 if bs in('char','short','int') else 0)
        T=','.join(str(f(q)) if w==1 else f'{t}({",".join(str(f(q*w+z)) for z in range(w))})' for q in range(m)); sw=['']if w==1 else ['.'+x for x in 'xyzw'[:w]]
        U[f'table_{t}_{m}']=(f'static constant {t} t[{m}]={{{T}}};\n','  uint z=0;'+''.join(f'z=z*31u+uint(int(t[(X[i]+{q}u)&{m-1}]{s}));' for q,s in enumerate(sw))+'O[i]=z;')
A='ulong(X[i])'; 
for n,e in dict(uladd='ulong(X[i])+ulong(X[(i+1)&1023])',ulmul='ulong(X[i])*ulong(X[(i+1)&1023])',lmul='long(int(X[i]))*long(int(X[(i+1)&1023]))',ulsub='ulong(X[i])-ulong(X[(i+1)&1023])',lsh='ulong(X[i])*ulong(long(H[i])+long(int(X[(i+3)&1023])))',lx='(ulong(X[i])^ulong(long(H[i])))',land='(ulong(X[i])*ulong(X[(i+1)&1023]))&ulong(long(H[i]))').items():
    for s in (0,7,16,31,32,33,48):
        U[f'{n}_{s}']=('',f'  O[i]=uint(({e})>>{s});')
        if n=='uladd': U[f'short_{s}']=('',f'  O[i]=uint(int(short((ulong(X[i])*ulong(long(H[i])))>>{s})));')
G='threadgroup atomic_uint*TA[[threadgroup(0)]],threadgroup Rec*TR[[threadgroup(1)]],'
for t in ('short','uchar','ushort','int'):
    for u in ('uchar','short','int'):
        for v in ('char2','ushort2','int2'):
            U[f'rec_{t}_{u}_{v}']=(f'struct Rec {{ {t} a; {u} b; float c; {v} d; }};\n','''  if(l0<3)atomic_store_explicit(TA+l0,0u,memory_order_relaxed);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  if(X[i]&1){uint n=atomic_fetch_add_explicit(TA,1u,memory_order_relaxed);TR[n].a=%s(H[i]);TR[n].b=X[i]>>5;TR[n].c=float(X[i]&1023);TR[n].d.x=C[i];TR[n].d.y=C[i+77];}
  threadgroup_barrier(mem_flags::mem_threadgroup);
  uint tn=atomic_load_explicit(TA,memory_order_relaxed),ts=0;for(uint q=0;q<tn;q++){Rec e=TR[q];ts+=uint(int(e.a))*3u+uint(int(e.b))*7u+uint(int(e.c))*11u+uint(int(e.d.x))*13u+uint(int(e.d.y));}
  O[i]=ts;'''%t)
K=[];N=[]
for n,(p,bd) in U.items(): K.append(P+p+(S.replace('uint i[[',G+'uint i[[',1) if n.startswith('rec') else S)+bd+'\n}\n'); N.append(n)
open('u2.metal','w').write('//----\n'.join(K)); open('u2.names','w').write('\n'.join(N))
