import re,sys
name={0x50000:'MC0',0x50004:'SH0',0x50008:'SH1',0x50010:'SN0',0x50014:'SN1',0x50018:'SN2',0x5001c:'SN3',0x50020:'SN4',0x50024:'SN5',0x50028:'MM0',0x5002c:'MM1',0x50030:'CN0',0x50034:'CE0',0x50038:'IP0',0x5003c:'QUP0',0x50040:'QUP1',0x50044:'QUP2',0x50048:'QUP3',0x5004c:'CO0',0x50058:'MC4',0x5005c:'SH5',0x50060:'CN1',0x50068:'ACV',0x300d0:'xo',0x30010:'mx',0x30000:'cx',0x30080:'mmcx',0x300a0:'mxc'}
rows=[]
for l in open(sys.argv[1]):
    m=re.search(r'\s([\d.]+): rpmh_send_msg: (\S+): send-msg: tcs\(m\): (\d+) cmd\(n\): (\d+) msgid: (\S+) addr: (\S+) data: (\S+) complete: (\d)',l)
    if m: rows.append((float(m[1]),m[2],int(m[3]),int(m[4]),m[5],int(m[6],16),int(m[7],16),m[8]))
flush=[r for r in rows if r[1].startswith('apps') and r[2]>2]
t=flush[0][0] if flush else 0
for r in rows:
    if r[1].startswith('apps') and t-float(sys.argv[2])<r[0]<t+float(sys.argv[3]): print("%.6f tcs%d.%-2d %s %-7s %08x c%s"%(r[0],r[2],r[3],r[4][2:],name.get(r[5],hex(r[5])),r[6],r[7]))
