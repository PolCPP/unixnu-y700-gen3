// SPDX-License-Identifier: BSD-2-Clause-Patent
// The thread behind the clocks of the memory (Tb321fuMemory.cpp) and of the cores (Tb321fuCpuFreq.cpp), their switches and their sleep.
//
// It looks every 8 ms while something happens and less often otherwise, on core 0, which the interrupts keep awake anyway. With every switch at 0
// it waits for good. Before the system sleeps everything goes back to what was found; it is asked for again after the wake.
// sysctl debug.tb321fu_clocks tells what is asked for just now.
#include <IOKit/IOKitKeysPrivate.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include <sys/sysctl.h>
#include "Tb321fuClocks.h"
#include "Tb321fuPower.h"
#include "Tb321fuTrace.h"

#define LOG(format, ...) IOLog("tb321fu clocks: " format "\n", ##__VA_ARGS__)
extern "C" {
void _disable_preemption(void), _enable_preemption(void);
extern volatile uint32_t native_legacy_swap_accepted_count;      // Display.cpp: pictures taken from the compositor
extern volatile uint32_t native_legacy_pace[10], native_legacy_frames_seen;
extern volatile uint64_t native_legacy_frames[128][5];
void tb321fu_gpu_input(void);                                    // gpu/Gpu.cpp: the graphics' curve
bool tb321fu_gpu_curve_set(uint32_t which, uint32_t value);
int tb321fu_gpu_curve_text(char *text, size_t size);
void tb321fu_gpu_curve_counts(uint32_t counts[4]);
volatile int32_t tb321fu_game_tasks;                             // how many programs macOS holds in its game mode (patches/xnu-12377/tb321fu-game-mode.patch counts)
}

namespace {
constexpr uint32_t kTouchedMs = 700;            // a list runs on after the finger has left; from then on its pictures count
enum { kMem, kRest, kL3, kQuick, kCpu, kSwitches };
struct Switch {
    const char *name, *argument, *about;
    volatile uint32_t value;
    struct sysctl_oid oid;
} gSwitch[kSwitches] = {
    {"tb321fu_mem", "tb-mem", "memory: 0 nothing, 1 only read, 2 follow the work, 3 always the highest", kTbMemDefault, {}},
    {"tb321fu_mem_rest", "tb-rest", "standing memory request: 0 as the GPU start left it, 3 to 8 this rung", kTbRestDefault, {}},
    {"tb321fu_l3", "tb-l3", "shared cache: 0 as found, 1 follow the work", kTbL3Default, {}},
    {"tb321fu_mem_quick", "tb-quick", "memory's quick mode: 0 as found, 1 when a fast core waits, 2 always", kTbQuickDefault, {}},
    {"tb321fu_cpu", "tb-cpu", "cores: 0 nothing, 1 only read, 2 gentle, 3 saving", kTbCpuDefault, {}},
};
struct sysctl_oid gTextOid;
struct Curve {                                          // Gpu.cpp keeps the values
    const char *name, *argument, *about;
    volatile uint32_t value;
    struct sysctl_oid oid;
} gCurve[3] = {
    {"tb321fu_curve", "tb-curve", "graphics: 0 fixed speed, 1 only measure, 2 slower at rest, 3 also for steady light pictures", 0, {}},
    {"tb321fu_curve_low", "tb-curve-low", "the graphics' step for rest, 2 to 12", 5, {}},
    {"tb321fu_curve_test", nullptr, "1 measure changes, 5 to 60 change at random for so many seconds", 0, {}},
};
struct sysctl_oid gCurveOid, gFullOid, gFramesOid, gTraceOid;
volatile uint64_t gFullUntil;                           // mach time; whoever wants full performance asks again before it ends
constexpr uint32_t kFullMost = 120;
volatile uint64_t gTouched;
volatile uint32_t gKick, gSleeping, gParked, gSlow;     // gSlow: the thread rests longer than a finger should wait
IONotifier *gNotifier;
char gEvent;

bool allowed(unsigned which, uint32_t value) { return which == kRest ? !value || (value >= 3 && value <= 8) : value <= (which == kL3 ? 1u : which == kQuick ? 2u : 3u); }
uint32_t setting(unsigned which) { return __atomic_load_n(&gSwitch[which].value, __ATOMIC_RELAXED); }

void kick()
{
    _disable_preemption();                              // nobody may take the core between the flag and the wake: every other kick counts on this one
    if (!__atomic_exchange_n(&gKick, 1, __ATOMIC_SEQ_CST)) thread_wakeup(&gEvent);
    _enable_preemption();
}

void waitFor(uint32_t ms)                               // 0: until somebody kicks
{
    if (ms) assert_wait_timeout(&gEvent, THREAD_UNINT, ms, NSEC_PER_MSEC);
    else assert_wait(&gEvent, THREAD_UNINT);
    if (__atomic_exchange_n(&gKick, 0, __ATOMIC_SEQ_CST)) clear_wait(current_thread(), THREAD_AWAKENED);
    thread_block(THREAD_CONTINUE_NULL);
}

bool put(unsigned which, uint32_t value)
{
    if (which >= kSwitches || !allowed(which, value)) return false;
    __atomic_store_n(&gSwitch[which].value, value, __ATOMIC_RELAXED);
    kick();
    return true;
}

int switchSysctl(struct sysctl_oid *, void *which, int, struct sysctl_req *request)
{
    Switch &s = *static_cast<Switch *>(which);
    int changed = 0;
    uint32_t wanted = s.value;
    const int error = sysctl_io_number(request, wanted, sizeof wanted, &wanted, &changed);
    if (error || !changed) return error;
    return put(unsigned(&s - gSwitch), wanted) ? 0 : EINVAL;
}

bool putCurve(unsigned which, uint32_t value)
{
    if (which >= 3 || !tb321fu_gpu_curve_set(which, value)) return false;
    __atomic_store_n(&gCurve[which].value, which == 2 ? 0 : value, __ATOMIC_RELAXED);
    return true;
}

int curveSysctl(struct sysctl_oid *, void *which, int, struct sysctl_req *request)
{
    Curve &c = *static_cast<Curve *>(which);
    int changed = 0;
    uint32_t wanted = c.value;
    const int error = sysctl_io_number(request, wanted, sizeof wanted, &wanted, &changed);
    if (error || !changed) return error;
    return putCurve(unsigned(&c - gCurve), wanted) ? 0 : EINVAL;
}

int curveTextSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request)
{
    char text[900];
    (void)tb321fu_gpu_curve_text(text, sizeof text);
    return SYSCTL_OUT(request, text, strlen(text) + 1);
}

// Every finished picture of the last second or so, for the frame test: 16 numbers (version, pictures so far, taken, the ten of native_legacy_pace, the
// graphics' step, changes up and down), then the ring of 128 times five as Display.cpp's list has them.
int framesSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request)
{
    uint32_t head[16] = {1, native_legacy_frames_seen, native_legacy_swap_accepted_count}, counts[4] = {};
    for (unsigned n = 0; n < 10; ++n) head[3 + n] = native_legacy_pace[n];
    tb321fu_gpu_curve_counts(counts);
    head[13] = counts[0], head[14] = counts[2], head[15] = counts[3];
    const int error = SYSCTL_OUT(request, head, sizeof head);
    return error ? error : SYSCTL_OUT(request, const_cast<uint64_t *>(&native_legacy_frames[0][0]), sizeof native_legacy_frames);
}

uint32_t fullLeft()                                     // seconds, rounded up
{
    const uint64_t now = mach_absolute_time(), until = __atomic_load_n(&gFullUntil, __ATOMIC_RELAXED);
    uint64_t ns = 0;
    if (until <= now) return 0;
    absolutetime_to_nanoseconds(until - now, &ns);
    return uint32_t((ns + NSEC_PER_SEC - 1) / NSEC_PER_SEC);
}

bool putFull(uint32_t seconds)
{
    if (seconds > kFullMost) return false;
    uint64_t end = 0;
    if (seconds) clock_interval_to_deadline(seconds, NSEC_PER_SEC, &end);
    __atomic_store_n(&gFullUntil, end, __ATOMIC_SEQ_CST);
    if (seconds) tb321fu_gpu_input();                   // up at once
    kick();
    return true;
}

int fullSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request)
{
    int changed = 0;
    uint32_t wanted = fullLeft();
    // Root, or whoever is logged in at the screen, as for the charge limit: it can only make the tablet faster, and ends by itself.
    if (request->newptr && IOUserClient::clientHasPrivilege(current_task(), kIOClientPrivilegeAdministrator) != kIOReturnSuccess &&
        IOUserClient::clientHasPrivilege(current_task(), kIOClientPrivilegeConsoleUser) != kIOReturnSuccess) return EPERM;
    const int error = sysctl_io_number(request, wanted, sizeof wanted, &wanted, &changed);
    if (error || !changed) return error;
    return putFull(wanted) ? 0 : EINVAL;
}

int textSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request)
{
    char text[640];
    int n = snprintf(text, sizeof text, "mem %u rest %u l3 %u quick %u cpu %u; ", setting(kMem), setting(kRest), setting(kL3), setting(kQuick), setting(kCpu));
    n += tb_memory_text(text + n, sizeof text - size_t(n));
    if (n < int(sizeof text) - 3) n += snprintf(text + n, sizeof text - size_t(n), "; ");
    if (n < int(sizeof text) - 1) (void)tb_cpu_text(text + n, sizeof text - size_t(n));
    return SYSCTL_OUT(request, text, strlen(text) + 1);
}

void publish(struct sysctl_oid &oid, const char *name, const char *about, unsigned kind, const char *format, void *argument,
             int (*handler)(struct sysctl_oid *, void *, int, struct sysctl_req *), struct sysctl_oid_list *parent = &sysctl__debug_children)
{
    oid.oid_parent = parent;
    oid.oid_number = OID_AUTO;
    oid.oid_kind = int(kind | CTLFLAG_LOCKED | CTLFLAG_OID2);
    oid.oid_arg1 = argument;
    oid.oid_name = name;
    oid.oid_handler = handler;
    oid.oid_fmt = format;
    oid.oid_descr = about;
    oid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&oid);
}

IOReturn sleepWake(void *, void *, natural_t message, IOService *, void *, vm_size_t)
{
    if (message == kIOMessageSystemWillSleep) {
        __atomic_store_n(&gSleeping, 1, __ATOMIC_SEQ_CST);
        __atomic_store_n(&gFullUntil, 0, __ATOMIC_SEQ_CST);
        kick();
        unsigned waited = 0;
        for (; waited < 300 && !__atomic_load_n(&gParked, __ATOMIC_ACQUIRE); waited += 2) IOSleep(2);
        if (waited >= 300) LOG("the requests were NOT given back before the sleep");
    } else if (message == kIOMessageSystemHasPoweredOn || message == kIOMessageSystemWillNotSleep) {
        __atomic_store_n(&gSleeping, 0, __ATOMIC_SEQ_CST);
        kick();
    }
    return kIOReturnSuccess;
}

uint32_t msSince(uint64_t from, uint64_t now)
{
    uint64_t ns = 0;
    if (now <= from) return 0;
    absolutetime_to_nanoseconds(now - from, &ns);
    return ns / NSEC_PER_MSEC > 100000 ? 100000 : uint32_t(ns / NSEC_PER_MSEC);
}

void clocksThread(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-clocks");
    (void)tb321fu_core_bind(0);
    uint64_t last = 0, rested[CpuSpeed::kCpus] = {};
    unsigned tries = 0;
    TbPictures pictures;
    for (bool first = true;;) {
        uint32_t mode[kSwitches];
        bool any = false;
        for (unsigned i = 0; i < kSwitches; ++i) mode[i] = setting(i), any = any || (mode[i] && i != kRest);
        if (!any || __atomic_load_n(&gSleeping, __ATOMIC_SEQ_CST)) {
            tb_cpu_release();
            tb_memory_release();
            __atomic_store_n(&gParked, 1, __ATOMIC_RELEASE);
            waitFor(0);
            __atomic_store_n(&gParked, 0, __ATOMIC_RELEASE);
            first = true;
            continue;
        }
        if (!gNotifier) {                               // nothing is asked for that a sleep could not take back
            if (IOService::getPMRootDomain()) gNotifier = registerSleepWakeInterest(sleepWake, nullptr, nullptr);
            if (!gNotifier) {
                if (++tries == 100) LOG("no word of the system's sleep: only reading");
                mode[kMem] = mode[kMem] > 1 ? 1 : mode[kMem];
                mode[kCpu] = mode[kCpu] > 1 ? 1 : mode[kCpu];
                mode[kL3] = mode[kRest] = mode[kQuick] = 0;
            }
        }
        if (tb321fu_full_now()) {                       // what is switched on goes to its best; what is off stays as found
            mode[kMem] = mode[kMem] > 1 ? 3 : mode[kMem];
            mode[kCpu] = mode[kCpu] > 1 ? 1 : mode[kCpu];
            mode[kRest] = mode[kL3] = 0;
        }
        TbClockLook look = {};
        look.now = mach_absolute_time();
        const uint64_t passed = look.now - last;
        look.ms = msSince(last, look.now);
        for (unsigned cpu = 0; cpu < CpuSpeed::kCpus; ++cpu) {
            const uint64_t idle = tb321fu_core_idle(int(cpu)), rest = idle - rested[cpu];
            rested[cpu] = idle;
            const uint32_t busy = !idle || rest >= passed || !passed ? 0 : uint32_t((passed - rest) * 1000 / passed);      // !idle: never ran
            uint32_t &most = look.busy[CpuSpeed::kDomainOf[cpu]];
            most = busy > most ? busy : most;
        }
        last = look.now;
        const uint32_t count = native_legacy_swap_accepted_count;
        if (first) {
            pictures.reset(count);
            first = false;
            waitFor(8);
            continue;
        }
        look.ms = look.ms ? look.ms : 1;
        look.lit = !tb321fu_bl_screen_off();
        look.moving = pictures.next(count, look.ms) && look.lit;
        const uint64_t touched = __atomic_load_n(&gTouched, __ATOMIC_RELAXED);
        look.touched = look.lit && touched && msSince(touched, look.now) < kTouchedMs;
        const uint32_t cpuNext = tb_cpu_look(look, mode[kCpu]);          // first: it knows what the cores run at
        uint32_t khz[CpuSpeed::kDomains];
        tb_cpu_clocks(khz);
        const uint32_t memoryNext = tb_memory_look(look, mode[kMem], mode[kRest], mode[kL3], mode[kQuick], khz);
        const uint32_t next = !cpuNext ? memoryNext : !memoryNext ? cpuNext : cpuNext < memoryNext ? cpuNext : memoryNext;
        __atomic_store_n(&gSlow, next > 8, __ATOMIC_SEQ_CST);
        waitFor(next ? next : 40);
        __atomic_store_n(&gSlow, 0, __ATOMIC_RELAXED);
    }
}
}   // namespace

volatile uint32_t *tb_clock_window(uint64_t at, uint64_t bytes)
{
    IODeviceMemory *memory = IODeviceMemory::withRange(at, bytes);
    IOMemoryMap *map = memory ? memory->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    OSSafeReleaseNULL(memory);
    return map ? reinterpret_cast<volatile uint32_t *>(map->getVirtualAddress()) : nullptr;     // stays for good
}

static volatile uint32_t *gCounter;
bool tb_measure_ready(void)
{
    if (!gCounter) gCounter = tb_clock_window(0x162000, 0x1000);
    return gCounter;
}
uint32_t tb_measured(uint32_t clock, bool shortly)
{
    volatile uint32_t *g = gCounter;
    if (!g) return 0;
    tb_store(g, 0x24, (tb_load(g, 0x24) & ~0x3ffu) | clock);
    tb_store(g, 0x00, (tb_load(g, 0x00) & ~0xfu) | 1);          // half the clock is counted
    tb_store(g, 0x04, tb_load(g, 0x04) | 1);
    tb_store(g, 0x08, tb_load(g, 0x08) | 1);                    // 4.8 MHz to compare with
    IODelay(10);
    uint64_t raw[2] = {};
    const uint32_t ticks[2] = {0x400, shortly ? 0x1000u : 0x20000u};
    for (unsigned n = 0; n < 2; ++n) {
        tb_store(g, 0x48, 1u << 21);
        IODelay(2);
        tb_store(g, 0x48, ticks[n]);
        tb_store(g, 0x48, ticks[n] | 1u << 20);
        for (unsigned k = 0; k < 4000 && !(tb_load(g, 0x4c) >> 25 & 1); ++k) IODelay(10);
        tb_store(g, 0x48, ticks[n]);
        raw[n] = tb_load(g, 0x4c) & 0x1ffffff;
    }
    tb_store(g, 0x08, tb_load(g, 0x08) & ~1u);
    tb_store(g, 0x04, tb_load(g, 0x04) & ~1u);
    return raw[0] == raw[1] ? 0 : uint32_t(raw[1] * 48 * 2 / ticks[1]);
}

// For Tb321fuNight.cpp, which is told of every sleep: with all switches at 0 the thread above never asks to be told.
void tb321fu_clocks_night(bool sleeping)
{
    (void)sleepWake(nullptr, nullptr, sleeping ? kIOMessageSystemWillSleep : kIOMessageSystemHasPoweredOn, nullptr, nullptr, 0);
}

bool tb321fu_full_now(void)
{
    if (__atomic_load_n(&gSleeping, __ATOMIC_SEQ_CST)) return false;
    return __atomic_load_n(&tb321fu_game_tasks, __ATOMIC_RELAXED) > 0 || __atomic_load_n(&gFullUntil, __ATOMIC_RELAXED) > mach_absolute_time();
}

#include "Tb321fuTraceRing.h"

void tb321fu_clocks_touched(void)
{
    tb321fu_gpu_input();
    const uint64_t now = mach_absolute_time();
    beatMoved(now);
    const bool fresh = msSince(__atomic_exchange_n(&gTouched, now, __ATOMIC_RELAXED), now) >= kTouchedMs / 2;
    if (fresh && __atomic_load_n(&gSlow, __ATOMIC_SEQ_CST)) kick();
}

void tb321fu_clocks_start(void)
{
    static bool started;
    if (started) return;
    started = true;
    for (Switch &s : gSwitch) {
        uint32_t value = 0;
        if (PE_parse_boot_argn(s.argument, &value, sizeof value) && allowed(unsigned(&s - gSwitch), value)) s.value = value;
        publish(s.oid, s.name, s.about, CTLTYPE_INT | CTLFLAG_RW, "IU", &s, switchSysctl);
    }
    publish(gTextOid, "tb321fu_clocks", "what the clock drivers ask for just now", CTLTYPE_STRING | CTLFLAG_RD, "A", nullptr, textSysctl);
    for (unsigned i = 3; i-- > 0;) {                    // the lowest step before the mode
        Curve &c = gCurve[i];
        uint32_t value = 0;
        if (c.argument && PE_parse_boot_argn(c.argument, &value, sizeof value)) (void)putCurve(i, value);
        publish(c.oid, c.name, c.about, CTLTYPE_INT | CTLFLAG_RW, "IU", &c, curveSysctl);
    }
    publish(gCurveOid, "tb321fu_curve_now", "the graphics' curve since it was switched", CTLTYPE_STRING | CTLFLAG_RD, "A", nullptr, curveTextSysctl);
    publish(gFramesOid, "tb321fu_frames", "the last 128 pictures", CTLTYPE_OPAQUE | CTLFLAG_RD, "S", nullptr, framesSysctl);
    publish(gTraceOid, "tb321fu_trace", "the moments between the last pictures; noted for 5 s after each reading", CTLTYPE_OPAQUE | CTLFLAG_RD, "S", nullptr, traceSysctl);
    uint32_t value = 0;
    if (PE_parse_boot_argn("tb-warm", &value, sizeof value) && value) (void)tb321fu_beat_set(21, value);
    if (PE_parse_boot_argn("tb-beat", &value, sizeof value)) (void)tb321fu_beat_set(22, value);
    publish(gFullOid, "tb321fu_full", "full performance for so many seconds, 0 to 120", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY, "IU", nullptr, fullSysctl, &sysctl__kern_children);
    thread_t thread = nullptr;
    if (kernel_thread_start(clocksThread, nullptr, &thread) != KERN_SUCCESS) return;
    thread_deallocate(thread);
    LOG("switches ready: memory %u, standing %u, shared cache %u, quick %u, cores %u", setting(kMem), setting(kRest), setting(kL3), setting(kQuick), setting(kCpu));
}

// The same switches from the computer at the other end of the cable (Pointer.cpp, 'C' 8 to 15): the order of gSwitch, then curve, full, curve_low.
extern "C" void tb321fu_clocks_set(uint32_t which, uint32_t value)
{
    if (which >= kSwitches) {
        const unsigned n = which - kSwitches;
        if (n == 2 && value > 100) {                    // curve_low 101 to 160: the tests of tb321fu_curve_test
            LOG("test %u %s, from the cable", value - 100, putCurve(2, value - 100) ? "begins" : "refused");
            return;
        }
        LOG("%s %u %s, from the cable", n == 0 ? gCurve[0].name : n == 1 ? "tb321fu_full" : gCurve[1].name, value, (n == 1 ? putFull(value) : n < 3 && putCurve(n / 2, value)) ? "set" : "refused");
        return;
    }
    LOG("%s %u %s, from the cable", which < kSwitches ? gSwitch[which].name : "?", value, put(which, value) ? "set" : "refused");
}
