#!/bin/zsh
# steps.sh [STEP...] - corrected patches 0026 and 0030 and the new 0031 on the tablet, from harmless to risky, with the programs built from as.mm, icb.mm and small.mm in bench/. T=COMMAND: another way to run a command there.
#   bfloat    0026: calculations; the division was wrong
#   words     0030: a shader writes the command words, they are printed beside the CPU's. Nothing is drawn or called
#   plain, chosen, kept, tables    0031: ray tracing for this process only; structures bound, chosen, kept in local memory; intersection functions
#   cpucall   0030: ONE draw whose packets the CPU wrote. The first time the command processor calls packets in such a buffer: this can hang the GPU
#   apart     0030: a shader writes them, its command buffer is finished and waited for, then they are called
#   first     0030: written and called in one command buffer (this was WRONG)
#   try       only if cpucall, apart or first was WRONG: the three again with NATIVE_METAL_SLOTS_TRY = 1 (flush and wait), 2 (a draw without instances before), 4 (visibility override)
#   shader, many, gpurange    0030: all kinds of draws; 20000 draws; range from a buffer (riskiest, last)
# WRONG numbers do not stop the steps up to "first": together they tell which half is at fault. A GPU error, more than 60 s, or WRONG from "shader" on stop everything.
cd ~/unixnu-tb321fu/bench || exit 9; T=${T:-$HOME/unixnu-tb321fu/t.sh}
for f in icb as small; do have=$($T "md5 -q ~/gt/$f 2>/dev/null" 2>/dev/null); [[ $have = *$(md5 -q $f)* ]] || COPYFILE_DISABLE=1 tar cz $f | $T 'mkdir -p ~/gt; cd ~/gt; tar xz' || exit 9; done
one() { local s=$1 name=$1${2:+-try$2} p="./icb $1" on="NATIVE_METAL_INDIRECT_COMMANDS=1 NATIVE_METAL_SLOTS_TRY=${2:-0}" o r
  case $s in bfloat) p="./small -v bfloat"; on=A=1;; plain|chosen|kept|tables) p="./as $s"; on=NATIVE_METAL_RAY_TRACING=1;; esac
  o=$($T "cd ~/gt; $on perl -e 'alarm 60; exec @ARGV' $p 2>&1; echo EXIT \$?" 2>&1); r=${o##*EXIT }; r=${r%%[^0-9]*}
  print -r -- "$o" > out-$name.txt; print -r -- "== $name: $(grep -c ' ok ' out-$name.txt) fine, exit $r, $(grep RESULT out-$name.txt)"; grep -E 'WRONG|PIPELINE|BUILD|RUN |err=|ICB not|no argument encoder|handle by|  command' out-$name.txt | grep -v RESULT | head -30 | cut -c1-260
  [[ $r = 142 ]] && { echo "STOPPED: $name took more than 60 s"; exit 2; }; [[ -z $r || $r -gt 1 ]] && { echo "STOPPED: $name ended with '$r'"; exit 2; }; grep -q '^RUN ' out-$name.txt && { echo "STOPPED: GPU error in $name"; exit 2; }
  return $r; }
(( $# )) || set -- bfloat words plain chosen kept tables cpucall apart first try shader many gpurange
calls=0; bad=0
for s in "$@"; do case $s in
  cpucall|apart|first) one $s || { calls=1; bad=1; };;
  try) if (( calls )); then for v in 1 2 4; do for t in cpucall apart first; do one $t $v; done; done; echo "STOPPED: calls were WRONG; the lines above tell which variant helps"; exit 1; fi;;
  shader|many|gpurange) one $s || { echo "STOPPED at $s"; exit 1; };;
  *) one $s || bad=1;; esac; done; exit $bad
