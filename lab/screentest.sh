#!/bin/zsh
# screentest.sh look | now | STEPS... - the screen's electronics (ws/device/package/power/Tb321fuScreen.cpp), in the version that runs now.
# look: every display register into the record. now: panel and feed off and on again, awake, three seconds. Numbers: one 12 s sleep each (deep 115), stops at the first bad one.
cd ~/unixnu-tb321fu; C=$(ls -td ws/out/run-7p-[0-9]*/console.log | head -1)
show() { tail -c +$1 $C | grep -a "tb321fu screen: " | grep -avE "reading|screen: [a-z0-9]+\+" | tail -${2:-40} | cut -c1-260; }
for s in "$@"; do from=$(( $(wc -c < $C) + 1 )); echo "== $s, $(date +%T)"
  case $s in
    look) python3 remote.py set screen 255; sleep 12; show $from 6 ;;
    now) python3 remote.py set screen 129; sleep 6; show $from; tail -c +$from $C | grep -a "tb321fu screen: awake" | grep -q "level 0" || { echo "NOT good"; exit 1; } ;;
    *) python3 remote.py set screen $s; sleep 1; LOCKED_OK=1 ./deeptest.sh ${DEEP:-115} 1 ${LENGTH:-12}; r=$?; show $from; tail -c +$from $C | grep -aE "rested|rail " | tail -5 | cut -c1-330
       (( r == 0 )) && tail -c +$from $C | grep -aq "tb321fu screen: at rest" && tail -c +$from $C | grep -a "tb321fu screen: awake" | grep -q "level 0" || { echo "NOT good"; exit 1; } ;;
  esac
done
