// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the cover's magnet means, apart from the hardware so that tests/cover-test.cpp can run it: closing the cover sends the tablet to
// sleep once, opening it wakes it. Only a change counts. A magnet that stays near, at the start or after a wake by the button, does nothing.
#ifndef TB321FU_COVER_LOGIC_H
#define TB321FU_COVER_LOGIC_H
#include <stdint.h>

struct CoverLogic {
    enum Act {Nothing, Sleep, Wake, Paused};
    static constexpr uint32_t kSteadyMs = 150;       // the level must hold that long to count
    static constexpr uint32_t kGraceMs = 800;        // and the cover stay closed that much longer before the tablet sleeps
    static constexpr uint32_t kMost = 4, kWithinMs = 60000, kPauseMs = 300000;   // more sleeps than that in a minute: a loop, stop for a while

    int level = -1, seen = -1;                       // the level that counts; the last one read
    uint64_t seenAt = 0, sleepAt = 0, pausedTill = 0;
    uint64_t sleeps[kMost] = {};
    uint32_t next = 0;

    // The level now is where things start from, without a word: at the start and after every system sleep.
    void rebase(int closed)
    {
        level = seen = closed;
        sleepAt = 0;
    }
    bool busy() const {return seen != level || sleepAt;}   // ask again soon
    Act step(int closed, uint64_t ms)
    {
        if (level < 0) {
            rebase(closed);
            return Nothing;
        }
        if (closed != seen) {
            seen = closed;
            seenAt = ms;
        }
        if (seen != level && ms - seenAt >= kSteadyMs) {
            level = seen;
            sleepAt = level ? ms + kGraceMs : 0;
            if (!level) {
                return Wake;
            }
        }
        if (!sleepAt || ms < sleepAt || seen != 1) {
            return Nothing;
        }
        sleepAt = 0;
        if (ms < pausedTill) {
            return Nothing;
        }
        if (sleeps[next] && ms - sleeps[next] < kWithinMs) {
            pausedTill = ms + kPauseMs;
            return Paused;
        }
        sleeps[next] = ms ? ms : 1;
        next = (next + 1) % kMost;
        return Sleep;
    }
};

// The same while the system sleeps, the boot core alone: true once a cover that was closed for a moment is open.
struct CoverSleep {
    static constexpr uint32_t kClosedMs = 400;
    int closed = 0;
    uint64_t since = 0;
    void begin(int now, uint64_t ms)
    {
        closed = now;
        since = now && ms > kClosedMs ? ms - kClosedMs : ms;   // closed as the sleep began counts as closed long enough
    }
    bool step(int now, uint64_t ms)
    {
        if (now) {
            if (!closed) {
                closed = 1;
                since = ms;
            }
            return false;
        }
        const bool opened = closed && ms - since >= kClosedMs;
        closed = 0;
        return opened;
    }
};
#endif
