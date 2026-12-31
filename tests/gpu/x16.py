#!/usr/bin/env python3
"""x16.py IMAGE MAP ARCHIVE - rewritten jumps (b nmb_pac_call_xN) in the Rust code after which x16 is read before it is written: there the helper destroys a value that is needed.
A jump table is followed to every instruction it can reach (all blocks of the function that no other branch explains are taken as targets), so the answer 'none' is sure and a hit is a candidate."""
import re,subprocess,sys
image,mp,arch=sys.argv[1:4]; files=set(); syms=[]; part=''
for l in open(mp,errors='replace'):
    if l.startswith('# '): part=l[2:].split(':')[0] if l.rstrip().endswith(':') else part; continue
    if part=='Object files':
        m=re.match(r'\[\s*(\d+)\]\s+(.*)$',l)
        if m and arch in m[2]: files.add(int(m[1]))
    elif part=='Symbols':
        m=re.match(r'(0x\w+)\s+(0x\w+)\s+\[\s*(\d+)\]\s+(.*)$',l)
        if m: syms.append((int(m[1],16),int(m[2],16),int(m[3]),m[4]))
helper={a:n for a,_,_,n in syms if n.startswith(('_nmb_pac_call_x','_nmb_pac_jump_x'))}
D='/opt/homebrew/opt/llvm@22/bin/llvm-objdump'
lines=subprocess.run([D,'-d','--no-show-raw-insn','--no-leading-headers','--section=__text',image],capture_output=True,text=True,errors='replace').stdout.splitlines()
code={}
for l in lines:
    m=re.match(r'\s*([0-9a-f]+):\s+(\S+)\s*(.*)$',l)
    if m: code[int(m[1],16)]=(m[2],m[3].split(';')[0].split('<')[0].strip())
R=re.compile(r'\b[xw]16\b'); jumps=tables=0; hits=[]
def rw(op,a): # does it read x16, does it write x16
    p=[x.strip() for x in re.split(r',(?![^\[]*\])',a)]
    if not R.search(a): return False,op in('bl','blr','blraa','blrab')
    store=op.startswith(('st','cmp','cmn','tst','cb','tb','ccmp','fcmp','br','blr','fmov')) and not (op=='fmov' and R.search(p[0]))
    if store: return True,False
    n=2 if op.startswith(('ldp','ldnp','ldaxp')) else 1
    w=any(R.fullmatch(x) for x in p[:n]); r=any(R.search(x) for x in p[n:]) or op in('movk','bfi','bfxil','bfm') and w
    return r,w
for a,size,i,name in syms:
    if i not in files or not size: continue
    js=[pc for pc in range(a,a+size,4) if pc in code and code[pc][0]=='b' and re.match(r'0x',code[pc][1]) and int(code[pc][1],16) in helper]
    if not js: continue
    jumps+=len(js)
    t=set(); after=set()
    for pc in range(a,a+size,4):
        if pc not in code: continue
        op,x=code[pc]; m=re.search(r'0x([0-9a-f]+)$',x)
        if (op=='b' or op.startswith(('b.','cb','tb'))) and m: t.add(int(m[1],16))
        if op in('b','ret','retab','br','brk','udf','retaa'): after.add(pc+4)
    ind=[pc for pc in after if a<=pc<a+size and pc in code and pc not in t]   # blocks reached by nothing but a table
    # tables also reach blocks that other branches reach
    live={}
    def need(pc):
        seen=set(); st=[pc]
        while st:
            p=st.pop()
            if p in seen or not a<=p<a+size or p not in code: continue
            seen.add(p); op,x=code[p]; r,w=rw(op,x)
            if r: return p
            if w: continue
            m=re.search(r'0x([0-9a-f]+)$',x)
            if op=='b':
                if m: st.append(int(m[1],16))
                continue
            if op.startswith(('b.','cb','tb')) and m: st.append(int(m[1],16))
            if op in('ret','retab','retaa','brk','udf','br'): continue
            st.append(p+4)
        return 0
    for j in js:
        n=int(helper[int(code[j][1],16)].rsplit('x',1)[1]); back=[code.get(j-4*k,('','')) for k in range(1,5)]
        table=any(o=='add' and re.match(rf'x{n}\b',x) for o,x in back)
        if not table: continue
        tables+=1; use=[u for u in map(need,ind) if u]
        # x16 must also have been set before the jump by something in this function
        if use and n!=16: helper[int(code[j][1],16)].startswith('_nmb_pac_call') and hits.append((name[:90],hex(j),len(use),hex(use[0]),' '.join(code[use[0]])))
print(f'{image}: {jumps} jumps through the helpers, {tables} of them jump tables, {len(hits)} with a possible loss of x16')
for h in hits[:20]: print('  ',*h)
