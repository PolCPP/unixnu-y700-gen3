#!/bin/zsh
# ref.sh SEED [COUNT] - new random kernels, answers from this Mac's processor, checked on the tablet
cd ~/unixnu-tb321fu/bench/fuzz; f=g$1; python3 gen.py $1 ${2:-400} > $f.metal; python3 cpu.py $f.metal | cut -c1-300 | head -5; mv $f.cpu $f.ref
tar czf - $f.metal $f.ref | ssh -F ../../rsh/conf tab "cd /tmp; tar xzf -; ./fuzzrun check $f.metal $f.ref 2>/dev/null | grep -v 'SOURCE.*warning\|NM-V2' | grep 'WRONG\|PIPE\|RUN\|SOURCE\|kernels' | cut -c1-200 | head -40"
