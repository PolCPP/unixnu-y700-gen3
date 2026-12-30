#!/bin/zsh
# run.sh - the webcam's tests on the Mac: pictures plain and with the address and undefined-behaviour sanitizers, the programs' life, the lens, the way into a sleep. No camera, no USB.
# The part with the sensors' lists needs those of your own tablet (PRIVATE_CAMERA=folder) and is left out without them.
cd ${0:A:h}; O=$(mktemp -d); trap "rm -r $O" EXIT; W=(-Wall -Wextra -Werror); P=${PRIVATE_CAMERA:-$HOME/unixnu-tb321fu/private-camera}
( xcrun clang -O3 $W turns.c ../picture.c -o $O/turns && $O/turns ) > $O/1 2>&1 & a=$!
( xcrun clang -O1 -g $W -fsanitize=address,undefined -fno-sanitize-recover=all turns.c ../picture.c -o $O/asan && $O/asan short ) > $O/2 2>&1 & b=$!
( xcrun clang -O1 -g $W -Wno-unused-function -fobjc-arc life.m ../picture.c ../focus.c -framework Foundation -framework IOUSBHost -framework IOKit -o $O/life && cd $O && ./life ) > $O/3 2>&1 & c=$!
( [ -f $P/sensors.txt ] || { echo "left out, no $P/sensors.txt"; exit 0; }
  set -e; export PRIVATE_CAMERA=$P; xcrun clang -g -Wno-format -fsanitize=address,undefined -DCAMERA_C='"../camera.c"' steps.c -o $O/steps && FOCUS=off $O/steps 1 $P/sensors.txt > $O/rear && python3 steps.py rear < $O/rear
  FOCUS=off $O/steps 1 $P/sensors.txt 10 > /dev/null && ! FOCUS=off $O/steps 1 $P/sensors.txt 0 dead > $O/dead && ! grep -qE "^w ac(cb|cc|e|f)" $O/dead ) > $O/4 2>&1 & d=$!
( xcrun clang -O1 -g $W -Wno-format -fsanitize=address,undefined -fno-sanitize-recover=all state.c -o $O/state && cd $O && ./state 2> /dev/null ) > $O/7 2>&1 & k=$!
( xcrun clang -O1 -g $W -Wno-format -fsanitize=address,undefined -fno-sanitize-recover=all motor.c -o $O/motor && cd $O && ./motor 2> /dev/null ) > $O/5 2>&1 & f=$!
( set -e; D=../../../package/camera; S=(-O1 -g -Wall -Wextra -Wno-format -Wno-format-nonliteral -Wno-unused-function -Wno-unused-variable -fsanitize=address,undefined -fno-sanitize-recover=all)
  python3 driver.py > $O/driver.cpp; xcrun clang++ -std=c++17 $S -I $D -c $O/driver.cpp -o $O/driver.o; xcrun clang $S -Werror -c off.c -o $O/off.o; xcrun clang++ -fsanitize=address,undefined $O/off.o $O/driver.o -o $O/off
  for i in 0 1 2 3; do mkdir $O/q$i; ( cd $O/q$i && ../off $i 4 > ../8$i 2> /dev/null ) & l+=($!); done; e=0; for one in $l; do wait $one || e=1; done; exit $e ) > $O/8 2>&1 & n=$!
xcrun clang -O2 $W lens.c ../focus.c -o $O/lens && xcrun clang -O1 -g $W -fsanitize=address,undefined -fno-sanitize-recover=all lens.c ../focus.c -o $O/lens-asan; g=($?)
for S in $P/sweep-<1-2>.txt(N); do $O/lens 0 1 $S > $O/6p${S:t:r} 2>&1 & h+=($!); done
for part in 1 2 4 8; do $O/lens $part 1 > $O/6$part 2>&1 & h+=($!); done; $O/lens-asan 1 2 > $O/6s 2>&1 & h+=($!)
for one in $h; do wait $one || g=1; done
wait $n; o=$?; wait $f; m=$?; wait $k; j=$?; wait $d; q=$?; wait $a; x=$?; wait $b; y=$?; wait $c; z=$?
echo "== pictures"; cat $O/1; echo "== pictures, sanitizers"; cat $O/2; echo "== programs"; cat $O/3; echo "== steps against tests/camera/shot.py"; cat $O/4; echo "== lens motor on the bus"; cat $O/5; echo "== a camera block left in any state"; cat $O/7; echo "== webcam program, driver and camera block together: sleeps and killed programs"; cat $O/8 $O/8?; echo "== finding the sharpest place; the last with sanitizers"; cat $O/61 $O/62 $O/64 $O/68 $O/6p*(N) $O/6s
echo "ends: $x $y $z $q $m $g $j $o"; exit $((x | y | z | q | m | g | j | o))
