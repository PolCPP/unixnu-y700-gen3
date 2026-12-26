#!/bin/zsh
# take.sh front|rear|macro NAME [register=value ...] - picture as $CAMOUT/NAME.png; the raw one is removed from the tablet
cd ~/unixnu-tb321fu; S=${CAMOUT:?a folder for the pictures}
timeout 40 python3 -u bench/camera/shot.py $1 /tmp/raw0 ${@:3} > ws/out/shot.log 2>&1; grep -v "  >" ws/out/shot.log
g=($(grep "^size" ws/out/shot.log)); [ -n "$g" ] || exit 1
./t.sh 'cat /tmp/raw0; rm /tmp/raw0' > $S/$2.raw; ws/out/tools/raw2bmp $S/$2.raw $S/$2.bmp $g[2] $g[3] $g[4] $g[5] 64; sips -s format png -Z 1000 $S/$2.bmp --out $S/$2.png > /dev/null; rm $S/$2.bmp
