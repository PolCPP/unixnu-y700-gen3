// SPDX-License-Identifier: BSD-2-Clause-Patent
// TB321FU hardware buttons (Power, VolDown via PMK8550 PON ppid 0x013; VolUp via PM8550 GPIO6 ppid 0x18d)
// over SM8650 SPMI PMIC Arbiter v7 + PDC pin 1 -> GIC SPI 481 (INTID 513). On unless buttons=0.
// From github.com/Nothing1024/y700-gen3-macos (package/Tb321fuButtons.cpp); changed here: a press with the screen off wakes it through the
// power manager and is not reported, the check during system sleep (after UniXNU-sheng's ButtonProbe.cpp), and presses from the computer.
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOPlatformExpert.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <pexpert/device_tree.h>
#include "Tb321fuPower.h"
#include "Tb321fuPowerKey.h"

// PDC and APSS_GIC_SPI_CFG, from the same project's Tb321fuTouchBoard.h
#define TB_PDC_BASE           0x0b220000ULL
#define TB_PDC_SIZE           0x2000ULL
#define TB_PDC_VERSION        0x1000u
#define TB_PDC_IRQ_CFG(pin)   (0x110u + 4u * (unsigned)(pin))
#define TB_PDC_ENABLE_BANK(p) (0x10u + 4u * ((unsigned)(p) / 32u))
#define TB_PDC_LEVEL_HIGH     4u
#define TB_PDC_CFG_ENABLE     (1u << 3)
#define TB_APSS_SPI_CFG_BASE      0x17400000ULL
#define TB_APSS_SPI_CFG_SIZE      0x1000ULL
#define TB_APSS_SPI_CFG_REG(spi)  (0x0f0u + 4u * ((unsigned)(spi) / 32u))
#define TB_APSS_SPI_CFG_BIT(spi)  (1u << ((unsigned)(spi) % 32u))

extern "C" int (*PE_halt_restart)(unsigned int type);
extern "C" uint32_t tb321fu_wdt_ending;     // 1 asks the display to go back to the boot loader's memory, 2 says it did (Display.cpp)
extern "C" boolean_t ml_get_interrupts_enabled(void);
extern "C" int armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *) __attribute__((weak_import));
extern "C" {
// [0] stage (1 mapped, 2 configured, 3 armed, <0 failed), [1] irqs, [2] reports, [3] pressed mask,
// [4] PON APID, [5] GPIO6 APID, [6] other APIDs cleared, [7] PDC ver, [8] last error, [9] spurious irqs
volatile int32_t native_buttons_stats[10];
}

namespace {
// SPMI PMIC Arbiter v7 constants (verified from TB321FU live.dts spmi@c400000)
constexpr uint64_t kCore   = 0x0c400000ULL;
constexpr uint64_t kCnfg   = 0x0c42d000ULL;
constexpr uint64_t kObsrvr = 0x0c440000ULL;
constexpr uint64_t kIntr   = 0x0c4c0000ULL;
constexpr uint64_t kChnls  = 0x0c500000ULL;

constexpr uint32_t kVerV7Min = 0x70000000u, kVerV8Min = 0x80000000u;
constexpr uint32_t kFeatures = 0x04u, kApidMask = 0x7ffu;
constexpr uint32_t kApidMap  = 0x2000u, kCnfgOwner = 0x00u;
constexpr uint32_t kObsApidStride = 0x20u, kChnlApidStride = 0x1000u;
constexpr uint32_t kCmd = 0x00u, kStatus = 0x08u, kWdata0 = 0x10u, kRdata0 = 0x18u;
constexpr uint32_t kAccEnable = 0x100u, kIrqStatus = 0x104u, kIrqClear = 0x108u;

constexpr uint32_t kPonPpid = 0x013u, kGpioPpid = 0x18du, kClockPpid = 0x061u, kAlarmPpid = 0x062u;   // rtc@6100: the clock, and its alarm
constexpr uint8_t  kAlarmBit = 1u << 1;
constexpr uint8_t  kPowerBit = 1u << 7, kResinBit = 1u << 6, kGpioBit = 1u << 0;
constexpr uint8_t  kRtSts = 0x10u, kSetType = 0x11u, kPolHigh = 0x12u, kPolLow = 0x13u, kLatchedClr = 0x14u, kEnSet = 0x15u, kLatchedSts = 0x18u;
constexpr uint32_t kPdcPin = 1u, kGicSpi = 481u, kIntid = 32u + kGicSpi;

constexpr uint32_t kReportPower = TB_BUTTON_POWER, kReportVolUp = TB_BUTTON_VOLUME_UP, kReportVolDown = TB_BUTTON_VOLUME_DOWN;

struct Window { IOMemoryMap *map; volatile uint32_t *va; };
Window gCore, gCnfg, gObs, gChn, gIntr, gPdc, gApssCfg;
uint32_t gApids = 0, gPdcVer = 0;
int gPon = -1, gGpio = -1, gClock = -1, gAlarm = -1;
int gAlarmArmed = 1;              // 0: the alarm's interrupt is on; else what went wrong
uint32_t gAlarmSaw[8];            // of the last alarm: clock then, set for, answer, PDC pin, interrupt line on, control, clock at the wake, status at the wake
volatile uint32_t gEvents = 0;
volatile uint32_t gAsked = 0;     // buttons the computer asked for, shown as one press
volatile uint32_t gWoke = 0;      // a press for the screen, new: neither that press nor its release is reported
volatile uint32_t gWanted = 0;    // the same, until the screen is on: the wish's number
volatile uint64_t gWantedAt = 0;  // ms of the processor's counter, which runs on in a sleep
volatile uint32_t gPresses = 0, gMissed = 0, gWishes = 0, gAsks = 0, gGaveUp = 0, gLitAfter = 0;   // for kern.tb321fu_wakes
PowerKey gKey;                    // buttonsIrq's, and the boot core's while it is alone
tb321fu_button_look gLook;        // of the last sleep
volatile uint32_t gProven = 0;
constexpr uint32_t kShortestPower = 420;   // ms: loginwindow ignores a power button let go within 350, and opens its menu after 1500

bool mapWindow(Window &w, uint64_t base, uint64_t size) {
    IODeviceMemory *m = IODeviceMemory::withRange(base, size);
    w.map = m ? m->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    if (m) m->release();
    w.va = w.map ? reinterpret_cast<volatile uint32_t *>(w.map->getVirtualAddress()) : nullptr;
    return w.va != nullptr;
}

volatile uint32_t *apidReg(int apid, uint32_t reg) {
    return gChn.va + (kChnlApidStride * static_cast<uint32_t>(apid) + reg) / 4u;
}

int spmiWait(volatile uint32_t *ch) {
    for (unsigned n = 0; n < 100000u; ++n) {
        uint32_t s = ch[kStatus / 4u];
        if (s & 1u) return (s & 0xeu) ? 2 : 0;
    }
    return 1;
}

int spmiRead8(int apid, uint8_t addr, uint8_t *val) {
    volatile uint32_t *ch = gObs.va + (kObsApidStride * static_cast<uint32_t>(apid)) / 4u;  // EE 0
    ch[kCmd / 4u] = (1u << 27) | (static_cast<uint32_t>(addr) << 4);
    int rc = spmiWait(ch);
    if (rc) return rc;
    *val = static_cast<uint8_t>(ch[kRdata0 / 4u]);
    return 0;
}

int spmiWrite8(int apid, uint8_t addr, uint8_t val) {
    volatile uint32_t *ch = gChn.va + (kChnlApidStride * static_cast<uint32_t>(apid)) / 4u;
    ch[kWdata0 / 4u] = val;
    ch[kCmd / 4u] = (0u << 27) | (static_cast<uint32_t>(addr) << 4);
    return spmiWait(ch);
}

void fail(int step, int err) {
    native_buttons_stats[8] = err;
    native_buttons_stats[0] = -step;
    printf("[TB321FU-BTN] fail step=%d err=%d pon=%d volup=%d pdc=0x%x\n",
           step, err, gPon, gGpio, gPdcVer);
}

int findApid(uint32_t ppid) {
    int found = -1;
    for (uint32_t i = 0; i < gApids; ++i) {
        uint32_t map = gCore.va[(kApidMap + 4u * i) / 4u];
        if (!map || ((map >> 8) & 0xfffu) != ppid) continue;
        const bool irqOwner = ((map >> 24) & 1u) != 0;
        if (irqOwner && (gCnfg.va[(kCnfgOwner + 4u * i) / 4u] & 7u) == 0u) found = static_cast<int>(i);
    }
    return found;
}

int armPeripheral(int apid, uint8_t bits, bool rising = false) {
    for (unsigned attempt = 0; ; ++attempt) {
        uint8_t type = 0, high = 0, low = 0;
        int rc = spmiRead8(apid, kSetType, &type);
        unsigned step = 1;
        if (!rc) { step = 2; rc = spmiRead8(apid, kPolHigh, &high); }
        if (!rc) { step = 3; rc = spmiRead8(apid, kPolLow, &low); }
        if (!rc) { step = 4; rc = spmiWrite8(apid, kSetType, type | bits); }
        if (!rc) { step = 5; rc = spmiWrite8(apid, kPolHigh, high | bits); }
        if (!rc) { step = 6; rc = spmiWrite8(apid, kPolLow, rising ? low & ~bits : low | bits); }
        if (!rc) { step = 7; rc = spmiWrite8(apid, kLatchedClr, bits); }
        if (!rc) { step = 8; rc = spmiWrite8(apid, kEnSet, bits); }
        if (!rc) { *apidReg(apid, kAccEnable) = 1u; __asm__ volatile("dsb sy" ::: "memory"); return 0; }
        if (attempt == 3u) return static_cast<int>((step << 2) | static_cast<unsigned>(rc));
        IOSleep(25);
    }
}

// The power chip's clock and its alarm (after Opd2515PmicIrq.cpp; Linux: rtc-pm8xxx.c), on the same line as the power button: they run on whatever the
// big chip does. Only for test sleeps.
int clockNow(uint32_t *seconds) {
    uint8_t b[4] = {}, again = 0;
    if (gClock < 0) return -2;
    for (unsigned tries = 0; tries < 3; ++tries) {
        int rc = 0;
        for (uint32_t i = 0; i < 4u && !rc; ++i) rc = spmiRead8(gClock, static_cast<uint8_t>(0x48u + i), &b[i]);
        if (!rc) rc = spmiRead8(gClock, 0x48u, &again);
        if (rc) return rc;
        if (again == b[0]) break;
    }
    *seconds = b[0] | b[1] << 8 | b[2] << 16 | static_cast<uint32_t>(b[3]) << 24;
    return 0;
}
void alarmOff() {
    (void)spmiWrite8(gAlarm, 0x46u, 0u);
    (void)spmiWrite8(gAlarm, 0x48u, 1u);
}
volatile uint32_t gRang;         // the alarm's status as it rang with the system awake, and bit 31
uint32_t alarmTake() {   // what fired, cleared
    const uint32_t st = *apidReg(gAlarm, kIrqStatus);
    if (!st) return 0;
    if (st & kAlarmBit) alarmOff();
    (void)spmiWrite8(gAlarm, kLatchedClr, static_cast<uint8_t>(st));
    *apidReg(gAlarm, kIrqClear) = st;
    return st;
}

uint64_t counterMs() {
    uint64_t ticks, hz;
    __asm__ volatile("isb\n\tmrs %0, cntvct_el0\n\tmrs %1, cntfrq_el0" : "=r"(ticks), "=r"(hz));
    return hz ? ticks / (hz / 1000) : 0;
}

// The screen is off, or macOS is on its way there: a press now is for the screen.
bool dark() { return tb321fu_bl_screen_off() || tb321fu_sleep_under_way(); }

// Any context. Until the screen is on no sleep lasts (Tb321fuSleep.cpp), and the thread asks macOS for it.
void want() {
    __atomic_store_n(&gWantedAt, counterMs(), __ATOMIC_RELAXED);
    static uint32_t number;
    if (!__atomic_exchange_n(&gWanted, __atomic_add_fetch(&number, 1u, __ATOMIC_RELAXED), __ATOMIC_ACQ_REL)) __atomic_fetch_add(&gWishes, 1u, __ATOMIC_RELAXED);
    __atomic_store_n(&gWoke, 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&gProven, 1u, __ATOMIC_RELEASE);
    tb321fu_sleep_timer();
}

PerMinute gLineRate, gPassRate;     // the interrupt, and the thread's rounds
constexpr uint32_t kTooManyPasses = 3000;     // a minute; a wish for the screen makes 600

// Here and not in the thread: a short press can be over before the thread runs, and the system can be asleep by then.
void powerIrq() {
    uint8_t now = 0;
    int rc = 1;
    for (unsigned tries = 0; tries < 3u && rc; ++tries) rc = spmiRead8(gPon, kRtSts, &now);
    const PowerKey::Edge edge = gKey.step(rc ? -1 : (now & kPowerBit) != 0);
    if (edge == PowerKey::Released) return;
    __atomic_store_n(&gProven, 1u, __ATOMIC_RELEASE);
    __atomic_fetch_add(edge == PowerKey::Missed ? &gMissed : &gPresses, 1u, __ATOMIC_RELAXED);
    if (dark()) want();
}

void buttonsIrq(void *) {
    (void)gLineRate.one(counterMs());
    bool ours = false;
    for (uint32_t word = 0; word * 32u < gApids; ++word) {
        uint32_t pending = gIntr.va[word];
        while (pending) {
            const int apid = static_cast<int>(word * 32u + static_cast<uint32_t>(__builtin_ctz(pending)));
            pending &= pending - 1u;
            if (apid == gAlarm) {
                __atomic_store_n(&gRang, alarmTake() | 1u << 31, __ATOMIC_RELEASE);
                ours = true;
                continue;
            }
            if (apid != gPon && apid != gGpio) {
                *apidReg(apid, kIrqClear) = 0xffu;
                native_buttons_stats[6] = native_buttons_stats[6] + 1;
                continue;
            }
            const uint32_t st = *apidReg(apid, kIrqStatus);
            *apidReg(apid, kIrqClear) = st;
            if (st) (void)spmiWrite8(apid, kLatchedClr, static_cast<uint8_t>(st));
            if (apid == gPon && (st & kPowerBit)) powerIrq();
            ours = true;
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    static uint32_t idle = 0;
    if (!ours) {
        native_buttons_stats[9] = native_buttons_stats[9] + 1;
        if (++idle >= 1000u) {
            if (gPdcVer >= 0x30200u) gPdc.va[TB_PDC_IRQ_CFG(kPdcPin) / 4u] = TB_PDC_LEVEL_HIGH;
            else gPdc.va[TB_PDC_ENABLE_BANK(kPdcPin) / 4u] &= ~(1u << (kPdcPin % 32u));
            __asm__ volatile("dsb sy" ::: "memory");
            native_buttons_stats[0] = -9;
        }
        return;
    }
    idle = 0;
    native_buttons_stats[1] = native_buttons_stats[1] + 1;
    __atomic_fetch_add(&gEvents, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&gEvents);
}

uint32_t readPressed() {
    uint8_t pon = 0, gpio = 0xffu;
    uint32_t mask = 0;
    if (!spmiRead8(gPon, kRtSts, &pon)) {
        if (pon & kPowerBit) mask |= kReportPower;
        if (pon & kResinBit) mask |= kReportVolDown;
    }
    if (gGpio >= 0 && !spmiRead8(gGpio, kRtSts, &gpio) && !(gpio & kGpioBit)) {
        mask |= kReportVolUp;
    }
    return mask;
}

// Restart and Shut Down from macOS. The UEFI writes "fastboot" into the power chip's restart note at every start, so that a hang ends in the
// fastboot screen (DeadManLib.c); an orderly restart clears the note first, or the tablet would stop there. A panic keeps the old way.
constexpr uint32_t kSdamPpid = 0x071u;
constexpr uint8_t kSdamType = 0x04u, kSdamNote = 0x48u, kSdamKeep = 0x01u;
int gSdam = -1;
bool gPsciHvc = false;

int haltRestart(unsigned int type) {
    if (type != kPEHaltCPU && type != kPERestartCPU) return -1;
    // With the display still reading through its own page tables the chip comes up in its emergency mode (Display.cpp, displayQuiet).
    if (!preemption_enabled() || !ml_get_interrupts_enabled()) return -1;
    __atomic_store_n(&tb321fu_wdt_ending, 1, __ATOMIC_RELEASE);
    unsigned waited = 0;
    for (; waited < 100u && __atomic_load_n(&tb321fu_wdt_ending, __ATOMIC_ACQUIRE) != 2; ++waited) IOSleep(50);
    printf("tb321fu power: display %s after %u ms\n", waited < 100u ? "quiet" : "NOT quiet", waited * 50u);
    uint8_t before = 0, after = 0;
    int rc = gSdam < 0 ? -1 : spmiRead8(gSdam, kSdamNote, &before);
    if (!rc) rc = spmiWrite8(gSdam, kSdamNote, before & kSdamKeep);
    if (!rc) rc = spmiRead8(gSdam, kSdamNote, &after);
    printf("tb321fu power: %s, restart note 0x%02x -> 0x%02x, error %d\n", type == kPEHaltCPU ? "off" : "restart", before, after, rc);
    register uint64_t x0 __asm__("x0") = type == kPEHaltCPU ? 0x84000008u : 0x84000009u;   // PSCI SYSTEM_OFF, SYSTEM_RESET
    register uint64_t x1 __asm__("x1") = 0;
    register uint64_t x2 __asm__("x2") = 0;
    register uint64_t x3 __asm__("x3") = 0;
    if (gPsciHvc) __asm__ volatile("dsb sy\n\thvc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : : "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    else __asm__ volatile("dsb sy\n\tsmc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : : "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    printf("tb321fu power: PSCI returned %d\n", static_cast<int32_t>(x0));
    return -1;
}

void registerHaltRestart() {
    for (uint32_t i = 0; i < gApids && gSdam < 0; ++i) {
        const uint32_t map = gCore.va[(kApidMap + 4u * i) / 4u];
        if (map && ((map >> 8) & 0xfffu) == kSdamPpid && (gCnfg.va[(kCnfgOwner + 4u * i) / 4u] & 7u) == 0u) gSdam = static_cast<int>(i);
    }
    uint8_t type = 0, subtype = 0, note = 0;
    if (gSdam >= 0 && (spmiRead8(gSdam, kSdamType, &type) || spmiRead8(gSdam, kSdamType + 1u, &subtype) || type != 0x2eu || subtype != 0x01u || spmiRead8(gSdam, kSdamNote, &note)))
        gSdam = -1;
    DTEntry node = nullptr;
    const void *method = nullptr;
    unsigned size = 0;
    const bool psci = SecureDTLookupEntry(nullptr, "/psci", &node) == kSuccess && node && SecureDTGetProperty(node, "method", &method, &size) == kSuccess &&
                      method && size >= 3u && (!memcmp(method, "smc", 3) || !memcmp(method, "hvc", 3));
    if (psci) gPsciHvc = !memcmp(method, "hvc", 3);
    if (psci && !PE_halt_restart) PE_halt_restart = haltRestart;
    printf("tb321fu power: restart and shut down %s, psci %s, restart note at %d is 0x%02x\n", PE_halt_restart == haltRestart ? "registered" : "NOT registered",
           psci ? (gPsciHvc ? "hvc" : "smc") : "missing", gSdam, note);
}

bool setup() {
    if (!mapWindow(gCore, kCore, 0x3000) || !mapWindow(gCnfg, kCnfg, 0x4000) ||
        !mapWindow(gIntr, kIntr, 0x1000) || !mapWindow(gPdc, TB_PDC_BASE, TB_PDC_SIZE) ||
        !mapWindow(gApssCfg, TB_APSS_SPI_CFG_BASE, TB_APSS_SPI_CFG_SIZE)) {
        fail(1, -12); return false;
    }
    const uint32_t ver = gCore.va[0];
    gApids = gCore.va[kFeatures / 4u] & kApidMask;
    if (ver < kVerV7Min || ver >= kVerV8Min || !gApids || gApids > 1024u) {
        fail(2, static_cast<int>(ver)); return false;
    }
    if (!mapWindow(gObs, kObsrvr, ((uint64_t)kObsApidStride * gApids + 0xfffULL) & ~0xfffULL) ||
        !mapWindow(gChn, kChnls, (uint64_t)kChnlApidStride * gApids)) {
        fail(3, -12); return false;
    }
    registerHaltRestart();
    gPon = findApid(kPonPpid);
    gGpio = findApid(kGpioPpid);
    native_buttons_stats[4] = gPon;
    native_buttons_stats[5] = gGpio;
    if (gPon < 0) { fail(4, -2); return false; }

    int rc = armPeripheral(gPon, kPowerBit | kResinBit);
    if (!rc && gGpio >= 0) rc = armPeripheral(gGpio, kGpioBit);
    if (rc) { fail(5, rc); return false; }
    for (uint32_t i = 0; i < gApids; ++i)
        if (const uint32_t map = gCore.va[(kApidMap + 4u * i) / 4u]; map && ((map >> 8) & 0xfffu) == kClockPpid) gClock = static_cast<int>(i);
    gAlarm = findApid(kAlarmPpid);
    if (gAlarm >= 0) {
        // What a sleep that never ended left there: the power chip goes through a restart by the watchdog.
        static const uint8_t at[] = {0x10, 0x18, 0x15, 0x46, 0x40, 0x41, 0x42, 0x43};
        uint8_t v[8] = {};
        for (unsigned i = 0; i < 8; ++i) (void)spmiRead8(gAlarm, at[i], &v[i]);
        printf("[TB321FU-BTN] the alarm as found: now %x, latched %x, on %x, control %x, for %u\n", v[0], v[1], v[2], v[3], v[4] | v[5] << 8 | v[6] << 16 | static_cast<uint32_t>(v[7]) << 24);
        alarmOff();
        gAlarmArmed = armPeripheral(gAlarm, kAlarmBit, true);
    }
    uint32_t seconds = 0;
    const int read = clockNow(&seconds);
    uint64_t since, hz;
    __asm__ volatile("isb\n\tmrs %0, cntvct_el0\n\tmrs %1, cntfrq_el0" : "=r"(since), "=r"(hz));
    printf("[TB321FU-BTN] the power chip's clock: channel %d, alarm %d (%d), %u s (%d), %llu s after the reset\n", gClock, gAlarm, gAlarmArmed, seconds, read, since / hz);

    gPdcVer = gPdc.va[TB_PDC_VERSION / 4u];
    native_buttons_stats[7] = static_cast<int32_t>(gPdcVer);
    // Mask PDC pin 1, set LEVEL_HIGH and APSS_GIC_SPI_CFG bit = 1 (level)
    if (gPdcVer >= 0x30200u) gPdc.va[TB_PDC_IRQ_CFG(kPdcPin) / 4u] = TB_PDC_LEVEL_HIGH;
    else {
        gPdc.va[TB_PDC_ENABLE_BANK(kPdcPin) / 4u] &= ~(1u << (kPdcPin % 32u));
        gPdc.va[TB_PDC_IRQ_CFG(kPdcPin) / 4u] = TB_PDC_LEVEL_HIGH;
    }
    const uint32_t spiReg = TB_APSS_SPI_CFG_REG(kGicSpi);
    const uint32_t spiBit = TB_APSS_SPI_CFG_BIT(kGicSpi);
    gApssCfg.va[spiReg / 4u] |= spiBit;
    __asm__ volatile("dsb sy" ::: "memory");
    native_buttons_stats[0] = 2;

    if (!armcpu_spi_attach) { fail(6, -78); return false; }
    for (unsigned tries = 0; ; ++tries) {
        rc = armcpu_spi_attach(kIntid, false, buttonsIrq, nullptr, nullptr, nullptr);
        if (rc != kIOReturnNotReady || tries >= 240u) break;
        IOSleep(250);
    }
    if (rc) { fail(6, rc); return false; }

    if (gPdcVer >= 0x30200u) gPdc.va[TB_PDC_IRQ_CFG(kPdcPin) / 4u] = TB_PDC_CFG_ENABLE | TB_PDC_LEVEL_HIGH;
    else gPdc.va[TB_PDC_ENABLE_BANK(kPdcPin) / 4u] |= (1u << (kPdcPin % 32u));
    __asm__ volatile("dsb sy" ::: "memory");
    native_buttons_stats[0] = 3;
    printf("[TB321FU-BTN] armed: spmi=0x%08x apids=%u pon=%d volup=%d pdc=0x%x intid=%u\n",
           ver, gApids, gPon, gGpio, gPdcVer, kIntid);
    return true;
}

void show(uint32_t mask) {
    native_buttons_stats[3] = static_cast<int32_t>(mask);
    if (native_buttons_post(mask)) native_buttons_stats[2] = native_buttons_stats[2] + 1;
}

void userActive() {
    if (IOPMrootDomain *root = IOService::getPMRootDomain()) root->requestUserActive(root, "tb321fu power button");
}

void waitForEvent(uint32_t &seen) {
    if (tb321fu_buttons_wanted()) {      // look again soon whether the screen is on
        uint64_t deadline;
        clock_interval_to_deadline(100, kMillisecondScale, &deadline);
        assert_wait_deadline((event_t)&gEvents, THREAD_UNINT, deadline);
    } else assert_wait((event_t)&gEvents, THREAD_UNINT);
    if (gEvents != seen) clear_wait(current_thread(), THREAD_AWAKENED);
    else thread_block(THREAD_CONTINUE_NULL);
    seen = gEvents;
}

// macOS does not listen to the power button while its lock screen shows somebody else's window (our PIN screen). A short press that has not
// begun a sleep after a second and a half begins it here. A long one is left to macOS: it opens a menu.
void sleepAnyway(uint32_t going) {
    const uint32_t events = gEvents;
    for (unsigned ms = 0; ms < 1500; ms += 50) {
        IOSleep(50);
        if (tb321fu_sleep_going() != going || tb321fu_bl_screen_off() || gEvents != events || tb321fu_buttons_wanted()) return;
    }
    IOPMrootDomain *root = IOService::getPMRootDomain();
    printf("[TB321FU-BTN] macOS did not take the power button, sleeping\n");
    if (root) (void)root->sleepSystem();
}

// Asks macOS for the screen until it is on: a question while the system falls asleep is not heard, one in a dark wake makes it a full one.
void followWish(ScreenWish &wish) {
    uint32_t mine = __atomic_load_n(&gWanted, __ATOMIC_ACQUIRE);
    if (!mine) return;
    const uint64_t since = __atomic_load_n(&gWantedAt, __ATOMIC_RELAXED), now = counterMs();
    const ScreenWish::Act act = wish.step(dark(), since, now);
    if (act == ScreenWish::Nothing) return;
    if (act == ScreenWish::Ask) {
        __atomic_fetch_add(&gAsks, 1u, __ATOMIC_RELAXED);
        userActive();
        return;
    }
    if (!__atomic_compare_exchange_n(&gWanted, &mine, 0u, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return;   // pressed again just now
    tb321fu_sleep_timer();
    gLitAfter = act == ScreenWish::Done ? static_cast<uint32_t>(now - since) : ~0u;
    if (act == ScreenWish::GiveUp) gGaveUp = gGaveUp + 1;
    if (act == ScreenWish::GiveUp || wish.asks > 2) printf("[TB321FU-BTN] the screen is %s %llu ms after the press, asked %u times\n", act == ScreenWish::Done ? "on" : "NOT on", now - since, wish.asks);
}

void buttonsThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "tb321fu-buttons");
    uint32_t seen = gEvents, last = 0;
    const bool armed = setup();
    bool swallow = false;   // the press now down only turned the screen on
    ScreenWish wish;
    uint64_t pressed = 0;
    uint32_t going = 0;
    for (;;) {
        if (gPassRate.one(counterMs()) == kTooManyPasses)
            printf("[TB321FU-BTN] this thread does not rest: %u rounds and %u interrupts in this minute, wish %x\n", gPassRate.now, gLineRate.now, tb321fu_buttons_wanted());
        if (const uint32_t rang = __atomic_exchange_n(&gRang, 0u, __ATOMIC_ACQ_REL)) {
            uint32_t seconds = 0;
            (void)clockNow(&seconds);
            printf("[TB321FU-BTN] the alarm rang, status %x, for %u, at %u\n", rang & 0xffu, gAlarmSaw[1], seconds);
        }
        if (const uint32_t asked = __atomic_exchange_n(&gAsked, 0u, __ATOMIC_ACQ_REL)) {
            const bool off = dark();
            printf("[TB321FU-BTN] press %x from the computer, screen %s\n", asked, off ? "off" : "on");
            if (off && (asked & kReportPower)) want();
            else {
                const uint32_t going = tb321fu_sleep_going();
                show(asked);
                IOSleep(asked & kReportPower ? kShortestPower : 80);
                show(0);
                if (asked & kReportPower) sleepAnyway(going);
            }
        }
        if (__atomic_exchange_n(&gWoke, 0u, __ATOMIC_ACQ_REL)) {
            swallow = true;
            wish.begin();
        }
        followWish(wish);
        uint32_t mask = armed ? readPressed() : 0;
        if (mask & kReportPower) __atomic_store_n(&gProven, 1u, __ATOMIC_RELEASE);
        if (mask != last) {
            if (native_buttons_stats[1] < 40) printf("[TB321FU-BTN] buttons %x, screen %s\n", mask, tb321fu_bl_screen_off() ? "off" : "on");
            if ((mask & ~last & kReportPower) && !swallow && dark()) {
                swallow = true;
                want();
                last = mask;
                continue;
            }
            last = mask;
        }
        if (swallow) {
            if (!(mask & kReportPower)) swallow = false;
            mask &= ~kReportPower;
        }
        const uint32_t shown = static_cast<uint32_t>(native_buttons_stats[3]);
        bool brief = false;
        if (mask & ~shown & kReportPower) { pressed = mach_absolute_time(); going = tb321fu_sleep_going(); }
        if (shown & ~mask & kReportPower) {
            uint64_t ns = 0;
            absolutetime_to_nanoseconds(mach_absolute_time() - pressed, &ns);
            if (ns / 1000000 < kShortestPower) IOSleep(kShortestPower - static_cast<uint32_t>(ns / 1000000));
            brief = ns / 1000000 < 1200 && !mask;
        }
        if (mask != shown) show(mask);
        if (brief) sleepAnyway(going);
        waitForEvent(seen);
    }
}
}  // namespace

void tb321fu_buttons_press(uint32_t buttons) {
    __atomic_store_n(&gAsked, buttons & (kReportPower | kReportVolUp | kReportVolDown), __ATOMIC_RELEASE);
    __atomic_fetch_add(&gEvents, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&gEvents);
}

// The boot core alone with interrupts masked, the button line pending. A volume button and any other peripheral on the bus are only
// cleared. A press of the power button is left for buttonsIrq to take after the wake.
int tb321fu_buttons_sleep_check(void) {
    gLook.asked++;
    if (native_buttons_stats[0] != 3) return 0;
    for (uint32_t word = 0; word * 32u < gApids; ++word) {
        uint32_t pending = gIntr.va[word];
        while (pending) {
            const int apid = static_cast<int>(word * 32u + static_cast<uint32_t>(__builtin_ctz(pending)));
            pending &= pending - 1u;
            if (apid == gAlarm) {
                gAlarmSaw[7] = alarmTake();
                if (gAlarmSaw[7] & kAlarmBit) return 2;
                continue;
            }
            if (apid != gPon && apid != gGpio) {
                gLook.other = static_cast<uint32_t>(apid);
                *apidReg(apid, kIrqClear) = 0xffu;
                continue;
            }
            const uint32_t latched = *apidReg(apid, kIrqStatus);
            if (apid == gPon) gLook.power |= latched;
            if (apid == gGpio || (latched & kResinBit)) gLook.volume |= latched;
            uint8_t now = 0;
            if (apid == gPon && ((latched & kPowerBit) || (!spmiRead8(gPon, kRtSts, &now) && (now & kPowerBit)))) {
                want();
                return 1;
            }
            *apidReg(apid, kIrqClear) = latched;
            if (latched) (void)spmiWrite8(apid, kLatchedClr, static_cast<uint8_t>(latched));
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    return 0;
}

void tb321fu_buttons_sleep_begin(void) { gLook = {}; }

// Whatever ended the sleep: the interrupt line may not have shown the button yet as the core came back, or something else came first. Three places
// know of a press: the bus controller, the button's own record, and the button.
bool tb321fu_buttons_sleep_end(struct tb321fu_button_look *look) {
    bool pressed = false;
    if (native_buttons_stats[0] == 3) {
        uint8_t latched = 0, now = 0;
        gLook.arbiter = *apidReg(gPon, kIrqStatus);
        if (!spmiRead8(gPon, kLatchedSts, &latched)) gLook.latched = latched;
        if (!spmiRead8(gPon, kRtSts, &now)) gLook.now = now;
        pressed = ((gLook.arbiter | latched | now) & kPowerBit) != 0;
        if (pressed && !(gLook.arbiter & kPowerBit)) {      // buttonsIrq will not hear of it, and with the record left standing of no later press either
            if (latched & kPowerBit) (void)spmiWrite8(gPon, kLatchedClr, kPowerBit);
            gKey.down = (now & kPowerBit) != 0;
        }
        if (pressed) want();
        __asm__ volatile("dsb sy" ::: "memory");
    }
    *look = gLook;
    return pressed;
}

bool tb321fu_buttons_wanted(void) { return __atomic_load_n(&gWanted, __ATOMIC_ACQUIRE) != 0; }
void tb321fu_buttons_kick(void) {
    __atomic_fetch_add(&gEvents, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&gEvents);
}
uint32_t tb321fu_buttons_tell(char *text, uint32_t size) {
    const uint64_t at = __atomic_load_n(&gWantedAt, __ATOMIC_RELAXED);
    PerMinute line = gLineRate, pass = gPassRate;
    line.roll(counterMs());
    pass.roll(counterMs());
    const int n = snprintf(text, size, "power button: %u presses, %u too short to see, %u for the screen, macOS asked %u times, given up %u; the last for the screen %llu s ago, %s %u ms\n"
                           "this minute, the one before, the most in a minute: interrupts %u %u %u, rounds of the button thread %u %u %u\n",
                           gPresses, gMissed, gWishes, gAsks, gGaveUp, at ? (counterMs() - at) / 1000 : 0ull,
                           !at ? "none" : tb321fu_buttons_wanted() ? "still wanted" : gLitAfter == ~0u ? "NOT on" : "on after", gLitAfter == ~0u ? 0 : gLitAfter,
                           line.now, line.before, line.most, pass.now, pass.before, pass.most);
    return n < 0 ? 0 : static_cast<uint32_t>(n) < size ? static_cast<uint32_t>(n) : size - 1;
}

// The boot core alone, interrupts masked: the alarm so many seconds from now, 0 off.
int tb321fu_alarm_set(uint32_t seconds) {
    if (native_buttons_stats[0] != 3 || gAlarmArmed) return -2;
    if (!seconds) { (void)clockNow(&gAlarmSaw[6]); alarmOff(); return 0; }
    for (uint32_t &w : gAlarmSaw) w = 0;
    alarmOff();
    (void)spmiWrite8(gAlarm, kLatchedClr, kAlarmBit);
    *apidReg(gAlarm, kIrqClear) = 0xffu;
    int rc = clockNow(&gAlarmSaw[0]);
    gAlarmSaw[1] = gAlarmSaw[0] + seconds;
    for (uint32_t i = 0; i < 4u && !rc; ++i) rc = spmiWrite8(gAlarm, static_cast<uint8_t>(0x40u + i), static_cast<uint8_t>(gAlarmSaw[1] >> (8u * i)));
    if (!rc) rc = spmiWrite8(gAlarm, 0x46u, 0x80u);
    uint8_t control = 0;
    if (!rc) rc = spmiRead8(gAlarm, 0x46u, &control);
    if (!rc && !(control & 0x80u)) rc = -5;
    gAlarmSaw[2] = static_cast<uint32_t>(rc);
    gAlarmSaw[3] = gPdc.va[TB_PDC_IRQ_CFG(kPdcPin) / 4u];
    gAlarmSaw[5] = control | *apidReg(gAlarm, kAccEnable) << 8;
    return rc;
}
void tb321fu_alarm_line(uint32_t on) { gAlarmSaw[4] = on; }
void tb321fu_alarm_report(void) {
    printf("[TB321FU-SLEEP] the power chip's alarm: at %u for %u (answer %d), pin %x, line %x, control %x; at the wake %u, status %x\n", gAlarmSaw[0], gAlarmSaw[1],
           static_cast<int>(gAlarmSaw[2]), gAlarmSaw[3], gAlarmSaw[4], gAlarmSaw[5], gAlarmSaw[6], gAlarmSaw[7]);
}

bool tb321fu_buttons_ready(void) { return native_buttons_stats[0] == 3; }
bool tb321fu_buttons_proven(void) { return tb321fu_buttons_ready() && __atomic_load_n(&gProven, __ATOMIC_ACQUIRE); }

void tb321fu_buttons_start(void) {
    unsigned enabled = 1;
    PE_parse_boot_argn("buttons", &enabled, sizeof(enabled));
    if (enabled != 1u || native_buttons_stats[0]) return;
    native_buttons_stats[0] = 1;
    thread_t th = nullptr;
    if (kernel_thread_start(buttonsThread, nullptr, &th) == KERN_SUCCESS) thread_deallocate(th);
    else fail(7, -12);
}
