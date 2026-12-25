#!/bin/zsh
# The video job's checks that need no hardware. Usage: tests/run.sh [name ...]   Without names: all, three at a time (about 10 s).
emulate -L zsh; setopt extended_glob
V=$HOME/unixnu-tb321fu/par/video/live; T=$V/tests; I=$V/package/video/iris; L=$V/package/video/linux-iris; O=$V/build/t
K=$HOME/unixnu-tb321fu/ws/UniXNU/kits/ArmSmmu4K; mkdir -p $O
if (( ! $# )); then
    # the longest first
    print -l vt-host selftest media streams hardware $T/iris/*_host.c(:t:r) $T/parts/tb710fu_*.cpp(:t:r) | xargs -P 3 -n 1 zsh $0 \
        && { print 'all ok'; exit 0 } || { print FAILED; exit 1 }
fi
C=(clang -std=gnu11 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=undefined -I$I/shim -I$I/include -I$L -I$K -I$I/src)
X=(clang++ -include $V/shim.h -std=gnu++20 -O1 -g -Wall -Wno-unused-function -Wno-unused-parameter -fsanitize=address,undefined -fno-sanitize-recover=undefined
   -I$I/include -I$I/kernel -I$V/package/video -I$I/shim -I$L)
step() { "$@" >> $O/$n.log 2>&1 || { print "FAIL build $n"; grep -m5 error: $O/$n.log; bad=1; return 1 } }
go() { if $O/$n "$@" > $O/$n.out 2>&1; then print "ok   $n: $(tail -1 $O/$n.out)"; else print "FAIL $n"; tail -15 $O/$n.out; bad=1; fi }
bad=0
for n in $@; do
    : > $O/$n.log
    case $n in
    media)
        step $C -c $T/iris/encoder_none.c -o $O/encoder_none.o &&
        step $X -I$T/iris/kernel-stub $I/kernel/IrisMedia.cpp $T/iris/media_host.cpp $O/encoder_none.o -o $O/$n && go;;
    vt-host)
        for s in $L/iris_vpu_buffer.c $I/src/Iris{Buffers,Hfi,Session}.c; do step $C -c $s -o $O/vt_$s:t:r.o; done
        step $X -I$T/iris/vt-stub -pthread $O/vt_{iris_vpu_buffer,IrisBuffers,IrisHfi,IrisSession}.o $I/kernel/IrisMedia.cpp \
            $I/kernel/VtHost.cpp $T/iris/vthost_host.cpp -o $O/$n && go;;
    cancel) step $X -I$T/iris -I$T/iris/vt-stub -pthread $O/vt_{iris_vpu_buffer,IrisBuffers,IrisHfi,IrisSession}.o $I/kernel/IrisMedia.cpp \
            $I/kernel/VtHost.cpp $V/vthost_cancel.cpp -o $O/$n && CANCEL=1 $O/$n 2>&1 | grep -a 'cancel\|CHECK\|ERROR\|runtime' | tail -32;;
    streams) step $X $T/parts/streams_test.cpp -o $O/$n && go;;
    hardware) step $C -I$V/package/video $V/package/video/{PadIrisClock,Sm8550AppsSmmu}.c $T/parts/hardware_test.c -o $O/$n && go;;
    selftest)
        for c in $V/clips/selftest/*.mp4; do
            [[ $O/$c:t:r.raw -nt $c ]] && continue
            [[ $c:t:r == *10 ]] && p=p010le || p=nv12
            step ffmpeg -nostdin -v error -y -i $c -fps_mode passthrough -pix_fmt $p -f rawvideo $O/$c:t:r.raw
        done
        step $X -Wno-deprecated-declarations -I$T/parts/kernel-stub -I$T/iris/vt-stub -pthread $T/parts/selftest_test.cpp -o $O/$n && go $O;;
    tb710fu_*) step $X $T/parts/$n.cpp -o $O/$n && go;;
    *_host)
        src=(); [[ $n == buffers_host ]] && src=($L/iris_vpu_buffer.c $I/src/IrisBuffers.c)
        for s in $(sed -n 's#^/\* sources: \(.*\) \*/$#\1#p' $T/iris/$n.c); do
            case $s in kit:*) src+=$K/${s#kit:};; deps/*) src+=$L/$s:t;; *) src+=$I/$s;; esac
        done
        step $C $src $T/iris/$n.c -o $O/$n && go;;
    *) print "no test $n"; bad=1;;
    esac
done
exit $bad
