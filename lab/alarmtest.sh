#!/bin/zsh
# [ORDER=N] alarmtest.sh SUPPLY ALARM:MASK[:KEEP]... - busfind.sh with `remote.py set alarm N` (Tb321fuSleep.cpp) set before each sleep.
cd ~/unixnu-tb321fu; w=$1; shift
con() { ls -td ws/out/run-7p-[0-9]*/console.log | head -1; }
for x in "$@"; do p=(${(s.:.)x}); a=$p[1] m=$p[2] k=${p[3]:-0}
  if [[ -n $FRESH ]] || ~/Library/Android/sdk/platform-tools/fastboot devices | grep -q fastboot || ! python3 remote.py wake 120 2>/dev/null; then
    FRESH=; echo "-- starting again"; : > ws/out/start.log; (nohup ./again.sh > ws/out/again.log 2>&1 &)
    for i in {1..600}; do sleep 1; grep -q "macOS is up" ws/out/start.log && break; done; tail -1 ws/out/start.log; sleep 15; python3 remote.py wake 120
    grep -aE "trail: (the start|the roads|went|chip|main|memory)|the alarm as found|power chip.s clock" $(con) | cut -c1-160
  fi
  C=$(con); from=$(( $(wc -c < $C) + 1 )); echo "== alarm $a, buses $m, kept $k, supply $w, $(date +%T)"
  for i in {1..200}; do t=$(tail -3 $C | awk '{print int($1)}' | sort -n | tail -1); (( t > 135 )) && break; sleep 1; done
  python3 remote.py set alarm $a; python3 remote.py set buses $m; python3 remote.py set keep $k; python3 remote.py set order ${ORDER:-0}; sleep 1; tail -c +$from $C | grep -aq "tb321fu alarm: $a from the cable, answer 0" || { echo 'the tablet did not take the alarm switch'; exit 1; }; ./supplytest.sh $w > ws/out/alarm-$w-$a-$m-$k.log 2>&1
  grep -aE "^(PASS|FAIL) 1|chip [0-9]|the memory since" ws/out/alarm-$w-$a-$m-$k.log | cut -c1-260
  tail -c +$from $C | grep -aE "power chip's alarm|woke by|outer timer|tb321fu alarm|SLEEP. marker|requests:" | cut -c1-260
done; echo "END $(date +%T)"
