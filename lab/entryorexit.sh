#!/bin/zsh
# entryorexit.sh SUPPLY MASK SECONDS... - Neon's test: the freezing sleep with other lengths. The restart moves with the length: stuck on the way out; it does not: on the way in.
cd ~/unixnu-tb321fu; w=$1 m=$2; shift 2
for s in "$@"; do FRESH=1 LENGTH=$s ./alarmtest.sh $w 9:$m > ws/out/length-$s.log 2>&1; grep -a "woke by" ws/out/length-$s.log | cut -c1-120; echo "length $s: done $(date +%T)"; done
# the last one's record comes with the next start
: > ws/out/start.log; (nohup ./again.sh > ws/out/again.log 2>&1 &); for i in {1..600}; do sleep 1; grep -q "macOS is up" ws/out/start.log && break; done; sleep 5
python3 - "$@" <<'P'
import glob,re,os,sys
logs=sorted((f for f in glob.glob('ws/out/run-7p-[0-9]*/console.log')),key=os.path.getmtime)[-len(sys.argv):]
for before,after,s in zip(logs,logs[1:],sys.argv[1:]):
    t=open(after,'rb').read().decode('latin1')
    a=re.search(r'the alarm as found.*for (\d+)',t); c=re.search(r"power chip's clock:.*?(\d+) s \(0\), (\d+) s after",t)
    print(f'asked for {s} s: restart {int(c[1])-int(c[2])-(int(a[1])-int(s)-2)} s after the sleep began' if a and c else f'{s}: no record')
P
