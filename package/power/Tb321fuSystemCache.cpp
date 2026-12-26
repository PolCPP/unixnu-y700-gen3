// SPDX-License-Identifier: GPL-2.0-only
// The system cache (LLCC, 12 MB in four banks between everything and the memory). Users get a slice each, by number; one that nobody switched on
// is not used. Order, registers and sizes from Linux: drivers/soc/qcom/llcc-qcom.c (sm8650_data), a7xx_llc_activate in msm/adreno/a6xx_gpu.c.
// One thing is not as there: the GPU's own part for writes (write_scid_en) stays off, as in Qualcomm's and this tablet's own driver (pineapple).
// Nothing is touched until the computer or the usual settings ask: 'llcc' N, bits: 1 cores, 2 GPU, 4 table walkers, 8 write cache; 128 only read.
// For tests: 16 the GPU slice as in Linux's table, 32 the GPU's limit on requests under way as it was found. Either is taken when the slice goes on.
// 129 reads how the GPU's ports queue at the memory network, 130 sets that as in Linux (interconnect/qcom/sm8650.c), 131 puts the found values back.
// gpu/Gpu.cpp does 130 at the start: with the found values the GPU, reading more than its own cache holds, stops the whole tablet.
// 64 the GPU's address translation taking the cores' broadcasts again, as the firmware leaves it.
#include <mach/mach_types.h>
#include <stdint.h>
#include <kern/clock.h>
#include "Tb321fuClocks.h"
extern "C" int printf(const char *, ...);
extern "C" void tb321fu_gpu_requests(bool right);            // gpu/Gpu.cpp
extern "C" void tb321fu_gpu_translations(bool own);
extern "C" bool tb321fu_gpu_cached(uint32_t slice);          // gpu/Gpu.cpp: the GPU's reads and writes carry this number; false while it is not up

namespace {
constexpr uint64_t kBase = 0x25000000, kBroadcast = 0x25800000, kAll = 0x25a00000;   // bank 0; writes to every bank; reads that are the banks' AND
constexpr uint32_t kInfo = 0x34000, kStatus0 = 0x3400c;
constexpr uint32_t kDisCap = 0x21f00, kAlgo[] = {0x21f0c, 0x21f10, 0x21f14, 0x21f18, 0x21f1c, 0x21f24, 0x21f28, 0x21f30}, kWriteOwn = 0x21f20,
                   kWriteCacheable = 0x21f2c;
struct Slice {
    uint8_t number, bit, priority;
    bool fixed, stale, writes;
    uint16_t kib;
    const char *name;
};
constexpr Slice kSlices[] = {
    {1, 1, 1, false, true, false, 5120, "cores"},  {18, 4, 1, true, false, false, 768, "walks"}, {31, 8, 1, true, false, false, 512, "writes"},
    {11, 4, 1, true, false, false, 512, "gpu walks"}, {9, 2, 1, false, false, true, 3096, "gpu"},
};
volatile uint32_t *gBank, *gCast, *gAnd;
uint32_t gOn, gBanks;
bool gLinux;

uint32_t control(uint32_t n) { return n * 0x1000; }

void report(const char *when)
{
    for (const Slice &s : kSlices)
        printf("tb321fu llcc: %s, %s slice %u status %08x attr %08x %08x %08x\n", when, s.name, s.number, tb_load(gBank, control(s.number) + 4),
               tb_load(gBank, 0x21000 + 8 * s.number), tb_load(gBank, 0x21004 + 8 * s.number), tb_load(gBank, 0x21100 + 4 * s.number));
    printf("tb321fu llcc: %s, caps off %08x own %08x cacheable %08x algo %08x %08x %08x %08x %08x %08x %08x %08x\n", when, tb_load(gBank, kDisCap),
           tb_load(gBank, kWriteOwn), tb_load(gBank, kWriteCacheable), tb_load(gBank, kAlgo[0]), tb_load(gBank, kAlgo[1]), tb_load(gBank, kAlgo[2]),
           tb_load(gBank, kAlgo[3]), tb_load(gBank, kAlgo[4]), tb_load(gBank, kAlgo[5]), tb_load(gBank, kAlgo[6]), tb_load(gBank, kAlgo[7]));
}

void bit(uint32_t at, uint32_t n, bool set)
{
    const uint32_t old = tb_load(gBank, at);
    tb_store(gCast, at, set ? old | 1u << n : old & ~(1u << n));
}

void configure(const Slice &s)
{
    tb_store(gCast, 0x21004 + 8 * s.number, uint32_t(s.fixed) << 3 | uint32_t(s.priority) << 4 | (s.kib * 1024u / gBanks / 64u) << 16);
    tb_store(gCast, 0x21000 + 8 * s.number, 0);                   // no ways of its own
    tb_store(gCast, 0x21100 + 4 * s.number, 0xffffff);            // any of the 24 when free
    bit(kDisCap, s.number, false);
    bit(kWriteOwn, s.number, s.writes && gLinux);
    bit(kWriteCacheable, s.number, s.writes);
    for (const uint32_t at : kAlgo) bit(at, s.number, at == kAlgo[0] && s.stale);
}

bool until(volatile uint32_t *base, uint32_t at, uint32_t mask, uint32_t want)
{
    for (unsigned us = 0; us < 2000; ++us) {
        if ((tb_load(base, at) & mask) == want) return true;
        delay_for_interval(1, NSEC_PER_USEC);
    }
    return false;
}

bool turn(const Slice &s, bool on)
{
    const uint32_t at = control(s.number), order = (on ? 1u : 2u) << 1;
    tb_store(gCast, at, order | 1);
    tb_store(gCast, at, order);
    const bool done = until(gAnd, at + 4, 1u << 4, 1u << 4) && until(gCast, at + 4, on ? 2u : 1u, 0);
    tb_store(gCast, at + 8, 1);
    return done;
}
}

// The order in which the memory network (GEM NoC) serves the GPU: two ports for data and one for its table walks.
namespace {
int queues(int32_t what)
{
    struct Port { uint32_t page, set; const char *name; };
    static const Port ports[] = {{0x31000, 1u << 24 | 0u << 4 | 1u << 3, "gpu 0"}, {0x71000, 1u << 24 | 0u << 4 | 1u << 3, "gpu 1"}, {0xbf000, 1u << 24 | 1u << 4, "gpu walks"}};
    static volatile uint32_t *window[3];
    static uint32_t found[3];
    constexpr uint32_t mask = 1u << 24 | 7u << 4 | 1u << 3;
    for (unsigned i = 0; i < 3; ++i) {
        const bool first = !window[i];
        if (first && !(window[i] = tb_clock_window(0x24100000ull + ports[i].page, 0x1000))) return 12;
        const uint32_t old = tb_load(window[i], 8);
        if (first) found[i] = old;
        if (what == 130) tb_store(window[i], 8, (old & ~mask) | ports[i].set);
        if (what == 131) tb_store(window[i], 8, found[i]);
        printf("tb321fu queues: %s %08x, now %08x\n", ports[i].name, old, tb_load(window[i], 8));
    }
    return 0;
}
}

extern "C" int tb321fu_llcc_set(int32_t wanted)
{
    if (wanted >= 129 && wanted <= 131) return queues(wanted);
    if (wanted < 0 || (wanted > 127 && wanted != 128)) return 22;
    if (!gBank) {
        gBank = tb_clock_window(kBase, 0x40000), gCast = tb_clock_window(kBroadcast, 0x40000), gAnd = tb_clock_window(kAll, 0x40000);
        if (!gBank || !gCast || !gAnd) return 12;
        const uint32_t info = tb_load(gBank, kInfo);
        gBanks = tb_load(gBank, kStatus0) >> 28;
        printf("tb321fu llcc: version %08x, %u banks\n", info, gBanks);
        if (info < 0x04010000 || info >= 0x06000000 || gBanks != 4) gBanks = 0;
        report("found");
    }
    if (wanted == 128) return report("now"), 0;
    if (!gBanks) return 19;                                       // another cache than the one these numbers are for
    int lost = 0;
    gLinux = wanted & 16;
    tb321fu_gpu_requests(!(wanted & 32));
    tb321fu_gpu_translations(!(wanted & 64));
    for (const Slice &s : kSlices) {
        const bool on = wanted & s.bit;
        if (on == bool(gOn & 1u << s.number)) continue;
        if (on) configure(s);
        if (!on && s.number == 9) tb321fu_gpu_cached(0);
        const bool done = turn(s, on);
        if (done) gOn ^= 1u << s.number;
        else ++lost;
        const bool gpu = done && on && s.number == 9 ? tb321fu_gpu_cached(9) : true;
        printf("tb321fu llcc: %s %s%s%s\n", s.name, on ? "on" : "off", done ? "" : ", no answer", gpu ? "" : ", the GPU is not up");
    }
    report("set");
    return lost ? 60 : 0;
}
