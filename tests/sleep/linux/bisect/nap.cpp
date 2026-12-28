// SPDX-License-Identifier: GPL-2.0-only
// nap.ko: the whole deep sleep of our macOS kernel (display off, buses and memory given back, PSCI call), made under this tablet's bare Linux. The wake does not
// return to Linux: a few instructions restart to the bootloader, so the time until fastboot tells the end. More seconds: +5 the memory rested, +10 the display did not
// go off, +15 the call came back with an error; a freeze ends by arm60.ko's watchdog.
// KEEP bits as in `set keep`: 1 MC0, 2 SH0, 4 CN0, 8 SN0, 16 ACV, 32 all groups that go ahead. HOW: 0 CPU_SUSPEND 4100c344, 1 SYSTEM_SUSPEND. DARK: the display's level (0 leaves it on). NAP: seconds.
#include <stdint.h>
typedef uint32_t u32; typedef uint64_t u64; typedef volatile unsigned char *At;
extern "C" { int _printk(const char *format, ...); void *ioremap_prot(u64 at, u64 bytes, u64 prot); extern char nap_wake[], nap_end[]; }
#ifndef KEEP
#define KEEP 0
#endif
#ifndef HOW
#define HOW 0
#endif
#ifndef DARK
#define DARK 3
#endif
#ifndef NAP
#define NAP 5
#endif
static inline u32 ld(At b, u32 o) { u32 v; __asm__ volatile("ldr %w0, [%1]\n dsb sy" : "=r"(v) : "r"(b + o)); return v; }
static inline void st(At b, u32 o, u32 v) { __asm__ volatile("dsb sy\n str %w0, [%1]\n dsb sy" :: "r"(v), "r"(b + o)); }
static inline u64 now() { u64 v; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(v)); return v; }
static inline u64 hz() { u64 v; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v; }
static void delay(u64 us) { const u64 t = now(), n = us * (hz() / 1000) / 1000; while (now() - t < n) ; }
static At map(u64 at, u64 n) { return (At)ioremap_prot(at, n, 0x68000000000f13ul); }
static At gScreen, gGcc, gRsc, gStats;
static u32 rd(u32 at) { return ld(gScreen, at); }
static volatile unsigned char *gCached;                      // the packet's page as Linux has it, cached: written back before the display looks
static void wr(u32 at, u32 v) { if (gCached) __asm__ volatile("dc cvac, %0" :: "r"(gCached)); st(gScreen, at, v); }
static u32 gccRd(u32 at) { return ld(gGcc, at); }
static void gccWr(u32 at, u32 v) { st(gGcc, at, v); }
static void wait(u32 us) { delay(us); }
#include "Tb321fuScreenRest.h"
#include "../module/layout.h"
#undef SLOT
static u32 gStore[screen_rest::kWords];
static u64 real(const void *p) { u64 v; __asm__ volatile("at s1e1r, %1\n isb\n mrs %0, par_el1" : "=r"(v) : "r"(p)); return v & 1 ? ~0ul : (v & 0xfffffffff000ul) | ((u64)p & 0xfff); }
// Memory Linux has mapped already cannot be mapped again: its place in the straight map (39 bit, moved by whole gigabytes).
static volatile unsigned char *straight(u64 at) { for (u64 g = 0; g < 256; ++g) { const u64 v = 0xffffff8000000000ul + (g << 30) + (at & 0x3fffffff); if (real((const void *)v) == at) return (At)v; } return 0; }
static int ask(const u32 *address, const u32 *value, u32 n, u32 msg)
{
    const u32 t = TCS + STRIDE; u32 i, k;
    for (k = 0; k < 2000 && !(ld(gRsc, t + STATUS) & 1); ++k) delay(10);
    st(gRsc, t + CONTROL, 0), st(gRsc, t + CMD_ENABLE, 0);
    for (i = 0; i < n; ++i) st(gRsc, t + CMD_MSGID + CSTRIDE * i, msg), st(gRsc, t + CMD_ADDR + CSTRIDE * i, address[i]), st(gRsc, t + CMD_DATA + CSTRIDE * i, value[i]);
    st(gRsc, IRQ_CLEAR, 2), st(gRsc, t + CMD_WAIT, 1u << (n - 1)), st(gRsc, t + CMD_ENABLE, (1u << n) - 1), st(gRsc, t + CONTROL, 1u << 16), st(gRsc, t + CONTROL, 1u << 16 | 1u << 24);
    for (k = 0; k < 2000; ++k) { delay(10); if (ld(gRsc, t + STATUS) & 1) { st(gRsc, IRQ_CLEAR, 2), st(gRsc, t + CONTROL, 0), st(gRsc, t + CMD_ENABLE, 0); return 1; } }
    return 0;
}
static void sets()
{
    static const struct { u32 keep, at, sleep, wake; } v[] = {{1, 0x50000, 0x40000000, 0x600ab82b}, {2, 0x50004, 0, 0x200a7785}, {2, 0x50008, 0x40000000, 0x60000001}, {8, 0x50010, 0x40000000, 0x60004001},
        {4, 0x50030, 0x40000000, 0x60000001}, {0, 0x5003c, 0, 0x20004001}, {0, 0x50044, 0, 0x20004001}, {0, 0x50040, 0x40000000, 0x60004001}, {16, 0x50068, 0x40000000, 0x60000003},
        {0, 0x50058, 0x60000000, 0x60000001}, {0, 0x5005c, 0x60000000, 0x60000001}};
    u32 n = 0, waits = 0;
    for (const auto &x : v) {
        if (x.keep & (KEEP)) continue;
        for (u32 wake = 0; wake < 2; ++wake) {
            const u32 at = TCS + STRIDE * (wake ? 5 : 3) + CSTRIDE * n;
            st(gRsc, at + CMD_MSGID, wake && x.wake & 0x40000000 ? 0x10108 : 0x10008), st(gRsc, at + CMD_ADDR, x.at), st(gRsc, at + CMD_DATA, wake ? x.wake : x.sleep);
        }
        if (x.wake & 0x40000000) waits |= 1u << n;
        ++n;
    }
    st(gRsc, TCS + STRIDE * 3 + CMD_WAIT, 0), st(gRsc, TCS + STRIDE * 5 + CMD_WAIT, waits);
    st(gRsc, TCS + STRIDE * 3 + CMD_ENABLE, (1u << n) - 1), st(gRsc, TCS + STRIDE * 5 + CMD_ENABLE, (1u << n) - 1);
}
extern "C" int init_module(void)
{
    gScreen = map(0x0ae00000, 0x110000), gGcc = map(0x00127000, 0x1000), gRsc = map(0x17a20000, 0x10000), gStats = map(0x0c3f0000, 0x1000);
    if (!gScreen || !gGcc || !gRsc || !gStats) return -12;
    screen_rest::gWas = gStore, screen_rest::gPacketAt = 0xd7bff000, gCached = straight(0xd7bff000), screen_rest::gPacket = (volatile u32 *)gCached;
    if (!gCached) return -14;
    __asm__ volatile("msr daifset, #15");
    __asm__ volatile("msr cntv_ctl_el0, xzr\n msr cntp_ctl_el0, xzr\n isb");                       // a tick that runs out meanwhile stays pending in the hypervisor, whatever is said later
#if DARK >= 10                                                                                // to find what the display does not bear here: 10 looks, 11 stores, 12 + one packet, 13 + all
    { const bool good = screen_rest::works(); delay(good ? 2000000 : 6000000);
      if (DARK >= 1000) { u32 n = 0; for (const auto &b : screen_rest::kBlocks) if (n++ < DARK - 1000) for (u32 i = 0; i < b.words; ++i) (void)rd(b.at + 4 * i); }
      if (good && DARK >= 11 && DARK < 1000) screen_rest::store();
      if (good && DARK == 12) (void)screen_rest::sendPair(0xff, 0x10, true);
      if (good && DARK == 13) (void)screen_rest::panelDown(); }
#else
    if (DARK && !screen_rest::down(DARK)) delay(10000000);
#endif
#if !(KEEP & 32)
    static const u32 a[6][3] = {{0x50014, 0x50020, 0x50024}, {0x50038, 0x5004c, 0x50034}, {0x50028, 0x5002c, 0}, {0x5003c, 0x50044, 0x50040}, {0x50030, 0x50060, 0}, {0x50018, 0x5001c, 0x50010}};
    static const u32 w[6][3] = {{0x40000000, 0x40000000, 0x40000000}, {0x40000000, 0x40000000, 0x40000000}, {0x40000000, 0x40000000, 0}, {0x20004001, 0x20004001, 0x60004001}, {0x60000001, 0x40000000, 0}, {0, 0, 0x60004001}};
    for (u32 g = 0; g < 6; ++g) if (DARK || g != 2) (void)ask(a[g], w[g], a[g][2] ? 3 : 2, 0x10108);
#endif
    sets();
    const u64 before = ld(gStats, 0x8c);                                                      // the wake gets it back as its first word (module text is read-only)
    for (u64 p = (u64)nap_wake & ~63ul; p < (u64)nap_end + 64; p += 64) __asm__ volatile("dc cvac, %0" :: "r"(p));
    __asm__ volatile("dsb sy\n isb");
    // Whatever Linux left pending would end the nap at once: only the timer's line (27) stays on.
    { At d = map(0x17100000, 0x10000), r = map(0x17190000, 0x10000); if (!d || !r) return -13;
      for (u32 o = 4; o < 0x80; o += 4) st(d, 0x180 + o, ~0u), st(d, 0x280 + o, ~0u);
      st(r, 0x180, ~(1u << 27)), st(r, 0x280, ~0u), st(r, 0x100, 1u << 27); delay(100); }
    const u64 ticks = (u64)(NAP) * hz(), at = now() + ticks + hz() / 200;
    __asm__ volatile("msr cntv_tval_el0, %0\n msr cntv_ctl_el0, %1\n isb" :: "r"(ticks), "r"(1ul));
    st(gRsc, 0x40, (u32)at), st(gRsc, 0x38, ((u32)(at >> 32) & 0xffffff) | 0x80000000u);
    register u64 x0 __asm__("x0") = HOW ? 0xc400000eul : 0xc4000001ul, x1 __asm__("x1") = HOW ? real(nap_wake) : 0x4100c344ul, x2 __asm__("x2") = HOW ? before : real(nap_wake), x3 __asm__("x3") = HOW ? 0 : before;
    __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    if ((long)x0 < 0) delay(15000000);                                                          // refused; else it did not go deep and came back here
    __asm__ volatile("mov x0, %0\n smc #0" :: "r"(0x84000009ul) : "x0", "x1", "x2", "x3");
    return -11;
}
extern "C" void cleanup_module(void) {}
__asm__(".text\n .balign 256\n .globl nap_wake\nnap_wake:\n bti jc\n mov x9, #0x008c\n movk x9, #0x0c3f, lsl #16\n ldr w10, [x9]\n cmp w10, w0\n b.eq 2f\n"
        " mrs x13, cntfrq_el0\n add x13, x13, x13, lsl #2\n mrs x14, cntvct_el0\n1: isb\n mrs x15, cntvct_el0\n sub x15, x15, x14\n cmp x15, x13\n b.lo 1b\n"
        "2: mov x0, #0x0009\n movk x0, #0x8400, lsl #16\n smc #0\n3: wfi\n b 3b\n .globl nap_end\nnap_end:\n .previous\n");
