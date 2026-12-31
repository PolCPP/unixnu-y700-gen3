#!/bin/zsh -f
# SPDX-License-Identifier: MIT
# run-tablet.sh PART - the test apps beside this file, on the tablet, as the user (no sudo). Each part takes less than a minute, except heavy.
#   answers   who gets ray tracing: list empty, one app on it, both, the variable against the list, off again
#   trace     traces and compares, in the ordinary and in the sandboxed app, and tries what the driver does not have
#   mps       Apple's Metal Performance Shaders in an app that has ray tracing
#   heavy     one frame of 16.8 million rays at a time, three frames. Run tests/gpu/longjob check beside it to see how long others wait
# It adds and removes only its own two apps on the user's list, and leaves it without them.
cd ${0:A:h}; bad=0 n=0; unset NATIVE_METAL_RAY_TRACING NATIVE_METAL_RAY_HARDWARE
C=RayCheck.app/Contents/MacOS/RayCheck B=RayBox.app/Contents/MacOS/RayBox O=RayOther.app/Contents/MacOS/RayOther
ck() { local want=$1 what=$2 out code; shift 2; out=$("$@" 2>/dev/null); code=$?; (( n++ )); if (( code == want )); then print "ok  $what: ${out##*$'\n'}"; else print "BAD $what: exit $code instead of $want: ${out##*$'\n'}"; (( bad++ )); print -r -- $out | tail -8; fi }
choose() { ./raytracing $1 $2 || (( bad++ )) }
clean() { ./raytracing off org.unixnu.raycheck > /dev/null; ./raytracing off org.unixnu.raybox > /dev/null }
trap clean EXIT; no=3 yes=0; clean
case $1 in
answers) print "list: $(./raytracing list | tr '\n' ' ')"
    ck $no "not chosen" $C --ask; ck $no "not chosen, sandboxed" $B --ask; ck $no "not chosen, helper" $C --helper
    choose on $PWD/RayCheck.app; ck $yes "chosen" $C --ask; ck $yes "its helper" $C --helper; ck $no "another app, not chosen" $O --ask; ck $no "sandboxed, not chosen" $B --ask
    ck $no "chosen, but the variable says 0" env NATIVE_METAL_RAY_TRACING=0 $C --ask; ck $yes "not chosen, but the variable says 1" env NATIVE_METAL_RAY_TRACING=1 $O --ask
    choose on org.unixnu.raybox; ck $yes "sandboxed, chosen" $B --ask; ck $yes "helper of the sandboxed app" $B --helper
    choose off org.unixnu.raycheck; ck $no "no longer chosen" $C --ask; ck $no "its helper" $C --helper; ck $yes "sandboxed, still chosen" $B --ask
    choose off org.unixnu.raybox; ck $no "sandboxed, no longer chosen" $B --ask ;;
trace) choose on org.unixnu.raycheck; choose on org.unixnu.raybox; for a in $C $B; do $a; code=$?; (( n++, code )) && (( bad++ )); done ;;
mps) choose on org.unixnu.raycheck; ck $yes "MPS" $C --mps ;;
heavy) choose on org.unixnu.raycheck; $C --heavy 3 || (( bad++ )); (( n++ )) ;;
*) print "run-tablet.sh answers | trace | mps | heavy"; exit 2 ;;
esac
print "PART $1: $n checks, $bad wrong"; exit $(( bad != 0 ))
