# diff.py MAC.txt TABLET.txt - the functions whose results are clearly worse on the tablet
import re,sys
def rd(p):
    d={}
    for l in open(p):
        n=l[:32].strip(); m=re.search(r'([\d.]+) % differ, up to ([\d.e+-]+) \(([\d.e+-]+) of',l)
        if m: d[n]=(float(m[1]),float(m[3]),float(m[2]),float(re.search(r'(\d+) ms',l)[1]))
        elif 'SHAPE' in l or l[33:38]=='ERROR': d[n]=l[33:].strip()
    return d
a,b=map(rd,sys.argv[1:3]); k=0
for n in a:
    x,y=a[n],b.get(n)
    if y is None: print('missing',n); continue
    if isinstance(x,str) or isinstance(y,str):
        if x!=y: print(f'{n:30} mac {x[:80] if isinstance(x,str) else x} tablet {y[:80] if isinstance(y,str) else y}'); 
        continue
    if y[1]>x[1]*3+2e-6 or y[0]>x[0]+2: k+=1; print(f'{n:30} mac {x[0]:6.2f} % up to {x[2]:<10.4g} tablet {y[0]:6.2f} % up to {y[2]:.4g}')
print(k,'worse of',len(a))
