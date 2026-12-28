// SPDX-License-Identifier: GPL-2.0-only
// roads.ko: under this tablet's Linux (the recovery) the same try as tb_roads_try in our macOS kernel: the system network's three roads lose their only
// asker for MS milliseconds while one processor stays awake with its interrupts masked, then get it back. Addresses come from the build (KASLR).
typedef unsigned int u32; typedef unsigned long u64;
extern int _printk(const char *format, ...);
extern void *ioremap_prot(u64 at, u64 bytes, u64 prot);
static volatile unsigned char *RSC, *GCC;
#define RSC_PAGE 0x17a20000ul
static inline u32 rd(u32 o) { u32 v; __asm__ volatile("ldr %w0, [%1]\n dsb sy" : "=r"(v) : "r"(RSC + o)); return v; }
static inline void wr(u32 o, u32 v) { __asm__ volatile("dsb sy\n str %w0, [%1]\n dsb sy" :: "r"(v), "r"(RSC + o)); }
static inline u64 now(void) { u64 v; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(v)); return v; }
static void delay(u64 us) { u64 hz, t = now(); __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz)); while (now() - t < us * (hz / 1000) / 1000) ; }
#include "layout.h"
static int ask(const u32 *address, const u32 *value, u32 n)
{
    u32 t = TCS + STRIDE * SLOT, i, k;
    if (!(rd(t + STATUS) & 1)) return -1;
    wr(t + CONTROL, 0); wr(t + CMD_ENABLE, 0);
    for (i = 0; i < n; ++i) { wr(t + CMD_MSGID + CSTRIDE * i, 0x10108); wr(t + CMD_ADDR + CSTRIDE * i, address[i]); wr(t + CMD_DATA + CSTRIDE * i, value[i]); }
    wr(IRQ_CLEAR, 1u << SLOT); wr(t + CMD_WAIT, 1u << (n - 1)); wr(t + CMD_ENABLE, (1u << n) - 1);
    wr(t + CONTROL, 1u << 16); wr(t + CONTROL, 1u << 16 | 1u << 24);
    for (k = 0; k < 2000; ++k) { delay(10); if (rd(t + STATUS) & 1) { wr(IRQ_CLEAR, 1u << SLOT); wr(t + CONTROL, 0); wr(t + CMD_ENABLE, 0); return (int)k; } }
    return -2;
}
#define G GCC
static inline u32 gr(u32 o) { u32 v; __asm__ volatile("ldr %w0, [%1]\n dsb sy" : "=r"(v) : "r"(G + o)); return v; }
static inline void gw(u32 o, u32 v) { __asm__ volatile("dsb sy\n str %w0, [%1]\n dsb sy" :: "r"(v), "r"(G + o)); }
static u32 runs(u32 clock)      // tenths of MHz, like tb_measured in our macOS kernel
{
    static const u32 ticks[2] = {0x400, 0x1000}; u32 raw[2], n, k;
    gw(0x24, (gr(0x24) & ~0x3ffu) | clock); gw(0, (gr(0) & ~0xfu) | 1); gw(4, gr(4) | 1); gw(8, gr(8) | 1); delay(10);
    for (n = 0; n < 2; ++n) {
        gw(0x48, 1u << 21); delay(2); gw(0x48, ticks[n]); gw(0x48, ticks[n] | 1u << 20);
        for (k = 0; k < 4000 && !(gr(0x4c) >> 25 & 1); ++k) delay(10);
        gw(0x48, ticks[n]); raw[n] = gr(0x4c) & 0x1ffffff;
    }
    gw(8, gr(8) & ~1u); gw(4, gr(4) & ~1u);
    return raw[0] == raw[1] ? 0 : (u32)((u64)raw[1] * 96 / ticks[1]);
}
int init_module(void)
{
    static const u32 three[3] = {0x50018, 0x5001c, 0x50010}, ahead[3] = {0x20004001, 0x20004001, 0x60004001}, off[3] = {0, 0, 0x40000000};
    u64 flags; int a, b, c; u32 k, s, r[9];
    RSC = ioremap_prot(RSC_PAGE, 0x10000, 0x68000000000f13ul); GCC = ioremap_prot(0x162000, 0x1000, 0x68000000000f13ul);
    _printk("roads: rsc %08x, slot status %x\n", rd(0), rd(TCS + STRIDE * SLOT + STATUS));
    if (MS < 0) {
        for (s = 0; s < 8; ++s) for (k = 0; k < 16; ++k) {
            u32 t = TCS + STRIDE * s;
            if (rd(t + CMD_ADDR + CSTRIDE * k)) _printk("roads: slot %u.%u %05x = %08x msg %x en %x ctl %x wait %x irq %x\n", s, k, rd(t + CMD_ADDR + CSTRIDE * k), rd(t + CMD_DATA + CSTRIDE * k), rd(t + CMD_MSGID + CSTRIDE * k), rd(t + CMD_ENABLE), rd(t + CONTROL), rd(t + CMD_WAIT), rd(0));
        }
        return -11;
    }
    __asm__ volatile("mrs %0, daif\n msr daifset, #3" : "=r"(flags));
#ifdef PRE
    { static const u32 pre[] = {PRE}; u32 none[16], n = sizeof pre / 4; for (k = 0; k < n; ++k) none[k] = 0x40000000; (void)ask(pre, none, n); delay(20000); }
#endif
    r[0] = runs(0xb); r[1] = runs(0x16); r[2] = runs(0x103);
    a = ask(three, off, 3);
    r[3] = runs(0xb); r[4] = runs(0x16); r[5] = runs(0x103);
    for (k = 0; k < MS; ++k) delay(1000);
    b = ask(three, ahead, 3);
    r[6] = runs(0xb); r[7] = runs(0x16); r[8] = runs(0x103);
    c = (int)(rd(TCS + STRIDE * SLOT + STATUS));
    __asm__ volatile("msr daif, %0" :: "r"(flags));
    _printk("roads: off answered after %d, %d ms, on answered after %d, status %x (ten microseconds each; -1 busy, -2 never)\n", a, MS, b, c);
#ifndef HOLD
#define HOLD 0
#endif
    // Told by the time until the restart: off busy 4 s, off never answered 8, on busy 16, on never answered 32
    k = a == -1 ? 4 : a == -2 ? 8 : 0; k += b == -1 ? 16 : b == -2 ? 32 : 0; for (s = 0; s < k; ++s) delay(1000000);
    _printk("roads: tenths of MHz, system / settings / memory: before %u %u %u, off %u %u %u, after %u %u %u\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8]);
    return -11;
}
void cleanup_module(void) {}
