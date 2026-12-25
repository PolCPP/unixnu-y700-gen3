import sys,re
d=open(sys.argv[1],'rb').read();n=0;i=0
for m in re.finditer(rb'\xde\xc0\x17\x0b',d):
    off=int.from_bytes(d[m.start()+8:m.start()+12],'little');sz=int.from_bytes(d[m.start()+12:m.start()+16],'little')
    open(f'{sys.argv[2]}/{n}.bc','wb').write(d[m.start()+off:m.start()+off+sz]);n+=1
print(n,'modules')
