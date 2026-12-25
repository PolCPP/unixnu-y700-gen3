// SPDX-License-Identifier: BSD-2-Clause-Patent
// The tablet's side of system sleep: what ArmCpu (armcpu_sleep_register) calls on the boot core with interrupts masked while the other
// cores are off. The power button wakes the tablet, the cover when its switch is on, or the test timer. After UniXNU-sheng's package/ShengSleep.cpp.
#include <IOKit/IOLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/IOService.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include "Tb321fuPower.h"

// ArmCpuSleep.h's layout, declared here: the drivers do not build against ArmCpu's header.
struct armcpu_sleep_board {
    void (*prepare)(void);
    int (*should_wake)(uint32_t intid);
    void (*restore)(void);
    const uint32_t *wake_spis;
    uint32_t wake_spi_count;
    void (*tick)(void);
    uint32_t tick_s;
};
struct armcpu_sleep_stats {
    uint32_t phase, entries, spurious, last_intid, last_reason, cpu_off_failures;
    uint64_t asleep_ticks;
    uint32_t masked, ticks, unarmed;
};
static_assert(sizeof(armcpu_sleep_board) == 56 && sizeof(armcpu_sleep_stats) == 48, "as in ArmCpuSleep.h");
extern "C" int armcpu_sleep_register(const struct armcpu_sleep_board *);
extern "C" void armcpu_sleep_wake_after(uint32_t seconds);
extern "C" volatile struct armcpu_sleep_stats armcpu_sleep_stats;
extern "C" volatile int32_t armcpu_sleep_last_cpu_off_rc;
extern "C" const char *(*arm64_platform_user_wake)(void);   // iokit/Kernel/IOPMrootDomain.cpp
extern "C" void armdt_platform_clock_register(int (*read)(uint64_t *seconds), void (*set)(uint64_t seconds));   // ArmDTPlatform
extern "C" int native_ufs_slots_quiet(void) __attribute__((weak_import));   // ShengUfs, UfsSlotsSwitch.h
extern "C" void tb321fu_wdt_sleep_ping(void);   // osfmk/arm64/tb321fu_watchdog.c

namespace {
constexpr IOOptionBits kWakeEventSource = 0x1;   // kIOPMWakeEventSource (IOPMPrivate.h)
constexpr uint32_t kReasonTimer = 2;             // ArmcpuWakeTimer
const uint32_t kWakeSpis[] = {TB_BUTTON_INTID, TB_COVER_INTID};   // one that is off stays off
volatile uint32_t gButton, gCover;               // what ended the last sleep
volatile uint32_t gTestAfter;                    // the test timer's seconds

// The kernel's own time stands still during a sleep, and at a wake it asks the platform's clock how late it is. The processor's counter
// runs on, so that clock is the counter plus the calendar's lead over it, taken as a sleep begins or the system sets the time.
volatile uint64_t gLeadNs;   // 0: not known, the calendar then goes on from where it stopped
uint64_t counterNs() {
    uint64_t ticks, hz;
    __asm__ volatile("isb\n\tmrs %0, cntvct_el0\n\tmrs %1, cntfrq_el0" : "=r"(ticks), "=r"(hz));
    return hz ? ticks / hz * NSEC_PER_SEC + ticks % hz * NSEC_PER_SEC / hz : 0;
}
int clockRead(uint64_t *seconds) {
    const uint64_t lead = __atomic_load_n(&gLeadNs, __ATOMIC_ACQUIRE);
    if (!lead) return -1;
    *seconds = (lead + counterNs()) / NSEC_PER_SEC;
    return 0;
}
void clockSet(uint64_t seconds) {
    const uint64_t ns = seconds * NSEC_PER_SEC, counted = counterNs();
    __atomic_store_n(&gLeadNs, ns > counted ? ns - counted : 0, __ATOMIC_RELEASE);
}
void clockNote() {
    clock_sec_t seconds;
    clock_nsec_t ns;
    clock_get_calendar_nanotime(&seconds, &ns);
    // The kernel wants whole seconds and never a time before its own: half a second is the least wrong on average.
    __atomic_store_n(&gLeadNs, seconds * NSEC_PER_SEC + ns + NSEC_PER_SEC / 2 - counterNs(), __ATOMIC_RELEASE);
}

void prepare() { if (native_ufs_slots_quiet) (void)native_ufs_slots_quiet(); gButton = 0; gCover = 0; tb321fu_cover_sleep_begin(); tb321fu_wdt_sleep_ping(); }
int shouldWake(uint32_t intid) {
    if (intid == TB_COVER_INTID && tb321fu_cover_sleep_check()) {
        gCover = 1;
        return 1;
    }
    if (intid != TB_BUTTON_INTID || !tb321fu_buttons_sleep_check()) return 0;
    gButton = 1;
    return 1;
}
void restore() { tb321fu_wdt_sleep_ping(); }
// The firmware's watchdog bites after 30 s without a ping, and the thread that pings it does not run now.
void tick() { tb321fu_wdt_sleep_ping(); }
const armcpu_sleep_board gBoard = {prepare, shouldWake, restore, kWakeSpis, 2, tick, 10};

// A wake with nobody there is a dark one, after which macOS goes back to sleep; the button is somebody, and so is the test timer.
const char *wokenBy() {
    return gButton ? "tb321fu power button" : gCover || tb321fu_cover_late() ? "tb321fu cover" : armcpu_sleep_stats.last_reason == kReasonTimer ? "tb321fu test timer" : nullptr;
}

// The kernel asks after every sleep, before it chooses between a full and a dark wake.
const char *userWake() {
    static uint32_t reported;
    const volatile struct armcpu_sleep_stats &st = armcpu_sleep_stats;
    if (const uint32_t now = st.entries + st.unarmed; now != reported) {
        reported = now;
        uint64_t hz;
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
        printf("[TB321FU-SLEEP] woke by %s (reason %u intid %u) after %llu ms; sleeps %u, spurious %u, masked %u, ticks %u, unarmed %u, "
               "cores not off %u (%d), phase %u\n", wokenBy() ?: "nothing known", st.last_reason, st.last_intid,
               hz ? st.asleep_ticks / (hz / 1000) : 0, st.entries, st.spurious, st.masked, st.ticks, st.unarmed, st.cpu_off_failures,
               armcpu_sleep_last_cpu_off_rc, st.phase);
    }
    return wokenBy();
}

IOReturn sleepWake(void *, void *, natural_t message, IOService *, void *, vm_size_t) {
    IOPMrootDomain *root = IOService::getPMRootDomain();
    switch (message) {
    case kIOMessageSystemWillSleep:
        clockNote();
        tb321fu_cover_going(true, gTestAfter);
        printf("[TB321FU-SLEEP] going to sleep, power button %s\n", tb321fu_buttons_ready() ? "ready" : "NOT ready");
        break;
    case kIOMessageSystemWillPowerOn:
        if (root && wokenBy()) root->claimSystemWakeEvent(root, kWakeEventSource, wokenBy());
        break;
    case kIOMessageSystemWillNotSleep:
        tb321fu_cover_going(false, gTestAfter);
        break;
    case kIOMessageSystemHasPoweredOn: {
        if (root && wokenBy()) root->requestUserActive(root, wokenBy());
        tb321fu_cover_going(false, gTestAfter);
        break;
    }
    default:
        break;
    }
    return kIOReturnSuccess;
}

// ArmCpu's boot core turns platform sleep on, perhaps after this driver starts.
void sleepThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "tb321fu-sleep");
    int rc = -1;
    IONotifier *notifier = nullptr;
    for (unsigned tries = 0; tries < 240 && rc; ++tries) {
        rc = armcpu_sleep_register(&gBoard);
        if (rc) IOSleep(250);
    }
    if (!rc) arm64_platform_user_wake = userWake;
    if (!rc) armdt_platform_clock_register(clockRead, clockSet);
    for (unsigned tries = 0; tries < 240 && !rc && !notifier; ++tries) {
        if (IOService::getPMRootDomain()) notifier = registerSleepWakeInterest(sleepWake, nullptr, nullptr);
        if (!notifier) IOSleep(250);
    }
    printf("[TB321FU-SLEEP] %s (%d)\n", notifier ? "ready" : "NOT ready", rc);
    thread_terminate(current_thread());
}
}  // namespace

void tb321fu_sleep_wake_after(uint32_t seconds) { gTestAfter = seconds; armcpu_sleep_wake_after(seconds); }

uint32_t tb321fu_sleep_count(void) { return armcpu_sleep_stats.entries; }

void tb321fu_sleep_start(void) {
    uint32_t seconds = 0;
    if (PE_parse_boot_argn("platform-sleep-wake-after", &seconds, sizeof(seconds))) gTestAfter = seconds;
    thread_t thread = nullptr;
    if (kernel_thread_start(sleepThread, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
}
