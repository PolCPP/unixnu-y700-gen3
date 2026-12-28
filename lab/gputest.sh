#!/bin/zsh
# gputest.sh now S | sleep N - the graphics off and on again (gpu/Gpu.cpp, "off for a sleep"). now: awake, S seconds (at most 20), and who asks for the memory before and meanwhile.
# sleep: one 12 s deep sleep with screen step N and the graphics at rest.
cd ~/unixnu-tb321fu; C=$(ls -td ws/out/run-7p-[0-9]*/console.log | head -1); from=$(( $(wc -c < $C) + 1 ))
new() { tail -c +$from $C | grep -a "$1" | cut -c1-330; }
case $1 in
  now) python3 remote.py set deep 132; sleep 1; python3 remote.py set gpurest $((128 + $2)); sleep 2; python3 remote.py set deep 132; sleep 1; python3 remote.py set deep 133; sleep $(( $2 + 1 ))
       new "gpu: rest\|gpurest\|who \|adaptive"; new "gpu: rest, back" | grep -q "answer 0" || { echo "NOT good"; exit 1; } ;;
  sleep) python3 remote.py set gpurest 1; sleep 1; ./screentest.sh $2; r=$?; new "gpu: rest\|night: memory\|requests:"; (( r == 0 )) && new "gpu: rest, back" | grep -q "answer 0" || { echo "NOT good"; exit 1; } ;;
esac
sleep 1; new "metal fault\|panic\|did NOT"; echo "PASS $*"
