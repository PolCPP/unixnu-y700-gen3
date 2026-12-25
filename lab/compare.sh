#!/bin/zsh
# compare.sh [SETTINGS ...] - the show-desktop slide under each setting, e.g. "none" "early" "early fast"; about 11 s each.
cd ~/unixnu-tb321fu; X=${SPOT:-0.1 0.85}; (( $# )) || set -- none early fast "early fast"
for s in "$@"; do
  for n in early fast; do python3 remote.py set $n $([[ " $s " == *" $n "* ]] && echo 1 || echo 0) >/dev/null; done; sleep 0.5
  for i in 1 2 3 4 5 6; do python3 remote.py click ${=X} >/dev/null; sleep 1.1; done
  python3 remote.py set frames 1 >/dev/null; sleep 1.5; echo "== $s"; python3 frames.py
done
