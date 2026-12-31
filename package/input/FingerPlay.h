// SPDX-License-Identifier: BSD-2-Clause-Patent
// Part of Pointer.cpp. Two threads, each made when it is first wanted:
//   beat  hands held fingers on once per picture (FingerBeat.h); on with `set beat 1` or tb-beat=1
//   play  the kernel's own finger for tests: message 'S' from the cable, at the rate the touch chip has. Sent step by step over the cable it moves only
//         57 to 60 times a second and by the computer's timing, so every second picture had nothing new to show (scroll test of 2026-12-31).
#include "FingerBeat.h"
#include "../power/Tb321fuTrace.h"

extern "C" void native_tb321fu_tasks_wait(void *event, uint64_t deadline);      // Tasks.c
extern "C" {
volatile uint32_t tb321fu_finger_beat;
}

static struct {
    IOLock *volatile lock;
    fingerbeat::Beat of[2];                      // the chip's fingers, the cable's
    volatile uint32_t held, made, ticks;
} fingers2;

static uint64_t fingerUs(void)
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000;
}

static bool samplePost(const fingerbeat::Sample &s, bool cable)
{
    struct native_finger all[fingerbeat::kMost];
    for (unsigned i = 0; i < s.count; ++i) {
        all[i] = {s.at[i].id, s.at[i].x, s.at[i].y};
    }
    return screenPost(all, s.count, cable);
}

__attribute__((noreturn)) static void beatThread(void *, wait_result_t)
{
    uint32_t seen = 0;
    for (;;) {
        if (fingers2.ticks == seen) {
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&fingers2.ticks), mach_absolute_time() + 24000000ull * 60);   // at most a minute (24 MHz): a wake just missed
        }
        seen = fingers2.ticks;
        IOLockLock(fingers2.lock);
        uint32_t held = 0;
        for (unsigned k = 0; k < 2; ++k) {
            fingerbeat::Sample out;
            if (fingers2.of[k].tick(fingerUs(), out)) {
                (void)samplePost(out, k != 0);
            }
            held += fingers2.of[k].waits();
        }
        fingers2.held = held;
        IOLockUnlock(fingers2.lock);
    }
}

// From the display's own thread, right after the compositor was told.
extern "C" void tb321fu_finger_tick(void)
{
    if (fingers2.held) {
        fingers2.ticks = fingers2.ticks + 1;
        thread_wakeup(reinterpret_cast<event_t>(const_cast<uint32_t *>(&fingers2.ticks)));
    }
}

static bool beatReady(void)
{
    if (__atomic_load_n(&fingers2.made, __ATOMIC_ACQUIRE) == 2) {
        return true;
    }
    uint32_t none = 0;
    if (!__atomic_compare_exchange_n(&fingers2.made, &none, 1u, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return false;                            // being made just now, or it could not be made
    }
    thread_t thread = nullptr;
    fingers2.lock = IOLockAlloc();
    if (!fingers2.lock || kernel_thread_start(beatThread, nullptr, &thread) != KERN_SUCCESS) {
        return false;
    }
    thread_deallocate(thread);
    __atomic_store_n(&fingers2.made, 2u, __ATOMIC_RELEASE);
    return true;
}

// Every finger of the chip, and those played here. Once the threads are there, all go through the lock, so that switching never swaps two reports.
static bool fingerPost(const struct native_finger *fingers, unsigned count, bool cable)
{
    if (__probable(!tb321fu_finger_beat && fingers2.made != 2)) {
        return screenPost(fingers, count, cable);
    }
    if (!beatReady()) {
        return screenPost(fingers, count, cable);
    }
    fingerbeat::Sample now = {}, out[2];
    now.us = fingerUs();
    now.count = count > fingerbeat::kMost ? fingerbeat::kMost : count;
    for (unsigned i = 0; i < now.count; ++i) {
        now.at[i] = {fingers[i].id, fingers[i].x, fingers[i].y};
    }
    bool good = true;
    IOLockLock(fingers2.lock);
    const unsigned n = fingers2.of[cable].report(now, out);
    for (unsigned i = 0; i < n; ++i) {
        good = samplePost(out[i], cable) && good;
    }
    if (!n && !tb321fu_finger_beat) {            // switched off while a finger moves: as it comes
        fingerbeat::Sample here;
        (void)fingers2.of[cable].tick(0, here);
        good = samplePost(now, cable);
    }
    fingers2.held = fingers2.of[0].waits() + fingers2.of[1].waits();
    IOLockUnlock(fingers2.lock);
    return good;
}

extern "C" bool native_screen_post(const struct native_finger *fingers, unsigned count)
{
    return fingerPost(fingers, count, false);
}

// x, y, to x, to y (0 to 32767 on the upright panel), ms, reports a second, fingers (1 to 3, side by side)
static struct {
    volatile uint32_t asked, made;
    volatile uint16_t v[5];
    volatile uint8_t rate, count;
} play;

__attribute__((noreturn)) static void playThread(void *, wait_result_t)
{
    uint32_t seen = 0;
    for (;;) {
        if (play.asked == seen) {
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&play.asked), mach_absolute_time() + 24000000ull * 60);
            if (play.asked == seen) {
                continue;
            }
        }
        seen = play.asked;
        const int x = play.v[0], y = play.v[1], x2 = play.v[2], y2 = play.v[3];
        const unsigned ms = play.v[4], rate = play.rate, count = play.count, steps = ms * rate / 1000 ? ms * rate / 1000 : 1;
        uint64_t step = 0;
        nanoseconds_to_absolutetime(1000000000ull / rate, &step);
        const uint64_t began = mach_absolute_time();
        tb321fu_trace(kTraceSwipe, rate | uint64_t(ms) << 8);
        for (unsigned n = 0; n <= steps; ++n) {
            struct native_finger all[3];
            for (unsigned k = 0; k < count; ++k) {
                const int px = x + (x2 - x) * int(n) / int(steps) + int(k) * 3277, py = y + (y2 - y) * int(n) / int(steps);
                all[k] = {int(k) + 101, (px > 0x7fff ? 0x7fff : px) * (kNativeTouchWidth - 1) / 0x7fff, py * (kNativeTouchHeight - 1) / 0x7fff};
            }
            (void)fingerPost(all, count, true);
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&play.made), began + (n + 1) * step);
        }
        (void)fingerPost(nullptr, 0, true);
        tb321fu_trace(kTraceSwipe, 0);
    }
}

static bool playAsk(const uint8_t *body)
{
    const unsigned ms = unsigned(body[8] | body[9] << 8), rate = body[10], count = body[11];
    if (ms < 20 || ms > 5000 || rate < 30 || rate > 250 || !count || count > 3) {
        return false;
    }
    for (unsigned n = 0; n < 5; ++n) {
        const unsigned value = unsigned(body[2 * n] | body[2 * n + 1] << 8);
        play.v[n] = uint16_t(n < 4 && value > 0x7fff ? 0x7fff : value);
    }
    play.rate = uint8_t(rate);
    play.count = uint8_t(count);
    __atomic_store_n(&play.asked, play.asked + 1, __ATOMIC_RELEASE);
    if (!play.made) {
        play.made = 1;                           // only the console's thread comes here
        thread_t thread = nullptr;
        if (kernel_thread_start(playThread, nullptr, &thread) != KERN_SUCCESS) {
            play.made = 0;
            return false;
        }
        thread_deallocate(thread);
    }
    thread_wakeup(reinterpret_cast<event_t>(const_cast<uint32_t *>(&play.asked)));
    return true;
}
