#!/bin/zsh
# steps.sh [STEP...] - patches 0030 to 0033 on the tablet, from harmless to risky, with the programs built from as.mm and icb.mm in bench/. T=COMMAND: another way to run a command there.
#   words     0030: a shader writes the command words, they are printed beside the CPU's. Nothing is drawn or called
#   plain, chosen, kept, tables    0031, 0033: ray tracing for this process only; structures bound, chosen, kept in local memory; intersection functions
#   nested    0033: choices of choices, in loops, a switch
#   sets      0033: structs that keep a structure beside buffers and textures (the message GravityMark ended with)
#   cpucall, first, shader, many   0030: one draw whose packets the CPU wrote; one written by a shader; all kinds of draws; 20000 draws
#   gpurange  0032: ranges in 32 commands. The first time the command processor writes a jump itself and takes it: THIS CAN HANG THE GPU
#   range50k, range200k    0032: 50000 and 200000 commands: other starts than 0, empty, across the pieces of 16384, eight in one pass, written by the GPU, beyond the end
#   try       only if gpurange was WRONG: again with NATIVE_METAL_SLOTS_TRY=8, the old way with a condition for every command
# WRONG numbers stop only from cpucall on. A GPU error or more than 60 s stop everything.
cd ~/unixnu-tb321fu/bench || exit 9; T=${T:-$HOME/unixnu-tb321fu/t.sh}
for f in icb as; do have=$($T "md5 -q ~/gt/$f 2>/dev/null" 2>/dev/null); [[ $have = *$(md5 -q $f)* ]] || COPYFILE_DISABLE=1 tar cz $f | $T 'mkdir -p ~/gt; cd ~/gt; tar xz' || exit 9; done
one() { local s=$1 name=$1${2:+-try$2} p="./icb -v $1" on="NATIVE_METAL_INDIRECT_COMMANDS=1 NATIVE_METAL_SLOTS_TRY=${2:-0}" o r
  case $s in plain|chosen|kept|tables|nested|sets) p="./as $s"; on=NATIVE_METAL_RAY_TRACING=1;; esac
  o=$($T "cd ~/gt; $on perl -e 'alarm 60; exec @ARGV' $p 2>&1; echo EXIT \$?" 2>&1); r=${o##*EXIT }; r=${r%%[^0-9]*}
  print -r -- "$o" > out-$name.txt; print -r -- "== $name: $(grep -c ' ok ' out-$name.txt) lines ok, exit $r, $(grep RESULT out-$name.txt)"; grep -E 'WRONG|PIPELINE|BUILD|RUN |err=|ICB not|no argument encoder' out-$name.txt | grep -v RESULT | head -30 | cut -c1-260
  [[ $r = 142 ]] && { echo "STOPPED: $name took more than 60 s"; exit 2; }; [[ -z $r || $r -gt 1 ]] && { echo "STOPPED: $name ended with '$r'"; exit 2; }; grep -q '^RUN ' out-$name.txt && { echo "STOPPED: GPU error in $name"; exit 2; }
  return $r; }
(( $# )) || set -- words plain chosen kept tables nested sets cpucall first shader many gpurange range50k range200k
bad=0
for s in "$@"; do case $s in
  gpurange) one $s || { one $s 8; echo "STOPPED at $s; with try8 the old way was used"; exit 1; };;
  cpucall|apart|first|shader|many|range50k|range200k) one $s || { echo "STOPPED at $s"; exit 1; };;
  *) one $s || bad=1;; esac; done; exit $bad
