#!/bin/zsh
# ck.sh X Y [N] - click on the tablet at a place of the 1280x800 landscape picture (see.sh); the pointer uses the panel's portrait coordinates.
# FLIP=1, or a file ws/out/flip, when the tablet lies the other way round (270 degrees).
cd ~/unixnu-tb321fu; if [ -n "$FLIP" ] || [ -f ws/out/flip ]; then p=$(python3 -c "print($2/800,1-$1/1280)"); else p=$(python3 -c "print(1-$2/800,$1/1280)"); fi; python3 remote.py click ${=p} ${3:-1}
