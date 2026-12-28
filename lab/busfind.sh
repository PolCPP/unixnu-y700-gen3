#!/bin/zsh
# busfind.sh SUPPLY MASKS... - one 12 s sleep per group of buses (`remote.py set buses M`, Tb321fuSupply.h); after a freeze the tablet is started again and the next follows.
cd ~/unixnu-tb321fu; w=$1; shift
con() { ls -td ws/out/run-7p-[0-9]*/console.log | head -1; }
for m in "$@"; do
  if ~/Library/Android/sdk/platform-tools/fastboot devices | grep -q fastboot || ! python3 remote.py wake 120 2>/dev/null; then
    echo "-- starting again"; : > ws/out/start.log; (nohup ./again.sh > ws/out/again.log 2>&1 &)
    for i in {1..600}; do sleep 1; grep -q "macOS is up" ws/out/start.log && break; done; tail -1 ws/out/start.log; sleep 15; python3 remote.py wake 120
    grep -a "screen: trail: the start before" $(con) | cut -c1-140
  fi
  C=$(con); from=$(( $(wc -c < $C) + 1 )); echo "== buses $m with supply $w, $(date +%T)"
  for i in {1..200}; do t=$(tail -1 $C | awk '{print int($1)}'); (( t > 135 )) && break; sleep 1; done
  python3 remote.py set buses $m; ./supplytest.sh $w > ws/out/bus-$w-$m.log 2>&1
  grep -aE "^(PASS|FAIL) 1|chip [0-9]|the memory since" ws/out/bus-$w-$m.log | cut -c1-260
done; echo "END $(date +%T)"
