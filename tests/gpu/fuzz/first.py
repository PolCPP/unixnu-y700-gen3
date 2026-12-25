idx=open('n.idx').read().split('\n'); seen={}
for l in open('p.out'):
    p=l.split()
    if len(p)>2 and p[1] in('WRONG','PIPE'): k,_,i,t=idx[int(p[0])].split(' ',3); seen.setdefault(k,(i,l.strip(),t))
for k,(i,l,t) in seen.items(): print('##',k,'step',i,l.split(' ',1)[1]); print('   ',t[:900])
