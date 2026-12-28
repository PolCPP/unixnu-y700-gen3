# the daily version: nothing set from the cable but the end of the test sleep
cd ~/unixnu-tb321fu; con() { ls -td ws/out/run-7p-[0-9]*/console.log | head -1; }
P="deep sleep |woke by|rested: proc|mic hw init rc|scan kept|kept scan|join finished|firmware awake|will 0x9->0x0|did 0xf->0x9|over a sleep|panic|did NOT come back|PM response took [0-9]+ ms .[0-9]+, powerd|gpu: rest|gpu: metal fault|last notice"
C=$(con)
for i in {1..200}; do t=$(tail -3 $C | awk '{print int($1)}' | sort -n | tail -1); (( t > 150 )) && break; sleep 1; done
for S in "$@"; do n=$(( $(grep -ac '' $C) + 1 )); python3 remote.py stay 40 >/dev/null; python3 remote.py wake $S; sleep 1; python3 remote.py button power
  for i in {1..$((S + 420))}; do sleep 1; tail -n +$n $C | grep -aqE "woke by|panic" && break; done; sleep 40
  echo "== $S s, $(date +%T)"; tail -n +$n $C | grep -aE "$P|the memory since" | cut -c1-230; done
grep -aE "deep sleep (set|NOT)|refused" $C | head; cp $C /tmp/more.log; python3 remote.py wake 120; echo "end $(date +%T)"
