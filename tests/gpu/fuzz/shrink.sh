#!/bin/zsh
# shrink.sh F.metal N NAME [rounds] - make kernel N smaller while the tablet still disagrees with the processor; result NAME.metal
cd ~/unixnu-tb321fu/bench/fuzz; n=$3; python3 ../../airtest/pickk.py $1 $2 > $n.metal; i=0
for r in {1..${4:-6}}; do python3 red2.py $n.metal 0 $n-v.metal; rm -f $n-v.ref; python3 cpu.py -q $n-v.metal > /dev/null; cp $n-v.cpu $n-v.ref
  b=$(tar czf - $n-v.metal $n-v.ref | ssh -F ../../rsh/conf tab "cd /tmp; tar xzf -; ./fuzzrun check $n-v.metal $n-v.ref 2>/dev/null | grep WRONG" | python3 -c "
import sys; K=open('$n-v.metal').read().split('//----\n'); C=open('$n-v.cpu','rb').read(); S=len(C)//len(K); w=[int(l.split()[0]) for l in sys.stdin]; w=[k for k in w if any(C[k*S:k*S+S])]; print(min(w,key=lambda k:len(K[k])) if w else '')")
  [ -z "$b" ] && break; python3 ../../airtest/pickk.py $n-v.metal $b > $n.t; mv $n.t $n.metal; echo "$n round $r: $(wc -c < $n.metal)"; done; rm -f $n-v.*
