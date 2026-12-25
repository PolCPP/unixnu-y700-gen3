#!/bin/zsh
# tsend.sh FILE REMOTE - copy a file to the tablet (Terminal in front), in pieces of 100 KB: nc drops what is left in its buffer when a bigger one ends
cd ~/unixnu-tb321fu; d=$(mktemp -d); split -b 100000 $1 $d/p.; k=($d/p.*); port=9900
./tab.sh "rm -f $2; (for i in $(seq 1 $#k | tr '\n' ' '); do nc -l \$((9900+i)) > $2.\$i 2>/dev/null & done; wait) 2>/dev/null &" 3 >/dev/null || { echo "Terminal is not in front"; exit 1; }
sleep 1; i=0; for p in $k; do i=$((i+1)); nc -w 2 ${TABLET:?the address of the tablet} $((port+i)) < $p & done; wait; rm -r $d
./tab.sh "for i in $(seq 1 $#k | tr '\n' ' '); do cat $2.\$i; rm $2.\$i; done > $2; pkill -x nc; wc -c < $2" 6 | head -1 | tr -d ' ' | { read n; [ "$n" = "$(stat -f %z $1)" ] && echo "sent $n bytes" || echo "INCOMPLETE: $n of $(stat -f %z $1)"; }
