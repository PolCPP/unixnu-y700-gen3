// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the power button means, apart from the hardware so that tests/wakepress/run.sh can run it. A press with the screen dark is a wish for the
// screen, kept until the screen is on: also when the system was on its way into sleep, in a dark wake, or when nobody could tell what woke it.
#ifndef TB321FU_POWER_KEY_H
#define TB321FU_POWER_KEY_H
#include <stdint.h>

// The button's own record says that something happened (one bit for both ways), its level says how it is now.
struct PowerKey {
    enum Edge {None, Pressed, Released, Missed};     // Missed: down and up again before anybody looked
    bool down = false;
    Edge step(int now)                               // called when something happened; now: 1 down, 0 up, -1 not readable
    {
        const bool is = now < 0 ? !down : now != 0;
        if (is == down) return Missed;
        down = is;
        return is ? Pressed : Released;
    }
};

// The thread's side of a wish: ask macOS, ask again, stop when the screen is on, give up after a while (a tablet that cannot light must be able to sleep).
struct ScreenWish {
    enum Act {Nothing, Ask, Done, GiveUp};
    static constexpr uint64_t kAgainMs = 1500, kMostMs = 20000;
    uint64_t asked = 0;
    uint32_t asks = 0;
    void begin() { asks = 0; }
    Act step(bool dark, uint64_t since, uint64_t ms)
    {
        if (!dark && asks) return Done;
        if (ms >= since && ms - since >= kMostMs) return GiveUp;
        if (asks && ms - asked < kAgainMs) return Nothing;
        asked = ms;
        ++asks;
        return Ask;
    }
};

// How often something happens in a minute: shows a thread or a line that never rests.
struct PerMinute {
    uint64_t minute = 0;
    uint32_t now = 0, before = 0, most = 0;
    void roll(uint64_t ms)
    {
        if (const uint64_t m = ms / 60000; m != minute) {
            before = m == minute + 1 ? now : 0;
            now = 0;
            minute = m;
        }
    }
    uint32_t one(uint64_t ms)
    {
        roll(ms);
        if (++now > most) most = now;
        return now;
    }
};
#endif
