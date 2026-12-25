/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* The clock and power sequence against a model of the two clock controllers, and the SMMU's bank and stream slots against a model
 * of its global registers: the order of the steps, what a step that fails leaves behind, what is never touched. */
#include "PadIrisClock.h"
#include "Sm8550AppsSmmu.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

/* ---- clocks ---- */
static uint32_t gcc[0x40000 / 4], cc[0x10000 / 4];
static unsigned waited;
static uint32_t broken;   /* this register never says it is ready */
static bool touched_dark; /* a clock turned on while its power domain is off */
#define GDSC_ON(at) (!(cc[(at) / 4] & 1))
static uint32_t cread(void *c, enum pad_iris_clock_window w, uint32_t o)
{
    (void)c;
    if (w == PadIrisVideoGcc) { assert(o < sizeof gcc); return gcc[o / 4]; }
    assert(o < sizeof cc);
    uint32_t v = cc[o / 4];
    if (o == broken) return o == 0 ? v & ~(1u << 31) : v;
    if (o == 0) v = (v & ~(1u << 31)) | ((cc[1] & 1) && (v & 4) ? 1u << 31 : 0);            /* PLL0 locks when it runs */
    if (o == 0x8000) v &= ~((1u << 31) | 1u);                                             /* the root follows, the update ends */
    if (o == 0x804c + 4 || o == 0x80a4 + 4) v = GDSC_ON(o - 4) ? 1u << 16 : 1u << 15;       /* power domains follow */
    if (o == 0x8064 || o == 0x80b8) v = (v & ~(1u << 31)) | (v & 1 ? 0 : 1u << 31);       /* branches follow */
    return v;
}
static void cwrite(void *c, enum pad_iris_clock_window w, uint32_t o, uint32_t v)
{
    (void)c;
    if (w == PadIrisVideoGcc) { assert(o == 0x32004 || o == 0x32030 || o == 0x32018); gcc[o / 4] = v; return; }
    assert(o < sizeof cc);
    if ((o == 0x8064 && (v & 1) && !GDSC_ON(0x804c)) || (o == 0x80b8 && (v & 1) && !GDSC_ON(0x80a4))) touched_dark = true;
    cc[o / 4] = v;
}
static void cdelay(void *c, unsigned us) { (void)c; waited += us; }
static const struct pad_iris_clock_io clocks = {NULL, cread, cwrite, cdelay};
static void clock_reset(void)
{
    memset(gcc, 0, sizeof gcc); memset(cc, 0, sizeof cc);
    cc[0x804c / 4] = cc[0x80a4 / 4] = 1;   /* both domains collapsed, as after a start */
    waited = 0; broken = ~0u; touched_dark = false;
}
static void clock_tests(void)
{
    struct pad_iris_clock_state s = {0};
    clock_reset();
    assert(!pad_iris_clock_controller_on(&clocks, &s) && !pad_iris_clock_hardware_on(&clocks, &s));   /* not before they are configured */
    assert(!pad_iris_clock_configure(&clocks, &s, 123456789));                                        /* a rate not in the table */
    assert(pad_iris_clock_configure(&clocks, &s, 588000000));
    assert((cc[0x10 / 4] & 0xffff) == 588000000 / 19200000 && cc[0x14 / 4] == 40960);                 /* 30.625 x 19.2 MHz */
    assert(!pad_iris_clock_hardware_on(&clocks, &s));                                                 /* the controller comes first */
    assert(pad_iris_clock_controller_on(&clocks, &s) && s.controller_on);
    assert(GDSC_ON(0x804c) && !GDSC_ON(0x80a4) && (cc[0x8064 / 4] & 1) && !(cc[0x8064 / 4] & 4) && (gcc[0x32018 / 4] & 5) == 1);
    assert((cc[0x8004 / 4] & 0x71f) == 0x101);                                                        /* the root on PLL0, undivided */
    assert(pad_iris_clock_hardware_on(&clocks, &s) && GDSC_ON(0x80a4) && (cc[0x80b8 / 4] & 1) && !touched_dark);
    assert(pad_iris_clock_hardware_mode(&clocks, &s, true) && (cc[0x80a4 / 4] & 2));
    pad_iris_clock_controller_off(&clocks, &s);
    assert(s.controller_on);                                                                          /* not under a running core */
    pad_iris_clock_hardware_off(&clocks, &s);
    assert(!s.hardware_on && !GDSC_ON(0x80a4) && !(cc[0x80b8 / 4] & 1) && !(cc[0x80a4 / 4] & 2));
    pad_iris_clock_controller_off(&clocks, &s);
    assert(!s.controller_on && !GDSC_ON(0x804c) && !(cc[0x8064 / 4] & 1) && !(gcc[0x32018 / 4] & 1) && !(cc[1] & 1));
    /* a PLL that never locks ends the start in bounded time and says so */
    memset(&s, 0, sizeof s); clock_reset(); broken = 0;
    assert(pad_iris_clock_configure(&clocks, &s, 588000000));
    waited = 0;
    assert(!pad_iris_clock_controller_on(&clocks, &s) && s.failed_step == PadIrisVideoStepPll0Lock && waited < 20000 && !(cc[0x8064 / 4] & 1));
}

/* ---- SMMU ---- */
static uint32_t sm[0x100000 / 4];
static unsigned banks_read[128], pages = 128;
static uint32_t stubborn = ~0u;
static uint32_t sread(void *c, uint32_t o)
{
    (void)c;
    assert(!(o & 3) && o < sizeof sm);
    if (o >= pages * 4096) ++banks_read[o / 4096 - pages];
    return sm[o / 4];
}
static void swrite(void *c, uint32_t o, uint32_t v)
{
    (void)c;
    assert(o >= 0x800 && o < 0x1000 && !(o & 3));   /* stream slots only: never a bank or the global controls */
    if (o != stubborn) sm[o / 4] = v;
}
static const struct sm8550_apps_smmu_io smmu = {NULL, sread, swrite};
static void smmu_reset(void)
{
    memset(sm, 0, sizeof sm); memset(banks_read, 0, sizeof banks_read); stubborn = ~0u;
    sm[0] = 1u << 10;                                        /* on, unmatched streams fault */
    sm[0x20 / 4] = 1u << 30 | 1u << 27 | 98; sm[0x24 / 4] = 6u << 28 | 71; sm[0x28 / 4] = 1u << 12;
}
static void stream(unsigned slot, unsigned sid, unsigned mask, unsigned bank) { sm[0x200 + slot] = 1u << 31 | mask << 16 | sid; sm[0x300 + slot] = bank; }
static void smmu_tests(void)
{
    static const uint16_t sids[2] = {0x1940, 0x1947};        /* qcom,vidc of the tablet's device tree */
    struct sm8550_apps_smmu_domain d, e;
    smmu_reset();
    stream(0, 0x40, 0, 62); stream(16, 0x800, 0x2, 61); stream(97, 0x1000, 0, 3);
    static uint32_t before[sizeof sm / 4];
    memcpy(before, sm, sizeof sm);
    assert(!sm8550_apps_smmu_pick(&smmu, sids, 2, &d) && !memcmp(before, sm, sizeof sm));             /* looking changes nothing */
    assert(d.bank == 60 && d.slots[0] == 17 && d.slots[1] == 18 && !banks_read[62] && !banks_read[61] && !banks_read[3]);
    assert(!sm8550_apps_smmu_route(&smmu, &d) && sm[0x200 + 17] == (1u << 31 | 0x1940) && sm[0x300 + 18] == 60);
    assert(sm8550_apps_smmu_pick(&smmu, sids, 2, &e) == -EBUSY);                                      /* its streams are taken now */
    sm8550_apps_smmu_unroute(&smmu, &d);
    assert(!(sm[0x200 + 17] >> 31) && sm[0x300 + 17] == 2u << 16 && sm[0x200 + 16] == before[0x200 + 16] && sm[0x200] == before[0x200]);
    stream(5, 0x1900, 0x7f, 9);                                                                       /* someone's mask covers them */
    assert(sm8550_apps_smmu_pick(&smmu, sids, 2, &e) == -EBUSY);
    smmu_reset(); sm[0] |= 1;
    assert(sm8550_apps_smmu_pick(&smmu, sids, 2, &e) == -ENOTSUP);                                    /* the SMMU is off */
    smmu_reset();
    for (unsigned i = 0; i < 97; ++i) stream(i, 0x2000 + i, 0, 1);
    assert(sm8550_apps_smmu_pick(&smmu, sids, 2, &e) == -ENOSPC && e.exhausted == 1);
    smmu_reset();
    assert(!sm8550_apps_smmu_pick(&smmu, sids, 2, &d));
    stubborn = 0x800 + d.slots[1] * 4;                                                                /* a slot the hypervisor keeps */
    assert(sm8550_apps_smmu_route(&smmu, &d) == -EIO && !(sm[0x200 + d.slots[0]] >> 31) && !d.routed);
}
int main(void)
{
    clock_tests();
    smmu_tests();
    puts("hardware: clock and power order, a PLL without lock, SMMU bank and stream choice, conflicts, undo: ok");
    return 0;
}
