#!/bin/zsh
# finger.sh X Y X2 Y2 [rounds] - drags what is at X,Y back and forth with one finger over the cable (no screen capture) and shows the driver's count
cd ~/unixnu-tb321fu; R=$(ls -td ws/out/run-7p-* | head -1)
for i in {1..${5:-8}}; do python3 remote.py swipe 1 $1 $2 $3 $4 1.1; python3 remote.py swipe 1 $3 $4 $1 $2 1.1; done > /dev/null
sleep 1; python3 fps.py $R 1 | tail -1
