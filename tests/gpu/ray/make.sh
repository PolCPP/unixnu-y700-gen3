#!/bin/zsh
# make.sh NATIVEMETAL OUT - builds rttest, sem, obj, draw, early, levels, motion, curves and hw into the folder OUT; the same programs run on a Mac and on the tablet.
# NATIVEMETAL: that repository at the commit in upstream.toml with patches/nativemetal applied; sem and hw take the builder and the walk from it.
set -e
[ $# = 2 ] || { sed -n 2,3p $0; exit 2; }
here=${0:A:h}; nm=${1:A}; mkdir -p $2; out=${2:A}
python3 - $here $nm/cpp/ray $out <<'P'
import sys
here, ray, out = sys.argv[1:]
text = lambda *names: ''.join(open(n).read() for n in names)
quoted = lambda s: '\n'.join('"' + l.replace('\\', '\\\\').replace('"', '\\"') + '\\n"' for l in s.split('\n'))
open(out + '/texts.h', 'w').write('static const char kFun[]=\n' + quoted(text(here + '/fun.metal')) + ';\nstatic const char kSem[]=\n' + quoted(text(here + '/sem.metal')) + ';\nstatic const char kWalk[]=\n' +
                                  quoted(text(ray + '/ray_format.metal', ray + '/ray_walk.metal')) + ';\nstatic const char kHardware[]=\n' + quoted(text(ray + '/ray_hardware.metal')) + ';\n')
P
f=(-fobjc-arc -framework Metal -framework Foundation)
clang -O2 $f $here/rttest.m -o $out/rttest
clang++ -std=c++20 -O1 -I $out -I $nm/objc/NativeAdrenoMetalV2 $f $here/sem.mm -o $out/sem
clang++ -std=c++20 -O1 -w -I $out -I $nm/objc/NativeAdrenoMetalV2 $f $here/hw.mm -o $out/hw
for n in obj draw early levels motion curves; do clang++ -std=c++20 -O1 -w $f $here/$n.mm -o $out/$n; done
ls -l $out/{rttest,sem,obj,draw,early,levels,motion,curves,hw}
