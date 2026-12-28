# presses the power button again SECONDS after the first press, while the tablet falls asleep
cd ~/unixnu-tb321fu; C=$(ls -td ws/out/run-7p-[0-9]*/console.log | head -1); python3 remote.py stay 40 >/dev/null; python3 remote.py wake 12 >/dev/null
for S in "$@"; do n=$(( $(grep -ac '' $C) + 1 )); python3 remote.py button power >/dev/null; sleep $S; python3 remote.py button power >/dev/null; sleep 45
echo "== again after $S s, $(date +%T)"; tail -n +$n $C | grep -aE "CapabilityChange: (did|will)|woke by|did NOT|gpu: rest, back in|gpu: rest, down|mic hw init|join finished|firmware awake|panic|backlight|power button" | cut -c1-150; tail -n +$n $C | tail -1 | cut -c1-60
a=$(grep -ac "metal gpu, fences" $C); ./t.sh 'ioreg -rc IOHIDSystem -d1 | grep -o "HIDIdleTime\" = [0-9]*"; pmset -g log | tail -4 | cut -c1-140' < /dev/null; done
python3 bench/display/cost.py .4 .275 .6 .35 | sed 's/latch.*//'
