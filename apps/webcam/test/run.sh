#!/bin/zsh
# run.sh - the webcam's tests on the Mac: pictures plain and with the address and undefined-behaviour sanitizers, and the programs' life. No camera, no USB.
# The last part needs the sensors' lists from your own tablet (PRIVATE_CAMERA=folder) and is left out without them.
cd ${0:A:h}; O=$(mktemp -d); trap "rm -r $O" EXIT; W=(-Wall -Wextra -Werror); P=${PRIVATE_CAMERA:-$HOME/unixnu-tb321fu/private-camera}
( xcrun clang -O3 $W turns.c ../picture.c -o $O/turns && $O/turns ) > $O/1 2>&1 & a=$!
( xcrun clang -O1 -g $W -fsanitize=address,undefined -fno-sanitize-recover=all turns.c ../picture.c -o $O/asan && $O/asan short ) > $O/2 2>&1 & b=$!
( xcrun clang -O1 -g $W -Wno-unused-function -fobjc-arc life.m ../picture.c -framework Foundation -framework IOUSBHost -framework IOKit -o $O/life && cd $O && ./life ) > $O/3 2>&1 & c=$!
( [ -f $P/sensors.txt ] || { echo "left out, no $P/sensors.txt"; exit 0; }
  set -e; export PRIVATE_CAMERA=$P; xcrun clang -g -Wno-format -fsanitize=address,undefined -DCAMERA_C='"../camera.c"' steps.c -o $O/steps && $O/steps 1 $P/sensors.txt > $O/rear && python3 steps.py rear < $O/rear
  $O/steps 1 $P/sensors.txt 10 > /dev/null && ! $O/steps 1 $P/sensors.txt 0 dead > $O/dead && ! grep -qE "^w ac(cb|cc|e|f)" $O/dead ) > $O/4 2>&1 & d=$!
wait $d; q=$?; wait $a; x=$?; wait $b; y=$?; wait $c; z=$?
echo "== pictures"; cat $O/1; echo "== pictures, sanitizers"; cat $O/2; echo "== programs"; cat $O/3; echo "== steps against tests/camera/shot.py"; cat $O/4; echo "ends: $x $y $z $q"; exit $((x | y | z | q))
