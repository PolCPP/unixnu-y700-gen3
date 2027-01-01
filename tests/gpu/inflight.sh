#!/bin/zsh
# inflight.sh [STEP...] - patches 0097 and 0100 on the tablet: more jobs at once than can be on their way, by one program and by several, with the program built from
# inflight.mm in bench/. No window; about 2 minutes. T=COMMAND: another way to run a command there.
# Nothing breaks, but the GPU is busy for about 1 s at a time (2 s in "two"): the tablet's picture stands still meanwhile.
#   new      nothing switched off: all 8 right                    cut      the same with every job alone (NATIVE_METAL_WATCH=3): all 8 right
#   two      two of them at once, and beside them a program with a small job every 16 ms, as the window server has: all three right
#   old      NATIVE_METAL_WAIT_FOR_ROOM=0: WRONG is expected      oldcut   the same with every job alone      oldtwo   the three programs: WRONG is expected
# "handed over before the slow ones had ended": under 180 the ring may not have been full. The line "waited for room" says whether it was;
# if it is missing in new, cut or two, try again with a calm tablet, or SLOWS=8.
cd ~/unixnu-tb321fu/bench || exit 9; T=${T:-$HOME/unixnu-tb321fu/t.sh}; COPYFILE_DISABLE=1 tar cz inflight | $T 'mkdir -p ~/gt/inflight; cd ~/gt/inflight; tar xz' || exit 9; bad=0
(( $# )) || set -- new cut two old oldcut oldtwo
for s in "$@"; do e="NATIVE_METAL_WATCH=$([[ $s = *cut ]] && echo 3 || echo 1)"; [[ $s = old* ]] && e+=' NATIVE_METAL_WAIT_FOR_ROOM=0'; [[ -n $SLOWS ]] && e+=" SLOWS=$SLOWS"; o=out-inflight-$s.txt
  case $s in new|cut|old|oldcut) c="env $e ./inflight 2>&1; echo EXIT \$?";; two|oldtwo) c="(env $e ./inflight > a.txt 2>&1; echo EXIT \$? >> a.txt) & (env $e ./inflight > b.txt 2>&1; echo EXIT \$? >> b.txt) & env $e FEW=15 ./inflight few > c.txt 2>&1; echo EXIT \$? >> c.txt; wait; for f in a b c; do echo \"-- program \$f\"; cat \$f.txt; done";; *) echo "no step $s"; exit 9;; esac
  $T "cd ~/gt/inflight; $c" > $o 2>&1; want=$([[ $s = *two ]] && echo 3 || echo 1); right=$(grep -ac '^EXIT 0' $o)
  echo "== $s: $right of $want programs right$([[ $s = old* ]] && echo '; WRONG is expected here')"; grep -aE ' WRONG |now and then|handed over|^load' $o | grep -av '^\[NM' | cut -c1-190
  grep -a 'ring was full' $o | awk '{for(i=1;i<=NF;i++)if($i=="waited"&&$(i+1)+0>m)m=$(i+1)+0;n++} END {if(n)printf "    waited for room %d times or more, longest %.1f ms\n",n,m}'; printf '    refused by the kernel: %d\n' $(grep -ac 'submit_ibs failed' $o)
  [[ $s != old* && $right != $want ]] && bad=1; done
echo "ALL: $([[ $bad = 0 ]] && echo right || echo 'NOT RIGHT')"; exit $bad
