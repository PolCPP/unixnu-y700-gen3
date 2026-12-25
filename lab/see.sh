#!/bin/zsh
# see.sh NAME [ACTION ...] - the tablet's screen over Screen Sharing (vnc.py), half size; TABLET sets the address
S=${PICTURES:-$HOME/unixnu-tb321fu/pictures}; F=${ACCOUNT_FILES:?a folder with the files name and password of the tablet account}; n=$1; shift
for t in 1 2 3 4; do  # the tablet needs a few seconds between connections; one that stays black is replaced, without repeating the actions
  r=$(python3 ~/unixnu-tb321fu/vnc.py ${TABLET:?the address of the tablet} ~/unixnu-tb321fu/ws/out/viewer-name $F/password $S/$n.png "$@" 2>$S/see.err) && { [[ $r == *BLACK && $t -lt 4 ]] && { set --; sleep 3; continue; }; echo $r; sips -Z ${Z:-1280} $S/$n.png >/dev/null; exit 0; }
  grep -qE "closed|reset|refused" $S/see.err || break; sleep 3
done; tail -1 $S/see.err; exit 1
