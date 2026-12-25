import sys
for f in sys.argv[1:]:
    d=open(f,'rb').read(); i=d.index(b'MTLB'); open(f,'wb').write(d[i:]) if i else None
