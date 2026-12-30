#!/bin/sh
# The power button and system sleep: Tb321fuButtons.cpp and Tb321fuSleep.cpp as they are, on a pretended tablet. A few seconds.
#   tests/wakepress/run.sh [DIRECTORY]     DIRECTORY: other versions of the two files and Tb321fuPower.h, to see where those fail
cd "$(dirname "$0")" || exit 1
HERE=$PWD; FROM=${1:-$HERE/../../package/power}; OUT=$(mktemp -d /tmp/wakepress.XXXXXX) || exit 1
trap 'rm -rf "$OUT"' EXIT
cp "$HERE"/../../package/power/Tb321fu*.h "$FROM"/Tb321fu*.h "$FROM/Tb321fuSleep.cpp" "$FROM/Tb321fuButtons.cpp" "$OUT" || exit 1
cp fake/Tb321fuChipSleep.h "$OUT"
# The processor's counter is the pretended one, and the buttons' registers are objects that answer.
sed -i.was -E 's/__asm__ volatile\("isb\\n\\tmrs %0, cntvct_el0\\n\\tmrs %1, cntfrq_el0" : "=r"\(([a-z]+)\), "=r"\(([a-z]+)\)\)/simCounter(\1, \2)/; s/__asm__ volatile\("mrs %0, cntfrq_el0" : "=r"\(hz\)\)/hz = 1000000/' "$OUT"/*.cpp
sed -i.was -E 's/volatile uint32_t \*/Reg */g' "$OUT/Tb321fuButtons.cpp"
F="-std=c++20 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-deprecated-volatile -fsanitize=address,undefined -fno-sanitize-recover=undefined -I $OUT -I fake"
for f in Sleep Buttons; do c++ $F -include fake/kernel.h -Dprintf=simlog -c "$OUT/Tb321fu$f.cpp" -o "$OUT/$f.o" & P="$P $!"; done
c++ $F -c tablet.cpp -o "$OUT/tablet.o" & P="$P $!"
for p in $P; do wait "$p" || exit 1; done
c++ $F "$OUT"/*.o -o "$OUT/test" || exit 1
bad=0; P=
for s in $("$OUT/test"); do "$OUT/test" "$s" > "$OUT/$s.txt" 2>&1 & P="$P $!"; done
for p in $P; do wait "$p" || bad=$((bad + 1)); done
cat "$OUT"/*.txt
[ $bad = 0 ] && echo "ALL RIGHT" || echo "$bad SCENES WRONG"
exit $((bad != 0))
