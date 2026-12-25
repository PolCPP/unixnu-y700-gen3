// SPDX-License-Identifier: BSD-2-Clause-Patent
// The speed the cores ask for (Tb321fuCpuPolicy.h decides), through the request word of each speed domain (qcom,cpufreq-epss, 0x17d91000 + domain *
// 0x1000 in this tablet's device tree; offsets of Linux' qcom-cpufreq-hw.c and of the vendor's cycle counter driver). Only steps of the chip's own
// table are asked for, never one above what the boot loader left; voltages are read, never written; the chip's own limits stay as they are.
#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include "Tb321fuClocks.h"
#include "Tb321fuCpuPolicy.h"

#define LOG(format, ...) IOLog("tb321fu speed: " format "\n", ##__VA_ARGS__)

namespace {
struct Domain {
    volatile uint32_t *base;
    TbCpu::Table table;
    uint8_t index[TbCpu::kRows];                // the table's own row numbers
    uint32_t found[3], asked, words;            // the request words as found: one, or one per core
    unsigned knee;
    bool usable, moved, bad;
    TbCpu::Governor governor;
    uint32_t topKhz;
    uint64_t sumBusy, sumKhz, sumAsked;
} gDomain[CpuSpeed::kDomains] = {};
int gOpened;                                    // 0 not tried, 1 read
uint32_t gWrites;
uint64_t gLooks, gMs;
unsigned gLines;

uint32_t runs(const Domain &d) { return d.base ? (tb_load(d.base, 0x20) & 0xff) * CpuSpeed::kStepKhz : 0; }

void open()
{
    gOpened = 1;
    for (unsigned n = 0; n < CpuSpeed::kDomains; ++n) {
        Domain &d = gDomain[n];
        d.base = tb_clock_window(0x17d91000ull + n * 0x1000, 0x1000);
        CpuSpeed::Domain s;
        volatile uint32_t *base = d.base;
        const bool good = base && CpuSpeed::scan(s, [base](uint32_t offset) { return tb_load(base, offset); });
        if (good) {
            for (unsigned r = 0; r <= s.current; ++r) {
                d.table.khz[r] = s.khz[r];
                d.table.mv[r] = tb_load(base, 0x200 + s.index[r] * 4) & 0xfff;
                d.index[r] = s.index[r];
            }
            d.table.rows = s.current + 1;
            for (unsigned r = 0; r < d.table.rows; ++r) {               // a voltage table that falls or is out of reason is no help
                const uint32_t v = d.table.mv[r];
                if (v < 300 || v > 1300 || (r && v < d.table.mv[r - 1])) {
                    for (uint32_t &m : d.table.mv) m = 0;
                    break;
                }
            }
            d.words = tb_load(base, 0xb0) & 1 ? CpuSpeed::kCoresOf[n] : 1;
            for (unsigned w = 0; w < d.words; ++w) d.found[w] = d.asked = tb_load(base, 0x320 + 4 * w);
            bool same = true;
            for (unsigned w = 0; w < d.words; ++w) same = same && d.found[w] == d.found[0];
            d.asked = d.found[0];
            d.usable = same && d.table.rows >= 4;
            d.knee = TbCpu::knee(d.table, n);
            d.topKhz = s.boostKhz && d.found[0] != s.index[s.current] ? s.boostKhz : d.table.khz[d.table.rows - 1];
            d.governor.reset(d.table.rows - 1);
        }
        const unsigned top = d.table.rows ? d.table.rows - 1 : 0;
        LOG("domain %u %s: %u steps to %u MHz (%u mV), rests at %u MHz (%u mV), lowest %u mV; %u request words %u", n, d.usable ? "usable" : "NOT usable",
            d.table.rows, d.table.khz[top] / 1000, d.table.mv[top], d.table.khz[d.knee] / 1000, d.table.mv[d.knee], d.table.mv[0], d.words, d.found[0]);
    }
}

void ask(Domain &d, unsigned row)
{
    // The highest step stands for the word that was found, which may be the boost one.
    const bool top = row + 1 >= d.table.rows;
    const uint32_t value = top ? d.found[0] : d.index[row];
    if (value == d.asked) return;
    for (unsigned w = 0; w < d.words; ++w) tb_store(d.base, 0x320 + 4 * w, value);
    if (tb_load(d.base, 0x320) != value) {      // somebody else decides here
        d.bad = true;
        LOG("a domain does not take requests, left alone");
        for (unsigned w = 0; w < d.words; ++w) tb_store(d.base, 0x320 + 4 * w, d.found[w]);
        d.asked = d.found[0];
        d.moved = false;
        return;
    }
    ++gWrites;
    d.asked = value;
    d.moved = !top;
}

void report(uint32_t mode)
{
    LOG("%s, %u changes; busy per mille / asks MHz / runs MHz on average: %llu %llu %llu, %llu %llu %llu, %llu %llu %llu, %llu %llu %llu",
        mode == 1 ? "only read" : mode == 2 ? "gentle" : "saving", gWrites, gDomain[0].sumBusy / gLooks, gDomain[0].sumAsked / gLooks, gDomain[0].sumKhz / gLooks,
        gDomain[3].sumBusy / gLooks, gDomain[3].sumAsked / gLooks, gDomain[3].sumKhz / gLooks, gDomain[1].sumBusy / gLooks, gDomain[1].sumAsked / gLooks,
        gDomain[1].sumKhz / gLooks, gDomain[2].sumBusy / gLooks, gDomain[2].sumAsked / gLooks, gDomain[2].sumKhz / gLooks);
    for (Domain &d : gDomain) d.sumBusy = d.sumAsked = d.sumKhz = 0;
    gLooks = gMs = 0;
    ++gLines;
}
}   // namespace

uint32_t tb_cpu_look(const TbClockLook &in, uint32_t mode)
{
    static uint32_t before;
    if (!mode) {
        if (before) tb_cpu_release();
        before = 0;
        return 0;
    }
    if (!gOpened) open();
    if (mode != before && before && gLooks) report(before);
    before = mode;
    for (unsigned n = 0; n < CpuSpeed::kDomains; ++n) {
        Domain &d = gDomain[n];
        if (!d.usable || d.bad) continue;
        const bool top = d.asked == d.found[0];
        const unsigned row = top ? d.table.rows - 1 : d.governor.row();
        const uint32_t now = runs(d), khz = top ? d.topKhz : d.table.khz[row];
        // A domain that rests reads as its lowest step; while it worked it ran at what was asked for, or less when the chip slowed it down.
        const uint32_t ran = in.busy[n] >= 500 && now > d.table.khz[0] ? (now < khz ? now : khz) : khz;
        if (mode > 1) ask(d, d.governor.next(d.table, d.knee, {in.busy[n], ran, in.lit, in.touched, in.moving, in.ms}, mode == 3));
        else if (d.moved) ask(d, d.table.rows - 1), d.governor.reset(d.table.rows - 1);
        d.sumBusy += in.busy[n];
        d.sumAsked += (d.asked == d.found[0] ? d.topKhz : d.table.khz[d.governor.row()]) / 1000;
        d.sumKhz += now / 1000;
    }
    ++gLooks;
    gMs += in.ms;
    if (gMs >= (gLines < 12 ? 20000u : 300000u)) report(mode);
    return mode == 1 ? 40 : TbCpu::again(in.busy, in.lit, in.touched || in.moving);
}

void tb_cpu_release()
{
    for (Domain &d : gDomain) {
        if (!d.usable || d.bad || !d.moved) continue;
        for (unsigned w = 0; w < d.words; ++w) tb_store(d.base, 0x320 + 4 * w, d.found[w]);
        d.asked = d.found[0];
        d.moved = false;
        d.governor.reset(d.table.rows - 1);
    }
}

void tb_cpu_clocks(uint32_t khz[CpuSpeed::kDomains])
{
    for (unsigned n = 0; n < CpuSpeed::kDomains; ++n) {
        const Domain &d = gDomain[n];
        khz[n] = !d.usable ? 0 : d.asked == d.found[0] ? d.topKhz : d.table.khz[d.governor.row()];
    }
}

int tb_cpu_text(char *text, size_t size)
{
    int n = snprintf(text, size, "cores changes %u", gWrites);
    for (unsigned i = 0; i < CpuSpeed::kDomains && n >= 0 && size_t(n) < size; ++i) {
        const Domain &d = gDomain[i];
        n += snprintf(text + n, size - size_t(n), ", d%u asks %u runs %u knee %u", i,
                      !d.usable ? 0 : (d.asked == d.found[0] ? d.topKhz : d.table.khz[d.governor.row()]) / 1000, runs(d) / 1000, d.table.khz[d.knee] / 1000);
    }
    return n;
}
