// SPDX-License-Identifier: GPL-2.0-only
// arm.ko: a start that hangs comes back to the bootloader by itself: the restart mark in the power chip's memory, then the hypervisor's watchdog.
// The same steps as DeadManLib.c of our macOS port.
typedef unsigned int u32; typedef unsigned long u64;
extern void *ioremap_prot(u64 at, u64 bytes, u64 prot);
extern int _printk(const char *format, ...);
#define MAP(a, n) ((volatile unsigned char *)ioremap_prot(a, n, 0x68000000000f13ul))
static inline u32 rd(volatile unsigned char *b, u32 o) { u32 v; __asm__ volatile("ldr %w0, [%1]\n dsb sy" : "=r"(v) : "r"(b + o)); return v; }
static inline void wr(volatile unsigned char *b, u32 o, u32 v) { __asm__ volatile("dsb sy\n str %w0, [%1]\n dsb sy" :: "r"(v), "r"(b + o)); }
static u64 smc(u64 f, u64 a, u64 b) { register u64 x0 __asm__("x0") = f, x1 __asm__("x1") = a, x2 __asm__("x2") = b, x3 __asm__("x3") = 0; __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory"); return x0; }
static int done(volatile unsigned char *c) { for (u32 k = 0; k < 100000; ++k) { u32 s = rd(c, 8); if (s & 1) return s & 14 ? -1 : 0; } return -2; }
int init_module(void)
{
    volatile unsigned char *core = MAP(0x0c400000, 0x3000), *own = MAP(0x0c42d000, 0x2000), *look, *put;
    u32 i, count = rd(core, 4) & 0x7ff, apid = ~0u, before; int a, b, c = -9; u64 w = 99;
    for (i = 0; i < count; ++i) { u32 m = rd(core, 0x2000 + 4 * i); if (m && (m >> 8 & 0xfff) == 0x71 && (apid == ~0u || (rd(own, 4 * i) & 7) == 0)) apid = i; }
    if (apid != ~0u && (rd(own, 4 * apid) & 7) == 0) {
        look = MAP(0x0c440000 + 0x20 * (u64)(apid & ~127u), 0x1000) + 0x20 * (apid & 127); put = MAP(0x0c500000 + 0x1000 * (u64)apid, 0x1000);
        wr(look, 0, 1u << 27 | 0x48 << 4); a = done(look); before = rd(look, 0x18) & 255;
        if (!a) { wr(put, 0x10, (before & 1) | 4); wr(put, 0, 0x48 << 4); b = done(put); c = b; }
    }
    smc(0x86000005, 2, 0);
    if (WATCH) { smc(0x86000008, WATCH, WATCH); w = smc(0x86000005, 3, 0); }
    _printk("arm: apid %u, mark %d, watchdog %lx\n", apid, c, w);
    return -11;
}
