// SPDX-License-Identifier: BSD-2-Clause-Patent
// The tablet's side of system sleep: what ArmCpu (armcpu_sleep_register) calls on the boot core with interrupts masked while the other
// cores are off. The power button wakes the tablet, the cover when its switch is on, or the test timer; in the dark also a look at the battery. After UniXNU-sheng's package/ShengSleep.cpp.
#include <IOKit/IOLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/IOService.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <sys/sysctl.h>
#include <pexpert/pexpert.h>
#include "Tb321fuPower.h"
#include "Tb321fuExtras.h"
#include "Tb321fuChipSleep.h"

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
extern "C" int tb321fu_wdt_sleep_switch(int on);
extern "C" int armcpu_sleep_register_deep(int (*tick_suspend)(void), void (*tick_resume)(void));
extern "C" int armcpu_sleep_psci_control(int set, uint32_t value);
extern "C" volatile uint32_t armcpu_sleep_whole;          // the sleep call is SYSTEM_SUSPEND (`set order 13`: as 10, 14: as 11)
extern "C" volatile uint32_t armcpu_sleep_deep[8];   // state, attempts, power-downs, returns, errors, last answer, tick refused, last source

extern "C" bool tb321fu_camera_sleep(bool going);        // package/camera/Tb321fuCamera.cpp
extern "C" int tb321fu_deep_set(uint32_t value), tb321fu_supply_set(uint32_t value), tb321fu_buses_set(uint32_t mask), tb321fu_gpu_rest_set(uint32_t value);

namespace {
constexpr IOOptionBits kWakeEventSource = 0x1;   // kIOPMWakeEventSource (IOPMPrivate.h)
constexpr uint32_t kReasonTimer = 2;             // ArmcpuWakeTimer
const uint32_t kWakeSpis[] = {TB_BUTTON_INTID, TB_COVER_INTID, TB_WORD_INTID};   // one that is off stays off; the last only when it is asked for (tb321fu_sleep_look)
volatile uint32_t gButton, gCover;               // what ended the last sleep
volatile uint32_t gGoing;                        // sleeps announced
volatile uint32_t gTestAfter;                    // the test timer's seconds
volatile uint32_t gLookAfter;                    // seconds until a look at the battery, for the charge limit; the earlier of the two ends the sleep
uint32_t gLooking;                               // the sleep now, or the last one: 1 its timer is the look's
uint32_t gWord;                                  // the battery's processor ended it
uint32_t firstAfter() { const uint32_t test = gTestAfter, look = gLookAfter; return look && (!test || look < test) ? look : test; }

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

// Test sleeps, `remote.py set alarm N`, added up: 1 the power chip's clock ends one too, two seconds after the processor's timer; 2 it alone does;
// 4 every bus wakes at the most (Tb321fuChipSleep.h); 8 not the timer beside the processors; 16 the display's rails mmcx and mxc stay;
// 64 the memory is still asked for at the least (MC0), so it does not rest: tells its rest from the buses'. 32 alone: rings in three seconds, awake.
// 128 the requests go in the order they come back in, as OPPO's, not the other way round.
volatile uint32_t gAlarmHow;
uint32_t gAlarmRang;
bool gAlarmSet;
uint32_t timerSeconds() { const uint32_t after = firstAfter(); return !(gAlarmHow & 2) ? after : after > 20 ? after + 5 : 0; }   // a long test has no watchdog: there the timer stays, later
// Somebody pressed the power button on the way here: this sleep only waits a second by the processor's own timer (tb321fu_sleep_timer), rests nothing
// and ends as the button's.
bool gCut;
void alarmBegin() {
    gAlarmRang = 0;
    const uint32_t after = firstAfter();
    gLooking = !gCut && after && after != gTestAfter;
    gAlarmSet = after && gAlarmHow & 3 && !gCut;
    if (!gAlarmSet) return;
    (void)tb321fu_alarm_set(after + (gAlarmHow & 2 ? 0 : 2));
    if (chip_sleep::gGic) tb321fu_alarm_line(tb_load(chip_sleep::gGic, 0x100 + TB_BUTTON_INTID / 32 * 4) >> TB_BUTTON_INTID % 32 & 1);
}
void prepare() { if (native_ufs_slots_quiet) (void)native_ufs_slots_quiet(); gCut = tb321fu_buttons_wanted(); gButton = gCut; gCover = 0; gWord = 0; tb321fu_buttons_sleep_begin(); tb321fu_cover_sleep_begin(); tb321fu_wdt_sleep_ping(); tb321fu_night_down(); alarmBegin(); if (!gCut) chip_sleep::down(gAlarmHow & 2 ? 0 : firstAfter()); tb321fu_screen_trail(2); }
int shouldWake(uint32_t intid) {
    if (intid == TB_COVER_INTID && tb321fu_cover_sleep_check()) {
        gCover = 1;
        return 1;
    }
    if (intid == TB_WORD_INTID) {
        gWord = 1;                               // its driver reads the word after the wake
        return 1;
    }
    const int who = intid == TB_BUTTON_INTID ? tb321fu_buttons_sleep_check() : 0;
    if (who == 2) gAlarmRang = 1;
    if (who == 1) gButton = 1;
    return who != 0;
}
uint32_t gMarked;                                // the trail's place as the core came back: 20 when the marker ran
// The last wakes, for kern.tb321fu_wakes: the console loses a wake's lines when no computer has read it for a while.
struct Wake { uint64_t second; const char *who; uint32_t ms, reason, intid, laterMs; uint32_t lines[3]; tb321fu_button_look look; bool full, cut; };
constexpr unsigned kWakes = 8;
Wake gWakes[kWakes];
uint32_t gWakeCount;
uint64_t gWakeAt;                                // ns of the counter
IOSimpleLock *gWakeLock;
tb321fu_button_look gLook;
uint32_t gLines[3];                              // interrupts that waited as the core came back, on or off: the first three beside the processors' own
void linesNow() {
    unsigned n = 0;
    for (uint32_t &line : gLines) line = 0;
    if (!chip_sleep::gGic) return;
    const uint32_t words = (tb_load(chip_sleep::gGic, 4) & 31) + 1;
    for (uint32_t w = 1; w < words && n < 3; ++w)
        for (uint32_t bits = tb_load(chip_sleep::gGic, 0x200 + 4 * w); bits && n < 3; bits &= bits - 1) gLines[n++] = w * 32 + uint32_t(__builtin_ctz(bits));
}
void restore() {
    gMarked = tb321fu_screen_trail_now();
    tb321fu_screen_trail(3);
    linesNow();
    if (gAlarmSet) (void)tb321fu_alarm_set(0);
    if (!gCut) chip_sleep::up();
    if (tb321fu_buttons_sleep_end(&gLook)) gButton = 1;      // also when the line did not show it, or something else ended the sleep
    tb321fu_screen_trail(4);
    tb321fu_night_up();
    tb321fu_wdt_sleep_ping();
}
// The firmware's watchdog bites after 30 s without a ping, and the thread that pings it does not run now.
void tick() { tb321fu_wdt_sleep_ping(); tb321fu_night_tick(); }
// The deep wait (kDeepStates) cannot ping, so the watchdog is off meanwhile. Not in a short test: there it is the way back, a tablet that does
// not wake restarts by itself 30 s after prepare()'s ping.
constexpr uint32_t kGuardedTest = 20;
volatile uint32_t gDogOff;
int tickSuspend() {
    if (tb321fu_buttons_wanted()) return -1;     // the processor's timer stands still in the deep wait
    if (gTestAfter && gTestAfter <= kGuardedTest) return 0;
    if (tb321fu_wdt_sleep_switch(0)) return -1;
    gDogOff = 1;
    return 0;
}
void tickResume() { if (gDogOff) { gDogOff = 0; (void)tb321fu_wdt_sleep_switch(1); } }
// The boot core's PSCI states from the tablet's device tree (idle-states): 0 only waits, 1 the core off (rail-pc), 2 the cluster off too
// (l3-off), 3 also lets the chip's shared parts go (llcc-off); how far those go is up to everybody's requests to the power controller.
const uint32_t kDeepStates[] = {0, 0x40000004, 0x41000044, 0x4100c344};
armcpu_sleep_board gBoard = {prepare, shouldWake, restore, kWakeSpis, 2, tick, 10};

// A wake with nobody there is a dark one, after which macOS goes back to sleep; the button is somebody, and so is the test timer. A look at the battery is nobody.
const char *wokenBy() {
    return gButton || tb321fu_buttons_wanted() ? "tb321fu power button" : gCover || tb321fu_cover_late() ? "tb321fu cover" : gLooking ? nullptr : gAlarmRang ? "tb321fu clock alarm" : armcpu_sleep_stats.last_reason == kReasonTimer ? "tb321fu test timer" : nullptr;
}

const char *nobody() { const uint32_t by = tb321fu_sleep_looked(); return by == 1 ? "a look at the battery" : by == 2 ? "the battery's processor" : gLook.volume ? "volume button" : "nothing known"; }

void wakeNote(const char *who, uint32_t ms) {
    const volatile struct armcpu_sleep_stats &st = armcpu_sleep_stats;
    clock_sec_t seconds;
    clock_nsec_t ns;
    clock_get_calendar_nanotime(&seconds, &ns);
    const char *const none = nobody();
    IOSimpleLockLock(gWakeLock);
    Wake &w = gWakes[gWakeCount++ % kWakes];
    w = {uint64_t(seconds), who ? who : none, ms, st.last_reason, st.last_intid, 0, {gLines[0], gLines[1], gLines[2]}, gLook, who != nullptr, gCut};
    gWakeAt = counterNs();
    IOSimpleLockUnlock(gWakeLock);
}
// The screen's part of the system comes back: a dark wake became a full one.
void wakeFull() {
    if (!gWakeLock) return;
    IOSimpleLockLock(gWakeLock);
    if (gWakeCount) {
        Wake &w = gWakes[(gWakeCount - 1) % kWakes];
        if (!w.full) w.full = true, w.laterMs = uint32_t((counterNs() - gWakeAt) / 1000000) | 1;
    }
    IOSimpleLockUnlock(gWakeLock);
}
// kern.tb321fu_wakes, for everybody: the newest first. Times are UTC. "asked": how often the wake line was looked at in the sleep, and what the power and
// volume buttons said then; "end": the power button as the core was back, in the bus controller, its own record, its level (80 power, 40 volume down).
int wakesSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request) {
    char text[512];
    int error = SYSCTL_OUT(request, text, tb321fu_buttons_tell(text, sizeof text));
    for (unsigned n = 0; n < kWakes && !error; ++n) {
        IOSimpleLockLock(gWakeLock);
        const bool there = n < gWakeCount;
        const Wake w = there ? gWakes[(gWakeCount - 1 - n) % kWakes] : Wake{};
        IOSimpleLockUnlock(gWakeLock);
        if (!there) break;
        char later[48] = "";
        if (w.laterMs) snprintf(later, sizeof later, " after %u ms in the dark", w.laterMs);
        const uint32_t day = uint32_t(w.second % 86400);
        const int length = snprintf(text, sizeof text, "%02u:%02u:%02u %llu %s, %s%s, slept %u ms%s, reason %u intid %u, lines %u %u %u, asked %u power %x volume %x other %u, end %x %x %x\n",
                                    day / 3600, day / 60 % 60, day % 60, w.second, w.who, w.full ? "screen" : "DARK", later, w.ms, w.cut ? " (cut short)" : "", w.reason, w.intid,
                                    w.lines[0], w.lines[1], w.lines[2], w.look.asked, w.look.power, w.look.volume, w.look.other, w.look.arbiter, w.look.latched, w.look.now);
        error = SYSCTL_OUT(request, text, length < int(sizeof text) ? size_t(length) : sizeof text - 1);
    }
    return error ? error : SYSCTL_OUT(request, "", 1);
}
struct sysctl_oid gWakesOid;
void wakesPublish() {
    gWakesOid.oid_parent = &sysctl__kern_children;
    gWakesOid.oid_number = OID_AUTO;
    gWakesOid.oid_kind = int(CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gWakesOid.oid_name = "tb321fu_wakes";
    gWakesOid.oid_handler = wakesSysctl;
    gWakesOid.oid_fmt = "A";
    gWakesOid.oid_descr = "what ended the last sleeps";
    gWakesOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gWakesOid);
}

// From macOS's first word of a sleep until the screen may be on again. In a dark wake it stays; after a while the screen itself tells (it is off then).
constexpr uint64_t kUnderWayNs = 20 * NSEC_PER_SEC;
volatile uint32_t gUnderWay;
volatile uint64_t gUnderWaySince;
void underWay(bool on) {
    __atomic_store_n(&gUnderWaySince, counterNs(), __ATOMIC_RELAXED);
    __atomic_store_n(&gUnderWay, on ? 1u : 0u, __ATOMIC_RELEASE);
}

// The kernel asks after every sleep, before it chooses between a full and a dark wake.
const char *userWake() {
    static uint32_t reported;
    const volatile struct armcpu_sleep_stats &st = armcpu_sleep_stats;
    if (const uint32_t now = st.entries + st.unarmed; now != reported) {
        reported = now;
        uint64_t hz;
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
        const uint64_t ms = hz ? st.asleep_ticks / (hz / 1000) : 0;
        wakeNote(wokenBy(), uint32_t(ms));
        if (tb321fu_buttons_wanted()) tb321fu_buttons_kick();      // no interrupt may come for it
        printf("[TB321FU-SLEEP] woke by %s (reason %u intid %u) after %llu ms; sleeps %u, spurious %u, masked %u, ticks %u, unarmed %u, "
               "cores not off %u (%d), phase %u\n", wokenBy() ?: nobody(), st.last_reason, st.last_intid,
               ms, st.entries, st.spurious, st.masked, st.ticks, st.unarmed, st.cpu_off_failures,
               armcpu_sleep_last_cpu_off_rc, st.phase);
        const volatile uint32_t *d = armcpu_sleep_deep;
        if (d[0] || d[1])
            printf("[TB321FU-SLEEP] deep %x: asked %u, lost power %u, came back %u (last %d), errors %u, watchdog kept %u, source %u\n",
                   d[0], d[1], d[2], d[3], int(d[5]), d[4], d[6], d[7]);
        if (gAlarmSet) tb321fu_alarm_report();
        if (chip_sleep::gHow && !gCut) chip_sleep::report(), printf("[TB321FU-SLEEP] marker %u\n", gMarked);
    }
    return wokenBy();
}

IOReturn sleepWake(void *, void *, natural_t message, IOService *, void *, vm_size_t) {
    IOPMrootDomain *root = IOService::getPMRootDomain();
    switch (message) {
    case kIOMessageSystemWillSleep:
        gGoing = gGoing + 1;
        underWay(true);
        tb321fu_ipi_auto_power(false);
        clockNote();
        tb321fu_cover_going(true, timerSeconds());
        chip_sleep::parts(true);
        tb321fu_night_going(true);
        printf("[TB321FU-SLEEP] going to sleep, power button %s\n", tb321fu_buttons_ready() ? "ready" : "NOT ready");
        if ((chip_sleep::gHow & chip_sleep::kPlace) == 3) supply::usb(true);
        break;
    case kIOMessageSystemWillPowerOn:
        wakeFull();
        supply::usb(false);
        chip_sleep::parts(false);
        if (root && wokenBy()) root->claimSystemWakeEvent(root, kWakeEventSource, wokenBy());
        break;
    case kIOMessageSystemWillNotSleep:
        underWay(false);
        tb321fu_bluetooth_sleep(false);
        (void)tb321fu_camera_sleep(false);
        supply::usb(false);
        chip_sleep::parts(false);
        tb321fu_night_going(false);
        tb321fu_cover_going(false, timerSeconds());
        tb321fu_ipi_auto_power(true);
        break;
    case kIOMessageSystemHasPoweredOn: {
        underWay(false);
        tb321fu_bluetooth_sleep(false);
        (void)tb321fu_camera_sleep(false);
        supply::usb(false);
        chip_sleep::parts(false);
        tb321fu_night_going(false);
        if (chip_sleep::gHow) chip_sleep::blockers();
        if (root && wokenBy()) root->requestUserActive(root, wokenBy());
        tb321fu_cover_going(false, timerSeconds());
        tb321fu_ipi_auto_power(true);
        break;
    }
    default:
        break;
    }
    return kIOReturnSuccess;
}

// Boot argument `tb-sleep=1`: the settings of `remote.py set` that let the memory rest in a sleep (screen and graphics off, storage parked, processors gone).
// Some are refused in the first minutes, until their parts are up: asked again until all are taken. 
void bestSleep() {
    struct { const char *name; int (*set)(uint32_t); uint32_t value; bool done; } all[] = {
        {"alarm", tb321fu_alarm_how, 25, false}, {"buses", tb321fu_buses_set, 2, false}, {"supply", tb321fu_supply_set, 65, false},
        {"gpurest", tb321fu_gpu_rest_set, 1, false}, {"screen", tb321fu_screen_set, 5, false}, {"deep", tb321fu_deep_set, 115, false}};
    uint32_t wanted = 0, left = sizeof(all) / sizeof(all[0]);
    if (!PE_parse_boot_argn("tb-sleep", &wanted, sizeof(wanted)) || wanted != 1) return;
    for (unsigned tries = 0; tries < 300 && left; ++tries) {
        for (auto &one : all) {
            if (one.done || (&one == &all[5] && left > 1)) continue;      // the depth last: nothing rests deeper than its parts allow
            if (one.set(one.value) == 0) one.done = true, --left;
        }
        if (left) IOSleep(1000);
    }
    for (auto &one : all) if (!one.done) printf("[TB321FU-SLEEP] %s %u refused\n", one.name, one.value);
    printf("[TB321FU-SLEEP] deep sleep %s\n", left ? "NOT set" : "set");
}

// The last notice: the processors go as well, all programs have answered.
IOReturn lastStage(void *, void *, natural_t message, IOService *, void *argument, vm_size_t) {
    if (message != kIOMessageSystemCapabilityChange || !argument) return kIOReturnUnsupported;
    auto *change = static_cast<IOPMSystemCapabilityChangeParameters *>(argument);
    if ((change->changeFlags & kIOPMSystemCapabilityWillChange) && (change->fromCapabilities & kIOPMSystemCapabilityCPU) && !(change->toCapabilities & kIOPMSystemCapabilityCPU)) {
        underWay(true);             // out of a dark wake macOS says no other word to this driver
        tb321fu_sleep_timer();
        // The camera's part of the chip off first. If that fails, the graphics stay on, and with them (tb321fu_night_restless) all the sleep would take from the camera.
        if (tb321fu_camera_sleep(true)) tb321fu_night_last();
        tb321fu_bluetooth_sleep(true);      // last: bluetoothd has said what it had to say
    }
    change->maxWaitForReply = 0;
    return kIOReturnSuccess;
}

// ArmCpu's boot core turns platform sleep on, perhaps after this driver starts.
void sleepThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "tb321fu-sleep");
    int rc = -1;
    IONotifier *notifier = nullptr;
    gWakeLock = IOSimpleLockAlloc();
    if (gWakeLock) wakesPublish();
    for (unsigned tries = 0; tries < 240 && rc; ++tries) {
        rc = armcpu_sleep_register(&gBoard);
        if (rc) IOSleep(250);
    }
    if (!rc && gWakeLock) arm64_platform_user_wake = userWake;
    if (!rc) (void)armcpu_sleep_register_deep(tickSuspend, tickResume);
    if (!rc) armdt_platform_clock_register(clockRead, clockSet);
    for (unsigned tries = 0; tries < 240 && !rc && !notifier; ++tries) {
        if (IOService::getPMRootDomain()) notifier = registerSleepWakeInterest(sleepWake, nullptr, nullptr);
        if (!notifier) IOSleep(250);
    }
    if (notifier && !registerPrioritySleepWakeInterest(lastStage, nullptr, nullptr)) printf("[TB321FU-SLEEP] the last notice is NOT heard: the graphics stay on\n");
    if (notifier) tb321fu_night_start();
    printf("[TB321FU-SLEEP] %s (%d)\n", notifier ? "ready" : "NOT ready", rc);
    if (notifier) bestSleep();
    thread_terminate(current_thread());
}
}  // namespace

void tb321fu_sleep_timer(void) { armcpu_sleep_wake_after(tb321fu_buttons_wanted() || tb321fu_cover_late() ? 1 : timerSeconds()); }
void tb321fu_sleep_look(uint32_t seconds, bool word) {
    gLookAfter = seconds;
    gBoard.wake_spi_count = word ? 3 : 2;
    tb321fu_sleep_timer();
}
uint32_t tb321fu_sleep_looked(void) {
    if (gButton || gCover || tb321fu_cover_late()) return 0;
    return gWord ? 2 : gLooking && (gAlarmRang || armcpu_sleep_stats.last_reason == kReasonTimer) ? 1 : 0;
}
bool tb321fu_sleep_under_way(void) { return __atomic_load_n(&gUnderWay, __ATOMIC_ACQUIRE) && counterNs() - __atomic_load_n(&gUnderWaySince, __ATOMIC_RELAXED) < kUnderWayNs; }
void tb321fu_sleep_wake_after(uint32_t seconds) { gTestAfter = seconds; tb321fu_sleep_timer(); }
int tb321fu_alarm_how(uint32_t value) {
    if (value == 32) { const int rc = tb321fu_alarm_set(3); tb321fu_alarm_report(); return rc; }      // awake: it must ring in three seconds
    if (value > 255 || value & 32 || (value & 3) == 3) return -1;
    gAlarmHow = value;
    chip_sleep::gOtherMost = value & 4;
    chip_sleep::gNoOuter = value & 8;
    chip_sleep::gScreenRails = value & 16;
    chip_sleep::gMemoryLeast = value & 64;
    chip_sleep::gSameOrder = value & 128;
    tb321fu_sleep_timer();
    return 0;
}

// How deep a sleep goes: kDeepStates' place, plus 8 for OS-initiated mode, 16, 32 and 64 (Tb321fuChipSleep.h); -1: no such place. 128 and 129 start the always-on processor's
// record of who keeps the main supply (the chip) up, 130 ends it, 131 shows it; 132 who asks for the memory, 133 who holds the main supply.
extern "C" int tb321fu_deep_set(uint32_t value) {
    if (value == 131) { if (!chip_sleep::ready(chip_sleep::gHow)) return -12; chip_sleep::blockers(); return 0; }
    if (value == 132 || value == 133) return chip_sleep::who(value == 133);
    if (value >= 128 && value <= 130) return chip_sleep::watch(value);
    const uint32_t place = value & chip_sleep::kPlace;
    if (place >= sizeof(kDeepStates) / sizeof(kDeepStates[0]) || value > 127) return -1;
    if (value && !chip_sleep::ready(value)) return -12;
    if (!value) chip_sleep::gHow = 0;
    return armcpu_sleep_psci_control(1, kDeepStates[place]);
}

extern "C" int tb321fu_supply_set(uint32_t value) { return supply::set(value); }
extern "C" int tb321fu_nap_storage(void) { supply::down(true); return supply::gParked; }      // Tb321fuNap.h
extern "C" int tb321fu_keep_set(uint32_t mask) { chip_sleep::gKeep = mask & 255; return 0; }
extern "C" int tb321fu_order_set(uint32_t order) { chip_sleep::gGraphics = order >> 4 & 3; if (order > 255) return -1; supply::gPower = order >> 6; if (supply::gPower && !supply::gPowerGcc) supply::gPowerGcc = tb_clock_window(0x100000, 0x1f4000); order &= 15; if (order == 7 || order > 14) return -1; armcpu_sleep_whole = order > 12; chip_sleep::gWords = order > 9 ? order == 12 ? 2 : 1 : 0; order = order == 11 || order == 14 ? 6 : order > 9 ? 0 : order; chip_sleep::gTry = order == 8 ? 5 : order == 9 ? 500 : 0; chip_sleep::gOrder = order > 6 ? 0 : order; return 0; }
extern "C" int tb321fu_buses_set(uint32_t mask) { supply::gWhich = mask & 127; return 0; }

uint32_t tb321fu_sleep_going(void) { return gGoing; }
uint32_t tb321fu_sleep_count(void) { return armcpu_sleep_stats.entries; }

void tb321fu_sleep_start(void) {
    uint32_t seconds = 0;
    if (PE_parse_boot_argn("platform-sleep-wake-after", &seconds, sizeof(seconds))) gTestAfter = seconds;
    thread_t thread = nullptr;
    if (kernel_thread_start(sleepThread, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
}
