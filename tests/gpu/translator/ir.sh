#!/bin/zsh
# ir.sh FILE.metal [-l] - Apple's compiler, then our translator: prints the final NIR and instructions; -l also the LLVM text
A=~/unixnu-tb321fu/airtest; t=$(mktemp -d); $A/cg $1 $t/x.mtlb "--driver-mode=metal -x metal -std=metal3.2" 2>&1 | tail -1; python3 $A/strip.py $t/x.mtlb
[ "$2" = -l ] && { mkdir $t/b; python3 -I $A/cut.py $t/x.mtlb $t/b >/dev/null; for f in $t/b/*.bc; do /opt/homebrew/opt/llvm@22/bin/llvm-dis $f -o - | sed -n '/^define/,/^}/p'; done; }
$A/airtest -d $t/x.mtlb | grep -v "^$" | cut -c1-170; rm -r $t
