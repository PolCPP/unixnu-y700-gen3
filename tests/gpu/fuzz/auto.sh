#!/bin/zsh
# auto.sh F.metal N... - for kernels the tablet gets wrong: find the first wrong statement, slice down to it, show it. Answers come from the processor.
cd ~/unixnu-tb321fu/bench/fuzz; T=(ssh -F ../../rsh/conf tab); f=$1; shift
run() { rm -f $1.ref; python3 cpu.py $1.metal >/dev/null; cp $1.cpu $1.ref; tar czf - $1.metal $1.ref | $T "cd /tmp; tar xzf -; ./fuzzrun check $1.metal $1.ref 2>/dev/null | grep 'WRONG\|PIPE\|RUN'"; }
python3 steps.py $f $* > as.metal; run as > p.out; python3 first.py | tee /tmp/auto.first | grep '^##'
a=($(grep '^##' /tmp/auto.first | awk '{print $2":"$4}')); python3 slice.py $f $a > al.metal; echo "slices of $a:"; run al
