# offs.py KERNEL FUNCTION... - the memory offsets each kernel function uses (reads the kernel image only).
import struct, subprocess, sys
k=sys.argv[1]; d=open(k,'rb').read(); s=[]
for l in subprocess.run(['/opt/homebrew/opt/llvm@22/bin/llvm-nm','-n',k],capture_output=True,text=True).stdout.splitlines():
    p=l.split()
    if len(p)==3 and p[0].startswith('ffff'): s.append((int(p[0],16),p[2]))
seg=[]; o=32
for _ in range(struct.unpack_from('<I',d,16)[0]):
    c,z=struct.unpack_from('<II',d,o)
    if c==0x19: seg.append(struct.unpack_from('<QQQQ',d,o+24))
    o+=z
for f in sys.argv[2:]:
    i=[n for n,(a,x) in enumerate(s) if x==f]
    if not i: print(f,'absent'); continue
    a=s[i[0]][0]; e=next(b for b,_ in s[i[0]:] if b>a); v,_,fo,_=next(g for g in seg if g[0]<=a<g[0]+g[3])
    c={}
    for w in struct.unpack_from(f'<{(e-a)//4}I',d,fo+a-v):
        x=None
        if w>>22 in (0x3e5,0x3e4): x=(w>>10&0xfff)*8
        elif w>>22 in (0x2e5,0x2e4): x=(w>>10&0xfff)*4
        elif w>>22==0x244 and (w>>5&31)!=31: x=w>>10&0xfff
        if x and 0x380<=x<0x700: c[x]=1
    print(f, ' '.join(f'{x:x}' for x in sorted(c)))
