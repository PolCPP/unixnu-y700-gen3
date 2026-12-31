// SPDX-License-Identifier: BSD-2-Clause-Patent
// The touch chip reports 120 times a second by its own clock, the panel shows 120 pictures a second by another. Now and then a picture finds no new
// place and the next one two, and a list under the finger jerks. So a moving finger's places are held and handed on once per picture, for one and the
// same moment before it: between the last two reports, or a little beyond the newest (the idea and the 5, 2, 20 and 8 ms are Android's, see
// "resampling" in its InputConsumer; the code is new). A finger that comes or leaves is handed on at once. No hardware here: tests/fingerbeat.cpp.
#ifndef TB321FU_FINGER_BEAT_H
#define TB321FU_FINGER_BEAT_H
#include <stdint.h>

namespace fingerbeat {
constexpr unsigned kMost = 10;
constexpr uint64_t kLagUs = 5000, kLeastUs = 2000, kMostUs = 20000, kAheadUs = 8000, kNoTickUs = 25000;

struct Place { int id, x, y; };
struct Sample { uint64_t us; unsigned count; Place at[kMost]; };

class Beat {
    Sample before_ = {}, newest_ = {};
    bool two_ = false, held_ = false;
    uint64_t tick_ = 0;

    static bool same(const Sample &a, const Sample &b)
    {
        if (a.count != b.count) return false;
        for (unsigned i = 0; i < a.count; ++i) if (a.at[i].id != b.at[i].id) return false;
        return true;
    }

public:
    // A report of the chip: how many of `out` to hand on now (0 to 2).
    unsigned report(const Sample &now, Sample out[2])
    {
        if (now.count && same(now, newest_) && tick_ && now.us - tick_ < kNoTickUs) {
            before_ = newest_, newest_ = now, two_ = held_ = true;
            return 0;
        }
        unsigned n = 0;
        if (held_ && newest_.count) out[n++] = newest_;         // a finger leaves from where it really was last
        out[n++] = now;
        newest_ = now, two_ = held_ = false;
        return n;
    }
    // A picture begins: what to hand on for it.
    bool tick(uint64_t us, Sample &out)
    {
        tick_ = us;
        if (!newest_.count || !two_ || us - newest_.us > kMostUs) {
            const bool owed = held_;
            held_ = false, out = newest_;
            return owed;
        }
        const uint64_t span = newest_.us - before_.us, wanted = us - kLagUs;
        out = newest_, held_ = false;
        if (span < kLeastUs || span > kMostUs) return true;
        int64_t late = int64_t(wanted - newest_.us);            // below 0: between the two
        const int64_t most = int64_t(span / 2 < kAheadUs ? span / 2 : kAheadUs);
        late = late > most ? most : late < -int64_t(span) ? -int64_t(span) : late;
        for (unsigned i = 0; i < out.count; ++i) {
            out.at[i].x += int((int64_t(newest_.at[i].x) - before_.at[i].x) * late / int64_t(span));
            out.at[i].y += int((int64_t(newest_.at[i].y) - before_.at[i].y) * late / int64_t(span));
        }
        out.us = us;
        held_ = late < 0;                                       // the true last place is still owed if the finger leaves now
        return true;
    }
    bool waits() const { return newest_.count != 0; }
};
}
#endif
