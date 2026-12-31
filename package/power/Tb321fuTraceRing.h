// SPDX-License-Identifier: BSD-2-Clause-Patent
// Part of Tb321fuClocks.cpp: the ring of Tb321fuTrace.h, and "warm": the core the compositor lives on (7) is woken a little before the next picture
// begins and calculates until then. A core that has rested 3 ms or more starts at 477 MHz for 0.1 to 0.4 ms and with cold caches (note on the GPU's speed),
// and that time is the compositor's: it begins its work at the edge (recording of 2026-12-31). Only while pictures or fingers move; the thread is a lowly
// one, so a core with other work is left to it. The tick for this, for the fingers and for the recording is made here, from the pictures seen (PanelBeat.h).
#include "PanelBeat.h"
extern "C" {
extern volatile uint32_t native_legacy_vsync_hz;                // Display.cpp
volatile uint32_t tb321fu_trace_on;
void native_tb321fu_tasks_burst(uint64_t *since, uint32_t *waits);            // Tasks.c
uint64_t native_tb321fu_tasks_swap_time(int *pid);
void native_tb321fu_tasks_wait(void *event, uint64_t deadline);
void native_tb321fu_tasks_lowly(int cpu, int priority);
uint32_t native_tb321fu_tasks_spin(volatile uint32_t *count, uint32_t seen, uint64_t deadline);
}

namespace {
constexpr uint32_t kTraceEntries = 2048, kWarmMost = 50;        // 2048: more than a second of the busiest scene seen
constexpr uint64_t kTraceNs = 5000000000ull, kMovingNs = 60000000ull;
uint64_t (*gTrace)[2];                                          // time, then what << 56 | number & 255 << 48 | more
volatile uint32_t gTraceCount;
volatile uint64_t gTraceUntil;
struct { volatile uint32_t us100, ticks, parked, started, spins, met; volatile uint64_t tick, every; } gWarm;
struct { volatile uint32_t parked, made; volatile uint64_t moved; } gBeat;
panel_beat::Clock gPanel;

uint64_t ticksOf(uint64_t ns)
{
    uint64_t value = 0;
    nanoseconds_to_absolutetime(ns, &value);
    return value;
}

int traceSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request)
{
    static volatile uint32_t making;
    if (!__atomic_load_n(&gTrace, __ATOMIC_ACQUIRE) && !__atomic_exchange_n(&making, 1u, __ATOMIC_ACQ_REL)) {
        auto *ring = static_cast<uint64_t (*)[2]>(IOMallocData(sizeof(uint64_t[2]) * kTraceEntries));     // stays for good
        if (ring) bzero(ring, sizeof(uint64_t[2]) * kTraceEntries);
        __atomic_store_n(&gTrace, ring, __ATOMIC_RELEASE);
        if (!ring) __atomic_store_n(&making, 0u, __ATOMIC_RELEASE);
    }
    if (!__atomic_load_n(&gTrace, __ATOMIC_ACQUIRE)) return ENOMEM;
    __atomic_store_n(&gTraceUntil, mach_absolute_time() + ticksOf(kTraceNs), __ATOMIC_RELAXED);
    __atomic_store_n(&tb321fu_trace_on, 1u, __ATOMIC_RELEASE);
    mach_timebase_info_data_t base = {1, 1};
    clock_timebase_info(&base);
    int pid = 0;
    (void)native_tb321fu_tasks_swap_time(&pid);
    const uint32_t head[12] = {1, kTraceEntries, __atomic_load_n(&gTraceCount, __ATOMIC_ACQUIRE), uint32_t(pid), base.numer, base.denom,
                               gWarm.us100, tb321fu_finger_beat, gWarm.spins, gWarm.met, 0, 0};
    const int error = SYSCTL_OUT(request, head, sizeof head);
    return error ? error : SYSCTL_OUT(request, gTrace, sizeof(uint64_t[2]) * kTraceEntries);
}

void warmThread(void *, wait_result_t)
{
    native_tb321fu_tasks_lowly(7, 20);
    for (;;) {
        const uint64_t now = mach_absolute_time(), tick = gWarm.tick, every = gWarm.every, ahead = ticksOf(gWarm.us100 * 100000ull);
        if (!ahead || !every || now - tick > every * 3 || now - gBeat.moved > ticksOf(kMovingNs)) {
            __atomic_store_n(&gWarm.parked, 1u, __ATOMIC_SEQ_CST);        // a wake missed here comes again with the next picture
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&gWarm.parked), 0);
            continue;
        }
        const uint32_t seen = gWarm.ticks;
        uint64_t next = tick + every;
        while (next <= now) next += every;
        const uint64_t from = next - (ahead < every ? ahead : every);
        if (now < from) {
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&gWarm.started), from);              // nobody wakes this one: the time does
            continue;
        }
        gWarm.spins = gWarm.spins + 1;
        if (native_tb321fu_tasks_spin(&gWarm.ticks, seen, next + ticksOf(300000))) gWarm.met = gWarm.met + 1;
        else native_tb321fu_tasks_wait(const_cast<uint32_t *>(&gWarm.started), mach_absolute_time() + ticksOf(1000000));     // other work or no picture: not again at once
    }
}

void beatTick(void);
bool beatWanted(void) { return tb321fu_trace_on || tb321fu_finger_beat || gWarm.us100; }

// Every picture of the panel, a little after it began, while something moves and somebody wants to know.
void tickThread(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-panel-beat");
    thread_precedence_policy_data_t before = {63};              // after 0.2 ms the tick would be worth nothing
    thread_policy_set(current_thread(), THREAD_PRECEDENCE_POLICY, reinterpret_cast<thread_policy_t>(&before), THREAD_PRECEDENCE_POLICY_COUNT);
    for (;;) {
        const uint64_t now = mach_absolute_time(), moved = gBeat.moved;
        if (!beatWanted() || (now > moved && now - moved > ticksOf(kMovingNs))) {
            __atomic_store_n(&gBeat.parked, 1u, __ATOMIC_SEQ_CST);        // a wake missed here comes again with the next picture or finger
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&gBeat.parked), 0);
            continue;
        }
        uint64_t ns = 0;
        absolutetime_to_nanoseconds(now, &ns);
        const uint64_t next = gPanel.after(ns + 500000);        // the one just told is not told twice when the clock moves a little
        if (!next) {
            native_tb321fu_tasks_wait(const_cast<uint32_t *>(&gBeat.made), now + ticksOf(100000000));      // the display is not there yet
            continue;
        }
        native_tb321fu_tasks_wait(const_cast<uint32_t *>(&gBeat.made), ticksOf(next));                     // nobody wakes this one: the time does
        beatTick();
    }
}

// A picture or a finger; from any thread.
void beatMoved(uint64_t now)
{
    if (__builtin_expect(!beatWanted(), 1)) return;
    gBeat.moved = now;
    gPanel.rate(native_legacy_vsync_hz && native_legacy_vsync_hz <= 240 ? native_legacy_vsync_hz : 120);
    if (__builtin_expect(!gBeat.made, 0) && !__atomic_exchange_n(&gBeat.made, 1u, __ATOMIC_ACQ_REL)) {
        thread_t thread = nullptr;
        if (kernel_thread_start(tickThread, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
        else gBeat.made = 0;
    }
    if (gBeat.parked && __atomic_exchange_n(&gBeat.parked, 0u, __ATOMIC_SEQ_CST)) thread_wakeup(reinterpret_cast<event_t>(const_cast<uint32_t *>(&gBeat.parked)));
}
}

extern "C" void tb321fu_trace_add(uint32_t what, uint64_t more)
{
    uint64_t (*ring)[2] = __atomic_load_n(&gTrace, __ATOMIC_ACQUIRE);
    const uint64_t now = mach_absolute_time();
    if (!ring) return;
    if (now > __atomic_load_n(&gTraceUntil, __ATOMIC_RELAXED)) {
        __atomic_store_n(&tb321fu_trace_on, 0u, __ATOMIC_RELAXED);
        return;
    }
    const uint32_t n = __atomic_fetch_add(&gTraceCount, 1u, __ATOMIC_ACQ_REL);
    volatile uint64_t *at = ring[n % kTraceEntries];
    at[1] = 0;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    at[0] = now;
    __atomic_store_n(&at[1], uint64_t(what) << 56 | uint64_t(n & 255) << 48 | (more & 0xffffffffffffull), __ATOMIC_RELEASE);
}

namespace {
void beatTick(void)
{
    if (tb321fu_trace_on) {
        int pid = 0;
        uint64_t ns = 0;
        absolutetime_to_nanoseconds(native_tb321fu_tasks_swap_time(&pid), &ns);
        tb321fu_trace_add(kTraceTick, ns / 1000);
    }
    if (tb321fu_finger_beat) tb321fu_finger_tick();
    if (!gWarm.us100) return;
    const uint64_t now = mach_absolute_time();
    if (__builtin_expect(!gWarm.started, 0)) {                  // with the first moving pictures: all cores run by then
        gWarm.started = 1;                                      // only the tick's thread comes here
        thread_t thread = nullptr;
        if (kernel_thread_start(warmThread, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
    }
    gWarm.tick = now;
    gWarm.every = ticksOf(gPanel.period());
    __atomic_store_n(&gWarm.ticks, gWarm.ticks + 1, __ATOMIC_SEQ_CST);
    if (__atomic_exchange_n(&gWarm.parked, 0u, __ATOMIC_SEQ_CST)) thread_wakeup(reinterpret_cast<event_t>(const_cast<uint32_t *>(&gWarm.parked)));
}
}

extern "C" void tb321fu_beat_picture(void)
{
    beatMoved(mach_absolute_time());
    if (beatWanted()) {                                         // only the compositor's thread comes here; the last two pictures: the newest may not be on the screen yet
        for (uint32_t back = 2; back; --back) gPanel.seen(native_legacy_frames[(native_legacy_frames_seen - back) & 127][2] * 1000);
    }
    if (!tb321fu_trace_on) return;
    uint64_t since = 0, ns = 0;
    uint32_t waits = 0;
    native_tb321fu_tasks_burst(&since, &waits);
    absolutetime_to_nanoseconds(mach_absolute_time() - since, &ns);
    ns /= 1000;
    tb321fu_trace_add(kTraceArrival, (ns > 0xffffff ? 0xffffff : ns) | uint64_t(waits & 0xffff) << 24 | uint64_t(cpu_number() & 15) << 40);
}

extern "C" bool tb321fu_beat_set(uint32_t which, uint32_t value)
{
    if (which == 7) return true;                                // only for the recording, which notes every setting
    if (which == 22) {
        tb321fu_finger_beat = value != 0;                       // the next picture or finger wakes the tick
    } else if (which == 21) {
        if (value > kWarmMost) return true;
        gWarm.us100 = value;
    } else {
        return false;
    }
    LOG("%s %u", which == 21 ? "warm" : "beat", value);
    return true;
}
