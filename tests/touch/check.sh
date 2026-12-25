#!/bin/zsh
# check.sh TURN - turn the picture, open Touch Test, tap every target with simulated touches, list the errors, close it (Terminal in front)
cd ~/unixnu-tb321fu; R=$(ls -dt ws/out/run-7p-[0-9]* | head -1); N=$(grep -ac "TT " $R/console.log)
./tab.sh "osascript -l JavaScript -e '\$.NSBundle.bundleWithPath(\"/System/Library/PrivateFrameworks/MonitorPanel.framework\").load; \$.NSClassFromString(\"MPDisplayMgr\").alloc.init.displays.objectAtIndex(0).setOrientation($1)'; sleep 3; (~/Desktop/Touch\\ Test.app/Contents/MacOS/touchtest 2>&1 | grep --line-buffered -v NM-V2 | sed -l 's/^/TT /' > /dev/console &) ; sleep 3" 14 || exit 1
python3 touchtest/selfcheck.py $1; sleep 0.6; python3 remote.py key esc; sleep 1
grep -a "TT " $R/console.log | tail -n +$((N+1)) | sed 's/.*TT //' | python3 -c '
import sys,re
t=sys.stdin.read(); o=[(float(a),float(b)) for a,b in re.findall(r"off ([-+.\d]+) ([-+.\d]+)",t)]
print(sys.argv[1],"degrees:",re.findall("start .*",t),len(o),"of 28 taps arrived, largest error",max((max(abs(a),abs(b)) for a,b in o),default=None),"points")' $1
