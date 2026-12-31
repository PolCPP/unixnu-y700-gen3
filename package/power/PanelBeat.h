// SPDX-License-Identifier: BSD-2-Clause-Patent
// When the panel's pictures begin, worked out from the moments the driver saw a new one on the screen. The driver has a tick of its own, but sends it only while
// a program is registered for it, and macOS never registers (its compositor paces itself; "panel ticks 0" in every log). The driver looks every 0.25 ms, so a
// moment seen is 0 to 0.5 ms late and never early: early ones pull the clock hard, late ones softly, and it settles about 0.1 ms after the true edge.
// No hardware here: tests/panelbeat.cpp.
#ifndef TB321FU_PANEL_BEAT_H
#define TB321FU_PANEL_BEAT_H
#include <stdint.h>

namespace panel_beat {
class Clock {
    uint64_t nominal_ = 0, last_ = 0, anchor_ = 0, count_ = 0;
    volatile uint64_t edge_ = 0, period_ = 0;                   // ns; one writer, and a reader that meets both halfway is off by less than a picture's thousandth

public:
    void rate(uint32_t hz)
    {
        const uint64_t one = hz ? 1000000000ull / hz : 0;
        if (one == nominal_) return;
        nominal_ = one;
        period_ = one;
        edge_ = 0;
        last_ = 0;
        anchor_ = 0;
    }
    bool runs() const { return edge_ != 0; }
    uint64_t period() const { return period_; }
    // A picture was seen on the screen at `ns`. The same or an older one again changes nothing.
    void seen(uint64_t ns)
    {
        if (!nominal_ || ns <= last_) return;
        const uint64_t T = period_, edge = edge_;
        // After a long pause nobody knows how many refreshes it was: the length stays, the phase is taken anew.
        if (!edge || ns - last_ > 5000000000ull || (count_ < 240 && ns - last_ > 50 * T)) {
            edge_ = ns;
            last_ = ns;
            anchor_ = ns;
            count_ = 0;
            return;
        }
        last_ = ns;
        const uint64_t n = ns > edge ? (ns - edge + T / 2) / T : 0, due = edge + n * T;
        const int64_t off = int64_t(ns - due);
        edge_ = uint64_t(int64_t(due) + (off < 0 ? off / 2 : off / 32));
        count_ += n;
        if (count_ >= 240) {                                    // two seconds: 0.5 ms of doubt over so many pictures is 2 us
            const uint64_t one = (ns - anchor_) / count_;
            if (one > nominal_ - nominal_ / 32 && one < nominal_ + nominal_ / 32) period_ = one;
            if (count_ >= 24000) {
                count_ = 240;                                   // the length found so far counts for two seconds of the next stretch
                anchor_ = ns - 240 * period_;
            }
        }
    }
    // The first picture that begins after `ns`; before any was seen, at the nominal rate from no particular moment.
    uint64_t after(uint64_t ns) const
    {
        const uint64_t T = period_, edge = edge_;
        if (!T) return 0;
        if (!edge) return ns - ns % T + T;
        return ns < edge ? edge - (edge - ns - 1) / T * T : edge + ((ns - edge) / T + 1) * T;
    }
};
}
#endif
