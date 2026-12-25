// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// The speed of the eight cores, as plain functions over a register reader so that they run in a test on the computer too.
//
// The SM8650 has four speed domains (qcom,cpufreq-epss in the tablet's own device tree, 0x17d91000 + domain * 0x1000): 0 = cpu 0-1, 1 = cpu 5-6,
// 2 = cpu 7, 3 = cpu 2-4. Per domain: +0 enable, +0x20 the running step's multiplier, +0xb0 bit 0 one request per core, +0x100 the factory table
// (40 rows: source 31:30, cores 18:16, multiplier 7:0 of 19.2 MHz; a repeated row ends it; one core marks a boost row), +0x320 the request.
// Only read here: the boot loader leaves the fast cores at full speed, and the chip itself slows them near 95 C. A governor that also took rows
// off while hot kept the cores near 400 MHz for half a minute (run-7p-152344). Method from the sibling ports UniXNU-NX769J (CpuDvfs.cpp) and UniXNU-meizu21.
#ifndef TB321FU_CPU_SPEED_H
#define TB321FU_CPU_SPEED_H
#include <stdint.h>

namespace CpuSpeed {
constexpr unsigned kDomains = 4, kRows = 40, kCpus = 8;
constexpr unsigned kDomainOf[kCpus] = {0, 0, 3, 3, 3, 1, 1, 2};
constexpr unsigned kCoresOf[kDomains] = {2, 2, 1, 3};
constexpr uint32_t kStepKhz = 19200, kMostKhz = 3500000;

struct Domain {
    bool usable = false;
    unsigned rows = 0, current = 0, busy = 0;
    uint8_t index[kRows] = {};
    uint32_t khz[kRows] = {}, boostKhz = 0, first = 0;
    const char *why = "not read";
};

// Reads the factory table. Usable only when the domain is on, its rows rise, and the running request is one of them.
template <class Read>
bool scan(Domain &d, Read read)
{
    d = Domain{};
    if (!(read(0) & 1)) {
        d.why = "off";
        return false;
    }
    uint32_t before = 0;
    bool boost = false;                            // the boot loader asked for a boost row: taken as the highest row without boost
    for (unsigned i = 0; i < kRows; ++i) {
        const uint32_t raw = read(0x100 + i * 4), khz = (raw >> 30) ? (raw & 0xff) * kStepKhz : 0;
        if (!khz) {
            continue;                              // a row on the other clock source
        }
        if (khz == before) {
            break;
        }
        if (khz < before || khz > kMostKhz) {
            d.rows = 0;
            d.why = "table refused";
            return false;
        }
        before = khz;
        if (((raw >> 16) & 7) == 1 && d.rows) {
            d.boostKhz = khz;
            boost = boost || read(0x320) == i;
            continue;
        }
        d.khz[d.rows] = khz;
        d.index[d.rows++] = uint8_t(i);
    }
    d.first = read(0x320);
    bool known = boost;
    d.current = boost && d.rows ? d.rows - 1 : 0;
    for (unsigned r = 0; r < d.rows; ++r) {
        if (d.index[r] == d.first) {
            d.current = r;
            known = true;
        }
    }
    d.usable = d.rows >= 2 && known;
    d.why = d.usable ? "ok" : d.rows < 2 ? "too few rows" : "start row unknown";
    return d.usable;
}

// A TSENS v2 status word: bit 21 valid, 11:0 a tenth of a degree.
inline bool temperature(uint32_t raw, int *tenths)
{
    int value = int(raw & 0xfff);
    value = value & 0x800 ? value - 0x1000 : value;
    if (!(raw & (1u << 21)) || value < -400 || value > 1500) {
        return false;
    }
    *tenths = value;
    return true;
}
}   // namespace CpuSpeed
#endif
