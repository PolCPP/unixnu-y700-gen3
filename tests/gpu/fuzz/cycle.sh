#!/bin/zsh
# cycle.sh FILE.metal [secs] - Mac results, then the tablet's; prints what differs
cd ~/unixnu-tb321fu/bench/fuzz; b=${1%.metal}; ./fuzzrun write $b.metal $b.ref | grep -v "SOURCE.*warning" | grep "SOURCE\|PIPE\|RUN" | cut -c1-200 | head -${3:-5}; tar czf f.tgz $b.metal $b.ref; cd ../..; REMOTE=/tmp ./tbig.sh bench/fuzz f.tgz | grep -v "sent\|tar 0\|done"; ./tab.sh "cd /tmp; tar xzf f.tgz; ./fuzzrun check $b.metal $b.ref 2>/dev/null > f.txt; grep -v 'SOURCE\|NM-V2' f.txt | grep 'WRONG\|PIPE\|RUN\|kernels' | cut -c1-160 | head -${4:-80}" ${2:-30}
