#!/bin/zsh
# tbig.sh DIR NAME... - copy big things from this Mac's DIR into the same-named place under REMOTE on the tablet, as one tar stream.
#   REMOTE=/Applications ./tbig.sh /Applications "Zed.app"       Terminal must be in front. The end is padded: nc drops its last buffer.
cd ~/unixnu-tb321fu; src=$1; shift; port=$((9000+RANDOM%800)); R=${REMOTE:-/tmp}
./tab.sh "(nc -d -l $port | tar xf - -C '$R' 2>/tmp/tbig.err; echo tar \$? > /tmp/tbig.end) >/dev/null 2>&1 &" 4 >/dev/null || { echo "Terminal is not in front"; exit 1; }
sleep 1; t=$SECONDS; (COPYFILE_DISABLE=1 tar cf - -C "$src" "$@"; head -c 4000000 /dev/zero) | nc -w 20 ${TABLET:?the address of the tablet} $port; echo "sent in $((SECONDS-t)) s"
./tab.sh "sleep 2; cat /tmp/tbig.end /tmp/tbig.err | head -5; rm -f /tmp/tbig.end /tmp/tbig.err" 10
