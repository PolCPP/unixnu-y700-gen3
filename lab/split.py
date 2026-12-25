"""Offline only: second split. userdata ends at 80 GB, the blocks between it and "unixnu" become "unixnu_ext" (macOS's Data grows into it). Writes files on this Mac, never the tablet.
Based on the layout maths of CharlesGool/tb321fu-android-armada-dualboot tools/gpt_split.py."""
import struct,sys,uuid,zlib,importlib.util
from pathlib import Path
D=Path(__file__).parent; BS=4096; FIRST=23144448   # userdata keeps 19531352 blocks, 80.0 GB
spec=importlib.util.spec_from_file_location('g',D.parent/'recovery-src/CharlesGool_tb321fu-android-armada-dualboot/tools/gpt_split.py'); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
P=(D/'old_primary.bin').read_bytes(); B=(D/'old_backup.bin').read_bytes()
def check(p,b):
    assert len(p)==6*BS and len(b)==5*BS,(len(p),len(b)); h=g.parse_header(p,BS); hb=g.parse_header(b,4*BS)
    assert h['sig']==hb['sig']==b'EFI PART' and g.header_crc_ok(p,BS) and g.header_crc_ok(b,4*BS)
    e=p[2*BS:2*BS+h['n']*128]; assert zlib.crc32(e)==h['ecrc']==hb['ecrc'] and b[:len(e)]==e
    assert (h['cur'],h['alt'],h['elba'])==(1,hb['cur'],2) and (hb['alt'],hb['elba'])==(1,hb['cur']-4) and (h['first'],h['last'])==(hb['first'],hb['last'])
    l=sorted(g.list_entries(e,h['n'],128),key=lambda x:x[2])
    for a,c in zip(l,l[1:]): assert a[3]<c[2],(a,c)
    assert l[0][2]>=h['first'] and l[-1][3]<=h['last']; return h,e,l
h,e,l=check(P,B); ud=[x for x in l if x[1]=='userdata']; assert len(ud)==1 and l[-2]==ud[0] and l[-1][1:]==('unixnu',34670336,60884986) and ud[0][3]==34670335 and 'unixnu_ext' not in [x[1] for x in l]
i,_,f,last=ud[0]; first=FIRST; assert f<first<last
E=bytearray(e); E[i*128+40:i*128+48]=struct.pack('<Q',first-1)
k=min(set(range(h['n']))-{x[0] for x in l}); old=D/'new_primary.bin'
E[k*128:(k+1)*128]=g.make_entry(g.LINUX_TYPE,first,last,'unixnu_ext'); E=bytes(E)
def hdr(cur,alt,elba):
    d=bytearray(P[BS:BS+92]); struct.pack_into('<QQ',d,24,cur,alt); struct.pack_into('<Q',d,72,elba); struct.pack_into('<I',d,88,zlib.crc32(E)); struct.pack_into('<I',d,16,0); struct.pack_into('<I',d,16,zlib.crc32(bytes(d))); return bytes(d).ljust(BS,b'\0')
blk=E.ljust(4*BS,b'\0'); np=P[:BS]+hdr(1,h['alt'],2)+blk; nb=blk+hdr(h['alt'],1,h['alt']-4)
h2,e2,l2=check(np,nb)
same=[j for j in range(h['n']) if e[j*128:j*128+128]!=e2[j*128:j*128+128]]; assert same==sorted([i,k]),same
a,b2=e[i*128:i*128+128],e2[i*128:i*128+128]; assert a[:40]==b2[:40] and a[48:]==b2[48:]
(D/'new_primary.bin').write_bytes(np); (D/'new_backup.bin').write_bytes(nb)
print('backup table block',h['alt']-4,'| entries changed: userdata end, new slot',k+1)
for n,L in(('BEFORE',l),('AFTER',l2)):
    print(n)
    for x in L: print(f'  {x[0]+1:3} {x[1]:16} {x[2]:>9}..{x[3]:<9} {(x[3]-x[2]+1)*BS/2**30:9.3f} GiB')
