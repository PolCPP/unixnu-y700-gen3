#!/bin/zsh
# deeptest.sh DEPTH [CYCLES] [SECONDS] - sleeps of the given depth (remote.py set deep: 0 wait only, 1 core off, 2 cluster off, 3 the chip's shared
# parts may go too, 8 more: OS-initiated mode), ended by the test
# timer. Up to 20 s the watchdog stays on and restarts a tablet that does not wake. Works behind the lock screen: checks over ssh, types nothing.
cd ~/unixnu-tb321fu; q=none; R=$(ls -dt ws/out/run-7p-[0-9]*/ | head -1)console.log; bad=0; S=${3:-15}
r() { perl -e 'alarm 4; exec @ARGV' ./t.sh "$1" 2>/dev/null; }
r 'pkill caffeinate'; python3 remote.py set deep $1; python3 remote.py wake $S; sleep 1; tail -n 40 $R | grep -a "tb321fu deep" | tail -1
for c in {1..${2:-1}}; do
  n=$(( $(grep -ac '' $R) + 1 )); b=$SECONDS
  # macOS ignores the button on the PIN screen (until Tb321fuButtons.cpp's own sleep): wait for the PIN
  [[ -n $LOCKED_OK ]] || for i in {1..600}; do grep -a "_onDeviceLockStateChanged" $R | grep -av "before|" | tail -1 | grep -aq " LOCKED" || break; (( i == 1 )) && echo "waiting for the PIN"; sleep 1; done
  # nobody touches the screen for ten seconds, then the button; again when the sleep does not begin
  for i in {1..90}; do t=$(tail -n 400 $R | grep -a "touch: stroke" | tail -1); sleep 1; (( i % 10 )) || { [[ $t = $q ]] && break; q=$t; }; done
  for k in 1 2 3; do python3 remote.py button power; for i in {1..12}; do sleep 1; tail -n +$n $R | grep -aq "going to sleep" && break 2; done; echo "press $k did not start a sleep"; done
  for i in {1..$((S + 120))}; do sleep 1; tail -n +$n $R | grep -aqE "woke by|panic" && break; done
  sleep 7; new() { tail -n +$n $R; }
  w=$(new | grep -a "woke by" | tail -1 | sed 's/.*woke by//' | cut -c1-90); d=$(new | grep -a "SLEEP. deep" | tail -1 | sed 's/.*SLEEP. //')
  # over the cable alone: the next Wi-Fi report (every 10 s) must have an address
  p="NO WI-FI"; for i in {1..25}; do new | sed '1,/woke by/d' | grep -aqE "en0 address [1-9]" && { p="Wi-Fi ok"; break; }; sleep 1; done
  off=0; t=$(r 'date +%s' | grep -E '^[0-9]+$') && off=$((t - $(date +%s))) || t=   # only with a network between the two
  s=$(new | grep -acE "screen on"); f=$(new | grep -acE "panic|hangs [1-9]|faults [1-9]")
  [[ -n $w && $off -ge -5 && $off -le 5 && $p = "Wi-Fi ok" && $s -gt 0 && $f = 0 ]] && v=PASS || { v=FAIL; bad=1; }
  new | grep -aE "SLEEP. (rested|blockers|sound)" | sed 's/.*SLEEP. //'
  echo "$v $c: $w | $d | clock ${t:+off $off s}${t:-not checked} | $p | screen on $s | faults $f"
  [[ $v = PASS ]] || break
done
python3 remote.py wake 0; python3 remote.py set deep 0; exit $bad
