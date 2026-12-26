#!/bin/zsh
# stress.sh GPULEVEL LLCC [seconds [ms of rest between bursts: without cores, stays cool]] - set the clock and the system cache (- leaves one alone), then load the GPU (results compared) and the cores for that long.
cd ~/unixnu-tb321fu; L=$(ls -td ws/out/run-7p-* | head -1)/console.log; s=${3:-40} R=${4:-0}; ./t.sh sync || { echo "NO TABLET"; exit 1; }
[ "$2" = - ] || python3 remote.py set llcc $2; [ "$1" = - ] || python3 remote.py set gpu $1; sleep 1; n=$(wc -l < $L | tr -d ' ')
timeout $((s + 14)) ./t.sh "~/tools/steady $s $R 2>&1 | grep -v NM-V2 & (e=\$((\$(date +%s)+$s)); while [ \$(date +%s) -lt \$e ]; do ~/tools/mem; done | sort | uniq | tail -1); wait" || echo "NO ANSWER"
echo "gpu $1 llcc $2, ${s} s: $(tail -n "+$n" $L | grep -a hottest | tail -1 | grep -o 'hottest.*peak [0-9.]* C') $(tail -n "+$n" $L | grep -a 'metal gpu, fences' | tail -1 | grep -o 'hangs.*faults [0-9]*')"; tail -n "+$n" $L | grep -a "MHz ok\|refused" | tail -3
ping -c1 -t2 ${TABLET:?the address of the tablet} > /dev/null && echo alive || echo "GONE"
