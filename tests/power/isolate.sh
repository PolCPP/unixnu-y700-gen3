#!/bin/zsh
# isolate.sh GPULEVEL ROUNDS LLCC... - the freezing step (read1) with each cache setting in turn; stops at the first that freezes the tablet. Log: ws/out/isolate.log
cd ~/unixnu-tb321fu; g=$1; n=$2; shift 2
for i in {1..60}; do grep -aq "usual settings: " $(ls -t ws/out/run-7p-*/console.log | head -1) && break; sleep 2; done
for c in $@; do echo "$(date +%T) gpu $g llcc $c"; r=$(./bench/power/freeze.sh $g $c $n ${=NAMESET:-read1} 2>&1 | tr '\n' ' '); echo "   $r"; case $r in *GONE*|*"no answer"*) echo "   FROZE with llcc $c"; break;; esac; done | tee -a ws/out/isolate.log
