#!/bin/zsh
# brave.sh — a fresh test browser on the tablet (its own throwaway profile), reachable at 127.0.0.1:9333 here.
cd ~/unixnu-tb321fu; pkill -f 'rsh/conf -N -L 9333'
timeout 25 ./t.sh 'pkill -9 -f user-data-dir=/tmp/brave-test; sleep 1; rm -rf /tmp/brave-test; open -na "Brave Browser" --args --user-data-dir=/tmp/brave-test --no-first-run --no-default-browser-check --remote-debugging-port=9333 about:blank; for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do curl -s -m 1 http://127.0.0.1:9333/json >/dev/null && break; sleep 1; done'
ssh -F ~/unixnu-tb321fu/rsh/conf -N -L 9333:127.0.0.1:9333 tab > /dev/null 2>&1 &!
sleep 1
