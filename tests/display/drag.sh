#!/bin/zsh
# drag.sh W H PIXELW [seconds] - the scripted window drag in one display mode; what the driver counted meanwhile
cd ~/unixnu-tb321fu; L=$(ls -td ws/out/run-7p-* | head -1)/console.log; s=${4:-22}
./t.sh "~/tools/mode $1 $2 $3 | tail -1; sleep 2; SECS=$s osascript -l JavaScript /tmp/d.js" 2>&1 | tail -2; echo "== $1 x $2 pixels $3"; python3 fps.py $(dirname $L) 1 | tail -1
