// SPDX-License-Identifier: BSD-2-Clause-Patent
// The charge limit while the tablet sleeps: when to look at the battery again, and whether charging rests already as it falls asleep. A look is a wake in
// the dark by the processor's timer: the battery's thread reads, Tb321fuChargeLimit.h decides, macOS goes back to sleep. Nothing of the kernel in here,
// so tests/chargewatch.cpp runs the same code against a made-up battery.
//
// What is told by the clock or by a current only chooses when to look; what is done then follows the level read there. A wrong clock costs looks or lets
// the level pass the limit until the next one; it never keeps a battery from charging.
#ifndef TB321FU_CHARGE_WATCH_H
#define TB321FU_CHARGE_WATCH_H
#include "Tb321fuChargeLimit.h"

namespace tb321fu_charge {

// kern.tb321fu_charge_watch
enum Way : uint32_t {
    kNone,                                                       // a limit not reached yet is not watched in a sleep
    kLooks,                                                      // looks while the charger is in; without it charging rests already where it would not start awake
    kWord,                                                       // the same, and without the charger a word of the battery's processor (plugged in) is a look too
};
constexpr bool validWay(uint32_t way) { return way <= kWord; }
enum Ended : uint32_t { kOther, kByLook, kByWord };              // what ended the last sleep

// One reading. Level per 10000; charge and full in uAh; current in uA, positive: it leaves the battery; at in ms, running on in a sleep.
struct Level { bool good, online; int level; int64_t charge, full, current; uint64_t at; };
struct Plan { bool rest; uint32_t look; bool word; };            // charging rests; seconds until the next look, 0 none; the processor's word counts

struct Watch {
    static constexpr int64_t kFastest = 5500000, kSlowest = 300000, kAbsurd = 10000000;   // uA into the battery; 4.9 A is the most seen in a sleep
    static constexpr int64_t kSmallest = 6000000;                // uAh, when the battery does not tell its size
    static constexpr uint32_t kGap = 60, kBlindGap = 600, kLongest = 3600;                // s: no two looks closer; without a reading; while it charges
    static constexpr uint32_t kRestGap = 1800, kRestCable = 4 * 3600, kRestBattery = 12 * 3600;
    static constexpr int kNear = 100;                            // so little below the limit it rests at once
    static constexpr unsigned kStrays = 3, kWords = 20, kEarly = 12, kLooksMost = 60;
    static constexpr uint32_t kSoon = 1200;                      // s: a look sooner than this counts towards the brake
    static constexpr uint64_t kStaleMs = 30000;

    int64_t learned = 0;                                         // uA into the battery over the last sleep with this charger, 0 not known
    unsigned looks = 0, soon = 0, early = 0, strays = 0, words = 0;   // since the screen was on last. soon: looks soon after falling asleep; early: long
                                                                 // before the time asked for; strays: words in a row and the cable as before
    uint32_t asked = 0;                                          // the last plan's look, and when it was made
    uint64_t planned = 0;
    bool rested = false;                                         // charging rested in the last sleep
    Level before = {};
    uint32_t sleeps = 0;

    void full() { looks = soon = early = strays = words = 0; }
    void woke(Ended by, uint64_t nowMs) {
        if (by == kByLook) {
            const uint64_t s = nowMs > planned ? (nowMs - planned) / 1000 : 0;
            ++looks;
            if (asked < kSoon || s < kSoon) ++soon;
            if (s < asked / 4) ++early;
        }
        if (by == kByWord) ++strays, ++words;
    }
    // Whatever goes wrong, looks become rare: a night has a few, not one a minute.
    uint32_t gap() const { return looks >= kLooksMost || soon >= 20 ? kLongest : soon >= 10 ? 600 : kGap; }

    // Every round's reading, awake or in a look.
    void read(const Level &now, uint32_t count) {
        if (!now.good) return;
        if (before.good && count != sleeps) {
            const uint64_t ms = now.at > before.at ? now.at - before.at : 0;
            if (before.online != now.online) strays = 0;
            if (rested || !before.online) learned = 0;           // nothing was learned, and the charger may be another
            else if (now.online && ms >= 30000 && ms < 48 * 3600000ULL) learned = within((now.charge - before.charge) * 3600000 / static_cast<int64_t>(ms), kSlowest, kAbsurd);
        }
        if (!now.online) learned = 0;
        before = now;
        sleeps = count;
    }

    // On the way into every sleep, also out of a look. hold: what the rules say.
    Plan plan(uint32_t way, const Wishes &w, Hold hold, const Level &l, uint64_t nowMs) {
        const uint32_t limit = inForce(w);
        Plan p = {hold != kCharge, 0, false};
        if (way && w.keepAsleep && (limit || p.rest)) {
            if (!l.good || nowMs < l.at || nowMs - l.at > kStaleMs) p.look = larger(gap(), kBlindGap);
            else if (p.rest || (limit && near(l, static_cast<int>(limit)))) p = {true, restLook(l, hold == kBypass ? kAsleepLeast : static_cast<int>(limit) - kLimitGap), false};
            else if (l.online) p.look = larger(gap(), smaller(fill(l, static_cast<int>(limit), rate(l)), kLongest));
            else p.word = way == kWord && strays < kStrays && words < kWords;
        }
        if (early >= kEarly) p.look = 0;                         // a timer that ends every sleep at once: as without looks
        rested = p.rest;
        asked = p.look;
        planned = nowMs;
        return p;
    }

private:
    static constexpr int64_t within(int64_t v, int64_t least, int64_t most) { return v < least ? least : v > most ? most : v; }
    static constexpr uint32_t larger(uint32_t a, uint32_t b) { return a > b ? a : b; }
    static constexpr uint32_t smaller(uint32_t a, uint32_t b) { return a < b ? a : b; }
    static constexpr int missing(const Level &l, int limit) { return limit * 100 - 50 - l.level; }   // the percentage is rounded: 79.5 is 80
    static int64_t size(const Level &l) { return l.full >= 1000000 && l.full <= 20000000 ? l.full : kSmallest; }
    // Awake the tablet takes its share of the charger, asleep the battery gets all: what was measured awake is only a lower bound.
    int64_t rate(const Level &l) const {
        const int64_t now = -l.current, known = learned > now ? learned : now;
        return within((learned || now > kFastest ? known * 115 / 100 : kFastest), kSlowest, kAbsurd);
    }
    static uint32_t fill(const Level &l, int limit, int64_t rate) {
        const int64_t units = missing(l, limit);
        return units <= 0 ? 0 : static_cast<uint32_t>(units * (size(l) / 10000) * 3600 / rate);
    }
    // With the charger: so close that the shortest sleep would pass the limit. Without: where the rules let a pause go on (kLimitGap), so nothing is
    // lost if the charger comes, and it cannot pass the limit.
    bool near(const Level &l, int limit) const {
        if (!l.online) return (l.level + 50) / 100 > limit - kLimitGap + 1;
        const int64_t step = rate(l) * gap() / 3600 / (size(l) / 10000);
        return missing(l, limit) <= within(step, kNear, (kLimitGap - 1) * 100);
    }
    // A rest must end when the battery has gone down, for it stays also over a cable that went and came. 1.5 % an hour to where charging starts again (it
    // uses 1.3), and 8 % an hour, more than it ever used, to 20 %. With the charger in it does not go down at all until somebody pulls it.
    uint32_t restLook(const Level &l, int floor) const {
        const int64_t down = (l.level - floor * 100 - 49) * 24LL, start = l.online && down < 7200 ? 7200 : down, flat = (l.level - kAsleepLeast * 100) * 9LL / 2;
        const int64_t s = floor == kAsleepLeast || flat < start ? flat : start;
        return larger(gap(), static_cast<uint32_t>(within(s, kRestGap, l.online ? kRestCable : kRestBattery)));
    }
};

}  // namespace tb321fu_charge
#endif
