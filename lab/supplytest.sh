#!/bin/zsh
# supplytest.sh STEPS... - one 12 s deep sleep each with screen and graphics at rest, and `set supply N` (Tb321fuSupply.h). Stops at the first bad one.
cd ~/unixnu-tb321fu; C=$(ls -td ws/out/run-7p-[0-9]*/console.log | head -1)
for i in {1..200}; do t=$(tail -1 $C | awk '{print int($1)}'); (( t > 135 )) && break; sleep 1; done; echo "kernel time $t"
[[ -n $MONITOR ]] && python3 remote.py set deep 128   # the always-on processor's recorder: off unless asked for, see tablet-sleep-power
for s in "$@"; do from=$(( $(wc -c < $C) + 1 )); echo "== supply $s, $(date +%T)"
  python3 remote.py set supply $s; sleep 1; ./gputest.sh sleep 5 > ws/out/supply-$s.log; r=$?; python3 remote.py wake 120; sleep 2; grep -aE "PASS|FAIL|NOT good" ws/out/supply-$s.log | cut -c1-250
  tail -c +$from $C | grep -aE "supply:|SLEEP\] rested|the memory since|gpu: rest|blockers [0-9a-f]+:|panic|ufs.*(lost|error|quarant)" | tail -24 | cut -c1-330
  (( r == 0 )) || break
done; tail -1 $C | cut -c1-90; ~/Library/Android/sdk/platform-tools/fastboot devices; echo "END $(date +%T)"
