#!/bin/zsh
# mk.sh MS [more flags] - builds roads.ko for the recovery as it runs now (addresses from its vmallocinfo)
cd ${0:h}; B=/opt/homebrew/opt/llvm@22/bin; V=$(awk '/phys=0x0000000017a20000/{print substr($1,1,18); exit}' ~/unixnu-tb321fu/ws/out/ref/vmalloc.txt); [ -n "$V" ] || { echo "no address"; exit 1; }
G=$(awk '/phys=0x0000000000100000/{print substr($1,1,18); exit}' ~/unixnu-tb321fu/ws/out/ref/vmalloc.txt)
F=(--target=aarch64-linux-gnu -O2 -ffreestanding -fno-pic -mcmodel=small -ffixed-x18 -mgeneral-regs-only -fno-stack-protector -fno-asynchronous-unwind-tables -fsanitize=kcfi -mbranch-protection=pac-ret+bti -fno-common)
$B/clang $F -DRSC_VA=${V}ul -DGCC_VA=${G}ul -DMS=$1 ${@:2} -Wall -c roads.c -o r1.o && $B/clang --target=aarch64-linux-gnu -c glue.S -o r2.o && ld.lld -r r1.o r2.o -o roads.ko && ls -l roads.ko
