#!/bin/zsh
# redo.sh - restart the tablet into the newest stage-7p image and open Terminal there. Run in the background (about 3 minutes).
cd ~/unixnu-tb321fu; ./tab.sh 'sync; sync; echo synced' 8 || ./openterm.sh; ./tab.sh 'sync; sync; echo synced' 8
pkill -f "start-macos.sh"; pkill -f "console.py.*run-"; sleep 1; rm -f ws/out/start.log; nohup ./start-macos.sh > ws/out/start.log 2>&1 &
for i in {1..300}; do grep -q "macOS is up" ~/unixnu-tb321fu/ws/out/start.log 2>/dev/null && break; sleep 1; done; tail -1 ~/unixnu-tb321fu/ws/out/start.log; sleep 10; cd ~/unixnu-tb321fu; ./openterm.sh; echo "REDO DONE"
