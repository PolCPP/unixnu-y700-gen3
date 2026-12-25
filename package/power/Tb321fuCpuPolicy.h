// SPDX-License-Identifier: BSD-2-Clause-Patent
// How fast the cores should be allowed to run. Plain functions, nothing here touches hardware (par/clocks/tests/cpu_policy.cpp).
//
// What the logs of 83 starts say: with all its cores at rest the chip already runs a domain at its lowest step by itself, whatever is asked for. So
// a lower request saves nothing on a resting tablet. It saves while a little work goes on: the same work at a lower voltage. And the old governor
// failed because it asked for the lowest steps (364 to 499 MHz), looked only every 100 ms and took steps away for heat. Hence:
//  - never below a domain's "knee", from which on a step more costs more energy for the same work; found in the chip's own table of voltages
//  - all the way up at once for a finger, for pictures that keep coming, and for a core that is full for three looks (24 ms)
//  - down only after a while of calm; heat is left to the chip, which slows down by itself
#ifndef TB321FU_CPU_POLICY_H
#define TB321FU_CPU_POLICY_H
#include <stdint.h>

namespace TbCpu {
constexpr unsigned kDomains = 4, kRows = 40;
struct Table {
    unsigned rows = 0;                          // only up to the step found at the start: never more than that is asked for
    uint32_t khz[kRows] = {}, mv[kRows] = {};   // mv 0: not known
};
// Without voltages: what a TB710FU with the same chip runs at in rest without a visible loss (limingerf's Tb710fuPowerPolicy.h).
constexpr uint32_t kKneeKhz[kDomains] = {1459200, 1920000, 2169600, 1920000};
constexpr uint32_t kLeastKhz = 1200000, kDarkKhz = 1000000;    // neither the knee nor a dark panel goes below
constexpr uint32_t kFull = 800, kCalmMs = 120, kFullLooks = 3;

inline unsigned atLeast(const Table &t, uint32_t khz)
{
    unsigned r = 0;
    while (r + 1 < t.rows && t.khz[r] < khz) ++r;
    return r;
}

// The highest step whose voltage is still within a twelfth of the lowest usable one: up to there more speed costs next to nothing per unit of work
// (energy goes with the voltage's square), above it more and more.
inline unsigned knee(const Table &t, unsigned domain)
{
    const unsigned least = atLeast(t, kLeastKhz);
    if (!t.rows || !t.mv[least]) return atLeast(t, kKneeKhz[domain]);
    unsigned r = least;
    while (r + 1 < t.rows && t.mv[r + 1] && t.mv[r + 1] * 12 <= t.mv[least] * 13) ++r;
    const unsigned known = atLeast(t, kKneeKhz[domain]);
    return r > known ? r : known;               // the tested one is the least while the panel is lit
}

struct Look {
    uint32_t busy;                              // per mille, the busiest core of the domain
    uint32_t khz;                               // what the domain ran at
    bool lit, touched, moving;
    uint32_t ms;
};

// When to look again, in ms.
inline uint32_t again(const uint32_t busy[kDomains], bool lit, bool hurry)
{
    return hurry || busy[0] >= 400 || busy[1] >= 150 || busy[2] >= 150 || busy[3] >= 150 ? 8 : lit ? 16 : 40;
}

class Governor {
    unsigned row_ = 0, full_ = 0, most_ = 0;
    uint32_t calm_ = 0;

    unsigned wanted(const Table &t, unsigned knee, const Look &l, bool saving)
    {
        const unsigned top = t.rows - 1;
        if (l.touched) return top;
        if (l.moving && !saving) return top;    // the compositor needs 7 to 13 ms of a 16.7 ms picture at full speed: no room for less
        full_ = l.busy >= kFull ? full_ + 1 : 0;
        if (full_ >= kFullLooks) return full_ = kFullLooks, top;
        const unsigned low = l.lit ? knee : atLeast(t, kDarkKhz);
        const uint32_t need = uint32_t(uint64_t(l.khz) * l.busy / 1000 * (l.moving ? 17 : 14) / 10);
        const unsigned row = atLeast(t, need);
        // One full look alone says only that something ran: a third more, the rest when it goes on.
        const unsigned more = l.busy >= kFull ? atLeast(t, l.khz + l.khz / 3) : 0;
        const unsigned r = row > more ? row : more;
        return r > low ? r : low;
    }

public:
    void reset(unsigned row) { row_ = row, full_ = most_ = 0, calm_ = 0; }
    unsigned row() const { return row_; }
    unsigned next(const Table &t, unsigned knee, const Look &l, bool saving)
    {
        const unsigned want = wanted(t, knee, l, saving);
        if (want >= row_) return most_ = 0, calm_ = 0, row_ = want;
        most_ = want > most_ ? want : most_;
        calm_ += l.ms;
        if (calm_ >= kCalmMs) row_ = most_, most_ = 0, calm_ = 0;
        return row_;
    }
};
}   // namespace TbCpu
#endif
