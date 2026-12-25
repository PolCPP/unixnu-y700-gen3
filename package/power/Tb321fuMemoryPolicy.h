// SPDX-License-Identifier: BSD-2-Clause-Patent
// How fast the memory (LPDDR5X), the system cache in front of it (LLCC) and the cache all cores share (L3) should run for what the
// processors do. Plain functions, nothing here touches hardware (par/clocks/tests/memory_policy.cpp). Every clock below stands in this tablet's
// device tree (qcom,memlat, ddr-freq-table, llcc-freq-table; tests/check-tables.py checks them: each step is the lowest rung that has what both groups want). Idea and shape after UniXNU-baldur's
// MemoryPolicy.h; the request's format is that of the vendor's SM8650 driver (dcvs_fp).
#ifndef TB321FU_MEMORY_POLICY_H
#define TB321FU_MEMORY_POLICY_H
#include <stddef.h>
#include <stdint.h>

namespace TbMemory {

struct Rung { uint32_t cache, memory; };                        // kHz; 0: no request
constexpr Rung kRungs[] = {{0, 0}, {300000, 547000}, {466000, 768000}, {466000, 1555000}, {600000, 2092000}, {806000, 2736000},
                           {933000, 3187000}, {933000, 3686000}, {1066000, 4224000}};
constexpr uint32_t kTop = sizeof kRungs / sizeof kRungs[0] - 1;
constexpr uint32_t kLeastRest = 3;                              // the display, storage and Wi-Fi live on the standing request too

// As the vendor's memlat: a core counts with its clock times the share of the time it works, "up to that many kHz this is enough".
struct Step { uint32_t khz, to; };
constexpr Step kBig[] = {{614400, 1}, {960000, 2}, {1190400, 3}, {1401600, 4}, {1920000, 5}, {2764800, 7}, {~0u, 8}};      // cpu 2 to 7
constexpr Step kSmall[] = {{902400, 1}, {1574400, 2}, {~0u, 4}};                                                         // cpu 0 and 1
constexpr Step kCompute[] = {{2131200, 1}, {~0u, 4}};           // much work, hardly any of it needs the memory
constexpr Step kBigL3[] = {{499200, 307200}, {614400, 499200}, {960000, 844800}, {1190400, 1036800}, {1401600, 1248000}, {1920000, 1440000},
                           {2572800, 1651200}, {2764800, 1843200}, {~0u, 2035200}};
constexpr Step kSmallL3[] = {{307200, 307200}, {460800, 384000}, {556800, 499200}, {787200, 729600}, {902400, 844800}, {1017600, 940800},
                             {1132800, 1036800}, {1248000, 1132800}, {1344000, 1248000}, {1574400, 1440000}, {1804800, 1555200},
                             {1920000, 1651200}, {2035200, 1843200}, {~0u, 2035200}};

template <size_t N> constexpr uint32_t at(const Step (&steps)[N], uint32_t khz)
{
    for (const Step &s : steps) if (khz <= s.khz) return s.to;
    return steps[N - 1].to;
}

constexpr uint32_t kUnknown = ~0u;
constexpr uint32_t kRests = 100000;                             // kHz of work; less asks for nothing
constexpr uint32_t kMisses = 400;                               // MB/s the processors read or write; a core that waits for single lines makes 350 and more
constexpr uint32_t kHoldMs = 100;

struct Look {
    uint32_t khz[4];                                            // work of the busiest core of each speed domain (0: cpu 0-1): its clock times its share
    uint32_t cores, all;                                        // MB/s: the processors into the system cache, everybody into the memory; or kUnknown
    bool lit, touched, moving;                                  // the panel; a finger just now; pictures keep coming
    uint32_t ms;                                                // since the look before
};

// Up at once; down only after kHoldMs of less, and then to the most that was wanted meanwhile.
class Falling {
    uint32_t now_ = 0, most_ = 0, calm_ = 0;

public:
    uint32_t now() const { return now_; }
    void reset(uint32_t to) { now_ = to, most_ = calm_ = 0; }
    uint32_t next(uint32_t want, uint32_t ms)
    {
        if (want >= now_) return most_ = calm_ = 0, now_ = want;
        most_ = want > most_ ? want : most_;
        calm_ += ms;
        if (calm_ >= kHoldMs) now_ = most_, most_ = calm_ = 0;
        return now_;
    }
};

inline uint32_t wantedRung(const Look &l)
{
    uint32_t want = !l.lit ? 0 : l.touched ? 5 : l.moving ? 4 : 0;
    const bool misses = l.cores == kUnknown || l.cores >= kMisses;
    for (unsigned d = 0; d < 4; ++d) {
        if (l.khz[d] < kRests) continue;
        const uint32_t r = !misses ? at(kCompute, l.khz[d]) : d ? at(kBig, l.khz[d]) : at(kSmall, l.khz[d]);
        want = r > want ? r : want;
    }
    if (l.all != kUnknown && l.all >= 2000)                     // at most two fifths of what the memory carries: 16 bytes a tick
        while (want < kTop && uint64_t(l.all) * 1000 * 5 > uint64_t(kRungs[want].memory) * 16 * 2) ++want;
    return !l.lit && want > 5 ? 5 : want;
}

// The memory's quick mode: bit 1 of the bus ACV beside bit 0, its plain "on" (acv.perf_mode_mask 2 in the vendor's interconnect driver for this
// chip). Android asks for it when a fast core waits for the memory (qcom,memlat ddrqos: cpu 2 to 6 above 1920 MHz of work, cpu 7 above 1402).
constexpr uint32_t kQuickFrom[4] = {~0u, 1920000, 1401600, 1920000}, kAcvOn = 1, kAcvQuick = 3;
inline bool wantedQuick(const Look &l)
{
    if (!l.lit || (l.cores != kUnknown && l.cores < kMisses)) return false;
    for (unsigned d = 0; d < 4; ++d) if (l.khz[d] > kQuickFrom[d]) return true;
    return false;
}

// The shared cache's clock in kHz. ~0u: as high as it was found.
inline uint32_t wantedL3(const Look &l)
{
    if (l.lit && (l.touched || l.moving)) return ~0u;
    uint32_t want = l.lit ? 1248000 : 499200;                   // a thread that starts on a resting tablet should not wait for a slow cache
    for (unsigned d = 0; d < 4; ++d) {
        const uint32_t k = l.khz[d] < kRests ? 0 : d ? at(kBigL3, l.khz[d]) : at(kSmallL3, l.khz[d]);
        want = k > want ? k : want;
    }
    return want;
}

// ---- what is sent ----

struct Bus { uint32_t address, unit, width; };                  // of the command database

constexpr uint32_t kCommit = 1u << 30, kValid = 1u << 29, kMost = 0x3fff;

// Committed, valid, no average, a peak in the bus's own unit, rounded down as the vendor does. 0 kHz takes the request back.
inline uint32_t vote(const Bus &bus, uint32_t khz)
{
    const uint32_t unit = bus.unit / 1000;
    if (!khz || !unit) return kCommit;
    uint64_t peak = uint64_t(khz) * bus.width / unit;
    peak = peak < 1 ? 1 : peak > kMost ? kMost : peak;
    return kCommit | kValid | uint32_t(peak);
}

inline uint32_t half(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
inline uint32_t word(const uint8_t *p) { return half(p) | half(p + 2) << 16; }

// The bus NAME in a copy of the command database (cmd-db): its address and the eight bytes that describe it. Only among the buses (slave 5).
inline bool find(const uint8_t *db, size_t bytes, const char *name, Bus *out, bool counted = true)
{
    if (bytes < 144 || word(db + 4) != 0x0c0330dbu) return false;
    uint8_t id[8] = {};
    for (unsigned i = 0; i < 8 && name[i]; ++i) id[i] = uint8_t(name[i]);
    for (unsigned s = 0; s < 8; ++s) {
        const uint8_t *slave = db + 8 + 16 * s;
        if (!half(slave)) break;
        if (half(slave) != 5) continue;
        const size_t heads = 144 + half(slave + 2), data = 144 + half(slave + 4), count = half(slave + 6);
        if (heads > bytes || 24 * count > bytes - heads) return false;
        for (size_t e = 0; e < count; ++e) {
            const uint8_t *entry = db + heads + 24 * e;
            bool same = true;
            for (unsigned i = 0; i < 8; ++i) same = same && entry[i] == id[i];
            if (!same) continue;
            const size_t from = data + half(entry + 22);
            if (half(entry + 20) != 8 || from > bytes || 8 > bytes - from) return false;
            *out = {word(entry + 16), word(db + from), half(db + from + 4)};
            return out->address && !(out->address & 3) && (!counted || (out->unit >= 1000 && out->width));       // ACV is only switched, not counted
        }
    }
    return false;
}

}   // namespace TbMemory
#endif
