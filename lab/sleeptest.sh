#!/bin/zsh
# sleeptest.sh [CYCLES] [SECONDS] - put the tablet to sleep with its power button, let the test timer wake it, and check it each time.
# Terminal must be in front on the tablet. Ends with the test timer off.
cd ~/unixnu-tb321fu; R=$(ls -dt ws/out/run-7p-[0-9]*/ | head -1)console.log; bad=0
python3 remote.py wake ${2:-15}
for c in {1..${1:-4}}; do
  n=$(( $(grep -ac '' $R) + 1 )); python3 remote.py button power
  for i in {1..$(( ${2:-15} + 45 ))}; do sleep 1; tail -n +$n $R | grep -aqE "woke by|panic" && break; done
  sleep 6; w=$(tail -n +$n $R | grep -a "woke by" | tail -1 | sed 's/.*woke by//' | cut -c1-110)
  t=$(./tab.sh "date +%s" 6 | grep -E "^[0-9]+$" | head -1); d=$(( ${t:-0} - $(date +%s) ))
  for i in {1..35}; do ping -c1 -t1 ${TABLET:?the address of the tablet} >/dev/null 2>&1 && break; done && p="Wi-Fi ok" || p="NO WI-FI"
  s=$(tail -n +$n $R | grep -acE "screen on"); f=$(tail -n +$n $R | grep -acE "panic|hangs [1-9]|faults [1-9]")
  [[ -n "$w" && $d -ge -5 && $d -le 5 && $p = "Wi-Fi ok" && $s -gt 0 && $f = 0 ]] && r=PASS || { r=FAIL; bad=1; }
  echo "$r cycle $c: $w | clock off by $d s | $p | screen on $s | faults $f"
done
python3 remote.py wake 0; exit $bad
