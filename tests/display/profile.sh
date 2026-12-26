#!/bin/zsh
# profile.sh NAME [X Y X2 Y2] - drags with the cable's pointer and lets macOS's own sample tool (needs the admin password file $PW) look at WindowServer
cd ~/unixnu-tb321fu; n=$1; shift; (( $# )) || set -- .547 .42 .8 .3; R=$(ls -td ws/out/run-7p-* | head -1)
python3 bench/display/pull.py $@ 10 & sleep 1.5
timeout 30 ssh -F rsh/conf tab "sudo -k -S -p '' sample WindowServer 4 1 -mayDie -file /tmp/ws-$n.txt >/dev/null 2>&1; cat /tmp/ws-$n.txt" < $PW > ws/out/samples/$n.txt; wait
sleep 1; python3 fps.py $R 1 | tail -1; wc -l ws/out/samples/$n.txt
