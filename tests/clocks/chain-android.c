// SPDX-License-Identifier: BSD-2-Clause-Patent
// The delay test of clockbench for Android, without a C library, as bench/speed/android/n.c does it. Reads and writes no file.
//   /opt/homebrew/opt/llvm@22/bin/clang --target=aarch64-linux-gnu -O2 -ffreestanding -fno-builtin -fPIE -nostdlib -fuse-ld=lld -static-pie chain-android.c -o chain-android
static long sc(long n, long a, long b, long c, long d, long e, long f)
{
    register long x8 __asm__("x8") = n, x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c, x3 __asm__("x3") = d, x4 __asm__("x4") = e, x5 __asm__("x5") = f;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
    return x0;
}
static double now(void) { long t[2]; sc(113, 1, (long)t, 0, 0, 0, 0); return (double)t[0] + (double)t[1] / 1e9; }
static void *chain_get(unsigned long n) { return (void *)sc(222, 0, (long)n, 3, 0x22, -1, 0); }
static void chain_put(void *p, unsigned long n) { sc(215, (long)p, (long)n, 0, 0, 0, 0); }
#include "chain.h"
static void put(const char *s) { long n = 0; while (s[n]) n++; sc(64, 1, (long)s, n, 0, 0, 0); }
static void line(const char *name, double v)
{
    char b[24];
    int i = 23;
    unsigned long x = (unsigned long)(v * 10 + 0.5);
    b[i] = 0, b[--i] = (char)('0' + x % 10), b[--i] = '.', x /= 10;
    do b[--i] = (char)('0' + x % 10); while (x /= 10);
    put(name), put(b + i), put(" ns\n");
}
__attribute__((used)) static void go(void)
{
    line("in the caches (64 KB)  ", chain(64 << 10, 1));
    line("shared cache (4 MB)    ", chain(4 << 20, 1));
    line("memory near by (128 MB)", chain(128ul << 20, 1));
    line("memory far away        ", chain(128ul << 20, 0));
    sc(94, 0, 0, 0, 0, 0, 0);
}
__attribute__((naked, used)) void _start(void) { __asm__("mov x0, sp\n\tand sp, x0, #-16\n\tb go"); }
