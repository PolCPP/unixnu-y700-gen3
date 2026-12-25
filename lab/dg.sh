#!/bin/zsh
# dg.sh X Y X2 Y2 - drag on the tablet between two places of the 1280x800 landscape picture
cd ~/unixnu-tb321fu; python3 remote.py drag $(python3 -c "print(1-$2/800,$1/1280,1-$4/800,$3/1280)")
