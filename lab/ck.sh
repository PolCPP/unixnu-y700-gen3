#!/bin/zsh
# ck.sh X Y [N] - click on the tablet at a place of the 1280x800 landscape picture (see.sh); the pointer uses the panel's portrait coordinates
cd ~/unixnu-tb321fu; python3 remote.py click $(python3 -c "print(1-$2/800,$1/1280)") ${3:-1}
