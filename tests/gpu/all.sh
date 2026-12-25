#!/bin/zsh
# all.sh [NAME...] - copy the graphics tests to the tablet and run them; one line for each that is fine, all its output for one that is not.
cd ~/unixnu-tb321fu/bench; T=(halftest ptrtest acctest feattest heaptest orbtest "mtfuncs check mtfuncs.ref" "morefuncs check morefuncs.ref" "edgefuncs check edgefuncs.ref" "samptest check samptest.ref" "mpstest check mpstest.ref" pyrtest arraytest bigbuf "readtest check readtest.ref" surftest surfback memtest)
if [ $# -gt 0 ]; then A=($T); T=(); for t in $A; do for a in $@; do [ ${t%% *} = $a ] && T+=($t); done; done; fi; have=$(../t.sh 'cd ~/gt 2>/dev/null && md5 -r *' 2>/dev/null); send=()
for f in ${(u)=T}; do [ -f $f ] && [[ $have != *"$(md5 -q $f) $f"* ]] && send+=($f); done
(( $#send )) && COPYFILE_DISABLE=1 tar cz $send | ../t.sh 'mkdir -p ~/gt; cd ~/gt; tar xz'
s='cd ~/gt; '; for t in $T; do s+="o=\$(./$t 2>/dev/null); r=\$?; l=\$(echo \"\$o\" | tail -1); if [ \$r = 0 ]; then echo \"ok    $t: \$l\"; else echo \"WRONG $t (\$r)\"; echo \"\$o\" | tail -14; fi; "; done; ../t.sh "$s"
