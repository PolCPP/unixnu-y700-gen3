#!/bin/zsh
# make.sh NATIVEMETAL OUT - builds rttest, sem, obj, draw, early, levels, motion, curves, hw, both, switch, apps and lost into the folder OUT; the same programs run on a Mac and on the tablet.
# NATIVEMETAL: that repository at the commit in upstream.toml with patches/nativemetal applied; sem and hw take the builder and the walk from it.
set -e
[ $# = 2 ] || { sed -n 2,3p $0; exit 2; }
here=${0:A:h}; nm=${1:A}; mkdir -p $2; out=${2:A}
python3 - $here $nm/cpp/ray $out <<'P'
import re, sys
here, ray, out = sys.argv[1:]
text = lambda *names: ''.join(open(n).read() for n in names)
quoted = lambda s: '\n'.join('"' + l.replace('\\', '\\\\').replace('"', '\\"') + '\\n"' for l in s.split('\n'))
# the software twin of the instruction, as one macro
twin = '#define RAY_CHIP_NODE ' + ' \\\n'.join(re.sub(r'//.*', '', l) for l in text(here + '/chip_node.metal').strip().split('\n')) + '\n'
open(out + '/texts.h', 'w').write('static const char kChipNode[]=\n' + quoted(twin) + ';\n' + 'static const char kFun[]=\n' + quoted(text(here + '/fun.metal')) + ';\nstatic const char kSem[]=\n' + quoted(text(here + '/sem.metal')) + ';\nstatic const char kWalk[]=\n' +
                                  quoted(text(ray + '/ray_format.metal', ray + '/ray_walk.metal')) + ';\nstatic const char kHardware[]=\n' + quoted(text(ray + '/ray_hardware.metal')) + ';\n')
P
f=(-fobjc-arc -framework Metal -framework Foundation)
clang -O2 $f $here/rttest.m -o $out/rttest
clang++ -std=c++20 -O1 -I $out -I $nm/objc/NativeAdrenoMetalV2 $f $here/sem.mm -o $out/sem
clang++ -std=c++20 -O1 -w -I $out -I $nm/objc/NativeAdrenoMetalV2 $f $here/hw.mm -o $out/hw
clang++ -std=c++20 -O1 -w -I $nm/objc/NativeAdrenoMetalV2 $f $here/switch.mm -o $out/switch
clang++ -std=c++20 -O1 -w -I $nm/objc/NativeAdrenoMetalV2 -fobjc-arc -framework Foundation $here/apps.mm -o $out/apps
for n in obj draw early levels motion curves both lost; do clang++ -std=c++20 -O1 -w $f $here/$n.mm -o $out/$n; done
ls -l $out/{rttest,sem,obj,draw,early,levels,motion,curves,hw,both,switch,apps,lost}
