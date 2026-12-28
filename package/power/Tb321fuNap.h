// SPDX-License-Identifier: BSD-2-Clause-Patent
// A test, only with the start option tb-nap: the whole deep sleep once, at a chosen moment of a start with one processor (smp=0), by the shortest way there is, the same
// steps as tests/sleep/linux/bisect/nap.cpp takes under this tablet's bare Linux (where the memory rests and comes back). It does not come back to macOS: the wake restarts
// to the bootloader, and the time until then tells the end: + 5 s the memory rested (and the next start says "nap before"); a freeze ends by the watchdog.
// tb-nap = seconds after the start * 10000 + keep * 10 + the display's level; keep: 1 MC0, 2 SH0 SH1, 4 CN0, 8 SN0, 16 ACV, 32 nothing goes ahead, 64 nothing at all goes.
// tb-link = what of the Wi-Fi link goes off right before (tb710fu_wifi_pcie_down). 
// tb-gpu = what of the graphics (at rest, tb-rest 2) goes off as well, as Linux does before a sleep: 1 its three clocks on the way to the memory, 2 the clocks of its own block, 4 the
// block's base power (after its address tables' clock).
// tb-rest = who rests first, as in the real sleep: 1 sound and sensors, 2 the graphics, 4 the storage. Included by Tb321fuScreen.cpp.
extern "C" boolean_t ml_set_interrupts_enabled(boolean_t enable);
extern "C" vm_offset_t ml_static_vtop(vm_offset_t);
extern "C" uint32_t tb321fu_wifi_link_down(uint32_t what) __attribute__((weak));
extern "C" int tb321fu_audio_rest(int down), tb321fu_sensors_rest(int down), tb321fu_gpu_rest_set(uint32_t value), tb321fu_supply_set(uint32_t value), tb321fu_nap_storage(void);
extern "C" bool tb321fu_gpu_resting(void);
extern "C" int tb321fu_deep_set(uint32_t value), tb321fu_graphics_off(uint32_t what);
extern "C" unsigned int cpu_broadcast_xcall(uint32_t *synch, boolean_t self, void (*func)(void *), void *parm);   // osfmk/arm/cpu_common.c
extern "C" char tb_nap_wake[], tb_nap_end[];
__asm__(".text\n .align 6\n .globl _tb_nap_wake\n_tb_nap_wake:\n hint #38\n mov x9, #0x008c\n movk x9, #0x0c3f, lsl #16\n ldr w10, [x9]\n mov x11, #0xf020\n movk x11, #0xa23f, lsl #16\n str w10, [x11, #16]\n mov w12, #9\n movk w12, #0x4e41, lsl #16\n str w12, [x11]\n dsb sy\n cmp w10, w0\n b.eq 2f\n mrs x13, cntfrq_el0\n add x13, x13, x13, lsl #2\n"
        " mrs x14, cntvct_el0\n1: isb\n mrs x15, cntvct_el0\n sub x15, x15, x14\n cmp x15, x13\n b.lo 1b\n2: mov x0, #0x0009\n movk x0, #0x8400, lsl #16\n smc #0\n3: wfi\n b 3b\n .globl _tb_nap_end\n_tb_nap_end:\n nop\n");
namespace nap {
constexpr uint32_t kTcs = 0xd00, kStride = 672, kCmd = 24;
alignas(256) uint8_t gWake[256];
volatile uint32_t *gRsc, *gStats, *gDist, *gRedist;
// What became of it, for the next start: words 8 to 15 of the page the trail lives in (Tb321fuScreen.cpp). 0x4e410000 | how far: 1 the others are to go, 2 they are, 3 the display is,
// 4 the requests are, 5 the call, 6 it came back refused, 9 the processor woke (written by tb_nap_wake).
volatile uint32_t *gNote;
void note(uint32_t n, uint32_t value) { if (gNote) tb_store(gNote, 0x20 + 4 * n, value); }
void step(uint32_t n) { note(0, 0x4e410000 | n); __asm__ volatile("dsb sy"); }
uint32_t gWhen, gKeep, gDark, gLink, gRest, gGpu;
bool ask(const uint32_t *address, const uint32_t *value, uint32_t n)
{
    const uint32_t t = kTcs + kStride;
    for (uint32_t k = 0; k < 2000 && !(tb_load(gRsc, t + 0x28) & 1); ++k) IODelay(10);
    tb_store(gRsc, t + 0x24, 0), tb_store(gRsc, t + 0x2c, 0);
    for (uint32_t i = 0; i < n; ++i) tb_store(gRsc, t + 0x34 + kCmd * i, 0x10108), tb_store(gRsc, t + 0x38 + kCmd * i, address[i]), tb_store(gRsc, t + 0x3c + kCmd * i, value[i]);
    tb_store(gRsc, kTcs + 8, 2), tb_store(gRsc, t + 0x20, 1u << (n - 1)), tb_store(gRsc, t + 0x2c, (1u << n) - 1), tb_store(gRsc, t + 0x24, 1u << 16), tb_store(gRsc, t + 0x24, 1u << 16 | 1u << 24);
    for (uint32_t k = 0; k < 2000; ++k) { IODelay(10); if (tb_load(gRsc, t + 0x28) & 1) { tb_store(gRsc, kTcs + 8, 2), tb_store(gRsc, t + 0x24, 0), tb_store(gRsc, t + 0x2c, 0); return true; } }
    return false;
}
void sets()
{
    static const struct { uint32_t keep, at, sleep, wake; } v[] = {{1, 0x50000, 0x40000000, 0x600ab82b}, {2, 0x50004, 0, 0x200a7785}, {2, 0x50008, 0x40000000, 0x60000001}, {8, 0x50010, 0x40000000, 0x60004001},
        {4, 0x50030, 0x40000000, 0x60000001}, {0, 0x5003c, 0, 0x20004001}, {0, 0x50044, 0, 0x20004001}, {0, 0x50040, 0x40000000, 0x60004001}, {16, 0x50068, 0x40000000, 0x60000003},
        {0, 0x50058, 0x60000000, 0x60000001}, {0, 0x5005c, 0x60000000, 0x60000001}};
    uint32_t n = 0, waits = 0;
    for (const auto &x : v) {
        if (x.keep & gKeep) continue;
        for (uint32_t wake = 0; wake < 2; ++wake) {
            const uint32_t at = kTcs + kStride * (wake ? 5 : 3) + kCmd * n;
            tb_store(gRsc, at + 0x34, wake && x.wake & 0x40000000 ? 0x10108 : 0x10008), tb_store(gRsc, at + 0x38, x.at), tb_store(gRsc, at + 0x3c, wake ? x.wake : x.sleep);
        }
        waits |= (x.wake >> 30 & 1) << n++;
    }
    tb_store(gRsc, kTcs + kStride * 3 + 0x20, 0), tb_store(gRsc, kTcs + kStride * 5 + 0x20, waits);
    tb_store(gRsc, kTcs + kStride * 3 + 0x2c, (1u << n) - 1), tb_store(gRsc, kTcs + kStride * 5 + 0x2c, (1u << n) - 1);
}
uint64_t firmware(uint64_t what, uint64_t a, uint64_t b)
{
    register uint64_t x0 __asm__("x0") = what, x1 __asm__("x1") = a, x2 __asm__("x2") = b, x3 __asm__("x3") = 0;
    __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    return x0;
}
[[noreturn]] void last(void);
// On every processor at once: all but the first go off for good, the first one naps when they are.
void each(void *)
{
    uint64_t me;
    __asm__ volatile("msr daifset, #15\n msr cntv_ctl_el0, xzr\n msr cntp_ctl_el0, xzr\n isb\n mrs %0, mpidr_el1" : "=r"(me));
    if (me & 0xff00) { (void)firmware(0x84000002, 0, 0); for (;;) __asm__ volatile("wfi"); }
    uint32_t off = 0;
    step(1);
    for (uint64_t n = 1; n < 8; ++n) {
        uint32_t k = 0;
        while (k < 2000 && firmware(0xc4000004, n << 8, 0) != 1) ++k, IODelay(100);
        off |= uint32_t(k < 2000) << n;
    }
    note(1, off);
    last();
}
void go(void *, wait_result_t)
{
    IOSleep(gWhen * 1000);
    gRsc = tb_clock_window(0x17a20000, 0x10000), gStats = tb_clock_window(0x0c3f0000, 0x1000), gDist = tb_clock_window(0x17100000, 0x10000), gRedist = tb_clock_window(0x17190000, 0x10000);
    if (!gRsc || !gStats || !gDist || !gRedist || !ready()) { LOG("nap: a window is missing"); thread_terminate(current_thread()); return; }
    memcpy(gWake, tb_nap_wake, size_t(tb_nap_end - tb_nap_wake));
    if (gRest & 1) {
        const int sensors = tb321fu_sensors_rest(1), sound = tb321fu_audio_rest(1);
        LOG("nap: sensors %d, sound %d", sensors, sound);
    }
    if (gRest & 2) {
        for (uint32_t k = 0; k < 8 && !tb321fu_gpu_resting(); ++k) (void)tb321fu_gpu_rest_set(128 + 20), IOSleep(700);
        LOG("nap: graphics %s", tb321fu_gpu_resting() ? "at rest" : "NOT at rest");
    }
    if (gRest & 4) LOG("nap: storage %d", tb321fu_supply_set(1));
    if (gRest) IOSleep(1500);
    (void)tb321fu_deep_set(132), (void)tb321fu_deep_set(133);
    LOG("nap: now, keep %x, display %u, link %x", gKeep, gDark, gLink);
    IOSleep(300);
    uint32_t smp = 1;
    (void)PE_parse_boot_argn("smp", &smp, sizeof smp);
    static uint32_t waits;
    if (smp) (void)cpu_broadcast_xcall(&waits, true, each, &waits);
    while (true) if (smp) IOSleep(1000); else last();
    last();
}
void last(void)
{
    (void)ml_set_interrupts_enabled(false);
    __asm__ volatile("msr daifset, #15\n msr cntv_ctl_el0, xzr\n msr cntp_ctl_el0, xzr\n isb");
    if (gGpu) note(6, uint32_t(tb321fu_graphics_off(gGpu)));
    if (gLink && &tb321fu_wifi_link_down) (void)tb321fu_wifi_link_down(gLink);
    if (gRest & 4 && tb321fu_nap_storage()) IODelay(20000000);
    step(2);
    const bool dark = !gDark || screen_rest::down(gDark);
    note(2, dark);
    step(3);
    static const uint32_t a[6][3] = {{0x50014, 0x50020, 0x50024}, {0x50038, 0x5004c, 0x50034}, {0x50028, 0x5002c, 0}, {0x5003c, 0x50044, 0x50040}, {0x50030, 0x50060, 0}, {0x50018, 0x5001c, 0x50010}};
    static const uint32_t w[6][3] = {{0x40000000, 0x40000000, 0x40000000}, {0x40000000, 0x40000000, 0x40000000}, {0x40000000, 0x40000000, 0}, {0x20004001, 0x20004001, 0x60004001}, {0x60000001, 0x40000000, 0}, {0, 0, 0x60004001}};
    if (!(gKeep & 96)) for (uint32_t g = 0; g < 6; ++g) if (gDark || g != 2) (void)ask(a[g], w[g], a[g][2] ? 3 : 2);
    if (!(gKeep & 64)) sets();
    step(4);
    const uint64_t before = tb_load(gStats, 0x8c), entry = ml_static_vtop(reinterpret_cast<vm_offset_t>(gWake));
    for (uint32_t i = 0; i < sizeof gWake; i += 64) __asm__ volatile("dc cvac, %0" :: "r"(gWake + i));
    __asm__ volatile("dsb sy\n isb");
    for (uint32_t o = 4; o < 0x80; o += 4) tb_store(gDist, 0x180 + o, ~0u), tb_store(gDist, 0x280 + o, ~0u);
    tb_store(gRedist, 0x180, ~(1u << 27)), tb_store(gRedist, 0x280, ~0u), tb_store(gRedist, 0x80, tb_load(gRedist, 0x80) | 1u << 27);
    tb_store(gRedist, 0x418, (tb_load(gRedist, 0x418) & 0x00ffffff) | 0x80000000u), tb_store(gRedist, 0x100, 1u << 27);
    IODelay(100);
    uint64_t hz, now;
    __asm__ volatile("mrs %0, cntfrq_el0\n isb\n mrs %1, cntvct_el0" : "=r"(hz), "=r"(now));
    const uint64_t ticks = 5 * hz, at = now + ticks + hz / 200;
    __asm__ volatile("msr cntv_tval_el0, %0\n msr cntv_ctl_el0, %1\n isb" :: "r"(ticks), "r"(1ull));
    tb_store(gRsc, 0x40, uint32_t(at)), tb_store(gRsc, 0x38, (uint32_t(at >> 32) & 0xffffff) | 0x80000000u);
    note(3, uint32_t(before)), step(5);
    register uint64_t x0 __asm__("x0") = 0xc4000001ull, x1 __asm__("x1") = 0x4100c344ull, x2 __asm__("x2") = entry, x3 __asm__("x3") = before;
    __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    const uint64_t answer = x0;
    note(5, uint32_t(answer)), step(6);
    x0 = 0x84000009ull;
    __asm__ volatile("smc #0" : "+r"(x0) :: "x1", "x2", "x3", "memory");
    for (;;) ;
}
void start()
{
    gNote = tb_clock_window(0xa23ff000, 0x1000);
    if (gNote && tb_load(gNote, 0x20) >> 16 == 0x4e41) {
        LOG("nap before: step %u, others off %x, display %u, memory's rests %u then %u, answer %x, graphics off %x", tb_load(gNote, 0x20) & 0xffff, tb_load(gNote, 0x24), tb_load(gNote, 0x28), tb_load(gNote, 0x2c), tb_load(gNote, 0x30), tb_load(gNote, 0x34), tb_load(gNote, 0x38));
        for (uint32_t n = 0; n < 8; ++n) note(n, 0);
    }
    uint32_t v = 0;
    if (!PE_parse_boot_argn("tb-nap", &v, sizeof v) || !v) return;
    gWhen = v / 10000, gKeep = v / 10 % 1000, gDark = v % 10;
    (void)PE_parse_boot_argn("tb-link", &gLink, sizeof gLink);
    (void)PE_parse_boot_argn("tb-rest", &gRest, sizeof gRest);
    (void)PE_parse_boot_argn("tb-gpu", &gGpu, sizeof gGpu);
    if (gGpu) (void)tb321fu_graphics_off(128);
    thread_t thread;
    if (kernel_thread_start(go, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
}
}   // namespace nap
