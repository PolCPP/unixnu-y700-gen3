// SPDX-License-Identifier: BSD-2-Clause-Patent
// kern.tb321fu_ipi_auto: 1 lets the cores call each other by SGI without anybody switching it, 0 (as at every start) not. Tb321fuIpiAuto.h decides,
// this file has the lock, the clock and the thread. Off, there is neither thread nor lock, and the notices of a sleep return at once.
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <stdbool.h>
#include "Tb321fuExtras.h"
#include "Tb321fuIpiAuto.h"

#ifndef TB_IPI_AUTO_MS                  // the host test has less time
#define TB_IPI_AUTO_MS(ms) (ms)
#endif

extern int armcpu_ipi_control(uint32_t what), armcpu_ipi_is_on(void), armcpu_ipi_struck(void);

static struct tb_ipi_auto gAuto;
static IOLock *volatile gLock;
static bool gThread;

static uint64_t
ticks(uint32_t ms)
{
    uint64_t value;
    clock_interval_to_absolutetime_interval(ms, NSEC_PER_MSEC, &value);
    return value;
}

static IOLock *
lock(bool make)
{
    IOLock *l = __atomic_load_n(&gLock, __ATOMIC_ACQUIRE);
    if (l == NULL && make && (l = IOLockAlloc()) != NULL) {
        IOLock *none = NULL;
        if (!__atomic_compare_exchange_n(&gLock, &none, l, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            IOLockFree(l);
            l = none;
        }
    }
    if (l != NULL) {
        IOLockLock(l);
    }
    return l;
}

static void
keeper(void *arg, wait_result_t reason)
{
#pragma unused(arg, reason)
    struct tb_ipi_auto *a = &gAuto;
    IOLock *l = lock(false);
    thread_set_thread_name(current_thread(), "tb321fu-ipi-auto");
    for (;;) {
        const int todo = tb_ipi_auto_step(a, armcpu_ipi_struck(), mach_absolute_time());
        if (todo == kIpiDoProbe) {
            const uint32_t turn = a->turn;
            IOLockUnlock(l);
            const int answer = armcpu_ipi_control(2);
            IOLockLock(l);
            if (tb_ipi_auto_probed(a, turn, answer, armcpu_ipi_struck(), mach_absolute_time())) {
                tb_ipi_auto_switched(a, armcpu_ipi_control(1), mach_absolute_time());
            }
            if (a->turn == turn) {
                printf("tb321fu ipi auto: probe %d, now %s\n", answer, a->state == kIpiAutoOn ? "on" : a->due ? "waiting" : "off");
            }
        } else if (todo == kIpiDoWait) {
            (void)IOLockSleepDeadline(l, a, a->due, THREAD_UNINT);
        } else {
            (void)IOLockSleep(l, a, THREAD_UNINT);
        }
    }
}

// 0; -1 a strike since the start; -12 no memory. When 0 was set, nothing goes by SGI any more on return, and nothing here switches it on again.
int
tb321fu_ipi_auto_set(int on)
{
    IOLock *l = lock(on != 0);
    if (l == NULL) {
        return on ? -12 : armcpu_ipi_control(0);
    }
    int answer = 0;
    if (on && !gThread) {
        thread_t thread = THREAD_NULL;
        gAuto.rest = ticks(TB_IPI_AUTO_MS(10000));
        gAuto.again = ticks(TB_IPI_AUTO_MS(5000));
        if (kernel_thread_start(keeper, NULL, &thread) == KERN_SUCCESS) {
            thread_deallocate(thread);
            gThread = true;
        } else {
            answer = -12;
        }
    }
    if (answer == 0) {
        answer = tb_ipi_auto_set(&gAuto, on, armcpu_ipi_struck(), armcpu_ipi_is_on(), mach_absolute_time());
    }
    if (!on) {
        answer = armcpu_ipi_control(0);
    }
    IOLockWakeup(l, &gAuto, false);
    IOLockUnlock(l);
    return answer;
}

// From macOS's notices (Tb321fuSleep.cpp): a sleep begins; a full wake, or the sleep was called off.
void
tb321fu_ipi_auto_power(bool awake)
{
    IOLock *l = lock(false);
    if (l == NULL) {
        return;
    }
    if (awake) {
        tb_ipi_auto_wake(&gAuto, armcpu_ipi_is_on(), mach_absolute_time());
    } else {
        tb_ipi_auto_sleep(&gAuto, mach_absolute_time());
    }
    IOLockWakeup(l, &gAuto, false);
    IOLockUnlock(l);
}

// 0 off, 1 wanted, 2 wanted, but there was a strike.
int
tb321fu_ipi_auto_get(void)
{
    return !__atomic_load_n(&gAuto.wanted, __ATOMIC_RELAXED) ? 0 : armcpu_ipi_struck() ? 2 : 1;
}

unsigned
tb321fu_ipi_auto_row(char *row, unsigned size)
{
    static const char *const names[] = {"off", "waits", "probes", "on", "sleeps", "gaveup", "struck", "cannot"};
    struct tb_ipi_auto a = {.wanted = 0};
    uint64_t now = mach_absolute_time(), on, due;
    const int struck = armcpu_ipi_struck();
    IOLock *l = lock(false);
    if (l != NULL) {
        a = gAuto;
        now = mach_absolute_time();
        IOLockUnlock(l);
    }
    const uint32_t state = a.wanted && struck ? kIpiAutoStruck : a.state;
    absolutetime_to_nanoseconds(a.onFor + (state == kIpiAutoOn ? now - a.onSince : 0), &on);
    absolutetime_to_nanoseconds(a.due > now ? a.due - now : 0, &due);
    const int length = snprintf(row, size, "auto wanted=%u state=%s sets=%u probes=%u ons=%u refused=%u gaveup=%u struck=%d sleeps=%u wakes=%u on_s=%llu last=%d next_ms=%llu\n",
        a.wanted, names[state], a.sets, a.probes, a.ons, a.refused, a.gaveUp, struck, a.sleeps, a.wakes, on / NSEC_PER_SEC, a.answer, due / NSEC_PER_MSEC);
    return length < 0 ? 0 : (unsigned)length < size ? (unsigned)length : size - 1;
}
