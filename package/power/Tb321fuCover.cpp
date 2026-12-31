// SPDX-License-Identifier: BSD-2-Clause-Patent
// The cover's magnet (kern.tb321fu_cover, off until set): closing puts the tablet to sleep, opening wakes it.
//
// The sensor is a ROHM bu52053nvx on TLMM pin 65 (lanai_bu52053nvx_0_kirby.json of the tablet's own sensor files: dri_irq_num 65, a chip pin),
// powered and set up by the sensor hub, which gets a request for "hall" while the switch is on so that it keeps the sensor powered. The pin
// itself can be read by every processor, with the hub asleep too. Pin 65 is wired to the wake controller's pin 108 (sm8650_pdc_map in
// Linux's pinctrl-sm8650.c), and that to SPI 609 + 108 - 94 = 623 (qcom,pdc-ranges). Both edges raise it, so a magnet that stays near is
// silent. The rules are in Tb321fuCoverLogic.h; the idea of a sleep through the power manager is from UniXNU-tb710fu's Tb710fuInputProbe.cpp.
//
// Written: bit 7 (wake-up) of the pin's interrupt register, the controller's configuration of pin 108 and the type bit of SPI 623, and only
// from switch position 2 on. Never written: the pin's own configuration, which is the hub's.
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOKitKeysPrivate.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include "Tb321fuCoverLogic.h"
#include "Tb321fuExtras.h"
#include "Tb321fuPower.h"

extern "C" int armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *) __attribute__((weak_import));
extern "C" void armcpu_sleep_wake_after(uint32_t seconds);

namespace {
constexpr uint64_t kShutMs = 15000;   // screen on this long with the cover still closed: touch counts again
constexpr uint64_t kPinPage = 0x0f100000ULL + 0x1000u * 65u;   // the pins begin 0x100000 into pinctrl@f000000, as every other driver here has it
constexpr uint32_t kPinCtl = 0x0u, kPinIo = 0x4u, kPinIntr = 0x8u;
constexpr uint32_t kCtlMux = 0xfu << 2, kCtlOut = 1u << 9, kIntrWakePresent = 1u << 6, kIntrWakeOn = 1u << 7;
constexpr uint64_t kPdcBase = 0x0b220000ULL, kSpiCfgBase = 0x17400000ULL;
constexpr uint32_t kPdcPin = 108u, kSpi = 623u;
constexpr uint32_t kPdcVersion = 0x1000u, kPdcCfg = 0x110u + 4u * kPdcPin, kPdcBank = 0x10u + 4u * (kPdcPin / 32u);
constexpr uint32_t kPdcEdgeBoth = 3u, kPdcOn = 1u << 3, kPdcBankBit = 1u << (kPdcPin % 32u);
constexpr uint32_t kSpiCfg = 0x0f0u + 4u * (kSpi / 32u), kSpiLevel = 1u << (kSpi % 32u);
static_assert(TB_COVER_INTID == 32u + kSpi, "one number for the interrupt");

volatile uint32_t *gPin, *gPdc, *gCfg;
bool gAttached = false, gArmed = false;
uint32_t gVersion = 0;
volatile uint32_t gEvents, gIrqs, gOpened, gGoing, gLate, gTestAfter, gBurst;
volatile uint64_t gBurstAt;
volatile uint64_t gShut;          // since when the cover holds the touch screen still (nowMs, never 0), 0: it does not
int gHub = -1;                    // the hub's last word, for the log
CoverSleep gAsleep;               // the boot core alone
uint32_t gPinArmed, gPdcArmed;                       // what the interrupt was switched on with
volatile uint32_t gPinLost, gPinFound, gPdcFound;    // how often something else had changed that, and the last values found

uint32_t rd(volatile uint32_t *page, uint32_t at)
{
    uint32_t value;
    __asm__ volatile("ldr %w0, [%1]" : "=r"(value) : "r"(page + at / 4u) : "memory");
    return value;
}
void wr(volatile uint32_t *page, uint32_t at, uint32_t value)
{
    __asm__ volatile("str %w0, [%1]\n\tdsb sy" : : "r"(value), "r"(page + at / 4u) : "memory");
}
// Low while a magnet is near, whichever pole (ROHM's omnipolar Hall sensors pull their output low). The hub's word is then 1, and 0 with the
// magnet away. Seen on the tablet, 2026-12-31: the line rests high for minutes with no magnet there.
int closed() {return int(~rd(gPin, kPinIo) & 1u);}
uint64_t counterMs()
{
    uint64_t ticks, hz;
    __asm__ volatile("isb\n\tmrs %0, cntvct_el0\n\tmrs %1, cntfrq_el0" : "=r"(ticks), "=r"(hz));
    return hz ? ticks / (hz / 1000) : 0;
}

volatile uint32_t *map(uint64_t base, uint64_t size, IOOptionBits more)
{
    IODeviceMemory *memory = IODeviceMemory::withRange(base, size);
    IOMemoryMap *mapped = memory ? memory->map(kIOMapAnywhere | kIOMapInhibitCache | more) : nullptr;   // kept for good
    OSSafeReleaseNULL(memory);
    return mapped ? reinterpret_cast<volatile uint32_t *>(mapped->getVirtualAddress()) : nullptr;
}

void pdc(bool on)
{
    if (gVersion >= 0x30200u) {
        wr(gPdc, kPdcCfg, kPdcEdgeBoth | (on ? kPdcOn : 0u));
    } else {
        const uint32_t bank = rd(gPdc, kPdcBank);
        wr(gPdc, kPdcCfg, kPdcEdgeBoth);
        wr(gPdc, kPdcBank, on ? bank | kPdcBankBit : bank & ~kPdcBankBit);
    }
}

// The sensor hub reads the same pin. When it lets go of the sensor, the pin may stop telling the wake controller anything: put it back.
void keep()
{
    if (!gArmed || gBurst >= 500u) {     // switched off on purpose
        return;
    }
    const uint32_t pin = rd(gPin, kPinIntr), line = rd(gPdc, kPdcCfg);
    gPinFound = pin;
    gPdcFound = line;
    if (pin != gPinArmed || line != gPdcArmed) {
        gPinLost = gPinLost + 1;
        wr(gPin, kPinIntr, gPinArmed);
        wr(gPdc, kPdcCfg, gPdcArmed);
    }
}

void coverIrq(void *)
{
    const uint64_t now = counterMs();
    // A cover opened while the system is on its way into sleep: that sleep ends by the timer at once.
    if (__atomic_load_n(&gGoing, __ATOMIC_ACQUIRE)) {
        const bool open = !closed();
        __atomic_store_n(&gLate, open ? 1u : 0u, __ATOMIC_RELEASE);
        armcpu_sleep_wake_after(open ? 1u : gTestAfter);   // read once interrupts are off
    }
    if (now - gBurstAt > 1000) {
        gBurstAt = now;
        gBurst = 0;
    }
    gBurst = gBurst + 1;
    if (gBurst == 500u) {
        pdc(false);               // the thread says so and goes back to watching
    }
    __atomic_fetch_add(&gIrqs, 1u, __ATOMIC_RELEASE);
    __atomic_fetch_add(&gEvents, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&gEvents);
}

// Only reads: is this the pin the sensor files speak of, an input that software can read and the wake controller sees?
bool look()
{
    static bool good = false;
    if (gPin) {
        return good;
    }
    gPin = map(kPinPage, 0x1000, kIOMapReadOnly);
    if (!gPin) {
        printf("tb321fu cover: pin 65 not mapped\n");
        return false;
    }
    const uint32_t ctl = rd(gPin, kPinCtl), intr = rd(gPin, kPinIntr);
    good = !(ctl & (kCtlMux | kCtlOut)) && (intr & kIntrWakePresent);
    printf("tb321fu cover: pin 65 ctl 0x%x interrupt 0x%x level %u, %s\n", ctl, intr, rd(gPin, kPinIo) & 1u,
           good ? "as expected" : "NOT an input with a wake line, left alone");
    return good;
}

bool arm()
{
    if (gArmed) {
        return true;
    }
    if (!gPdc) {
        gPdc = map(kPdcBase, 0x2000, 0);
        gCfg = map(kSpiCfgBase, 0x1000, 0);
    }
    volatile uint32_t *pin = map(kPinPage, 0x1000, 0);
    if (!gPdc || !gCfg || !pin || !armcpu_spi_attach || !tb321fu_buttons_ready()) {   // the buttons use the same controller, and wake too
        printf("tb321fu cover: interrupt not possible, buttons %s\n", tb321fu_buttons_ready() ? "ready" : "NOT ready");
        return false;
    }
    gPin = pin;
    gVersion = rd(gPdc, kPdcVersion);
    pdc(false);
    wr(gCfg, kSpiCfg, rd(gCfg, kSpiCfg) & ~kSpiLevel);
    const uint32_t before = rd(pin, kPinIntr);
    if (!(before & kIntrWakeOn)) {
        wr(pin, kPinIntr, before | kIntrWakeOn);
    }
    int rc = 0;
    if (!gAttached) {
        rc = armcpu_spi_attach(TB_COVER_INTID, true, coverIrq, nullptr, nullptr, nullptr);
        gAttached = !rc;
    }
    if (!rc) {
        pdc(true);
        gBurst = 0;
        gPinArmed = rd(pin, kPinIntr);
        gPdcArmed = rd(gPdc, kPdcCfg);
        gArmed = true;
    }
    printf("tb321fu cover: interrupt %u %s (%d), wake controller 0x%x: 0x%x, pin 0x%x -> 0x%x\n", TB_COVER_INTID, rc ? "NOT on" : "on", rc,
           gVersion, rd(gPdc, kPdcCfg), before, rd(pin, kPinIntr));
    return gArmed;
}

uint64_t nowMs()
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000000u;
}

void pause(uint32_t &seen, uint32_t ms)
{
    if (ms) {
        uint64_t deadline;
        clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
        assert_wait_deadline((event_t)&gEvents, THREAD_UNINT, deadline);
    } else {
        assert_wait((event_t)&gEvents, THREAD_UNINT);
    }
    if (gEvents != seen) {
        clear_wait(current_thread(), THREAD_AWAKENED);
    } else {
        thread_block(THREAD_CONTINUE_NULL);
    }
    seen = gEvents;
}

void coverThread(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-cover");
    CoverLogic logic;
    uint32_t seen = gEvents, said = 0, sleeps = tb321fu_sleep_count();
    int mode = 0;
    for (;;) {
        const int wantedMode = tb321fu_cover_mode;
        if (wantedMode != mode) {
            mode = wantedMode;
            logic = CoverLogic();
            if (gArmed && mode < 2) {
                pdc(false);
                gArmed = false;
            }
            if (mode && !look()) {
                tb321fu_cover_mode = mode = 0;
            }
            if (mode > 1 && !arm()) {
                tb321fu_cover_mode = mode = 1;
            }
            tb321fu_cover_state = -1;
        }
        if (!mode) {
            pause(seen, 0);
            continue;
        }
        if (gArmed && gBurst >= 500u) {
            printf("tb321fu cover: the interrupt never stops, off again\n");
            tb321fu_cover_mode = 1;
            continue;
        }
        if (const uint32_t now = tb321fu_sleep_count(); now != sleeps) {   // whatever ended a sleep, a cover still closed starts nothing
            sleeps = now;
            logic.rebase(closed());
            const bool opened = __atomic_exchange_n(&gOpened, 0u, __ATOMIC_ACQ_REL) != 0;
            if (gShut && nowMs() > kShutMs) {   // the button may have ended it: touch works again soon after
                gShut = nowMs() - kShutMs + 3000u;
            }
            printf("tb321fu cover: %s after the sleep%s; pin 0x%x line 0x%x as it began, changed %u times\n", logic.level ? "closed" : "open",
                   opened ? ", opening it ended it" : "", gPinFound, gPdcFound, gPinLost);
            if (IOPMrootDomain *awake = opened && !logic.level ? IOService::getPMRootDomain() : nullptr) {
                awake->requestUserActive(awake, "tb321fu cover");
            }
        }
        const int before = logic.level;
        const CoverLogic::Act act = logic.step(closed(), nowMs());
        tb321fu_cover_state = logic.level;
        if (!logic.level) {
            gShut = 0;
        }
        if (logic.level != before && said < 200) {
            ++said;
            printf("tb321fu cover: %s, interrupts %u, hub %d, screen %s\n", logic.level ? "closed" : "open", gIrqs, gHub,
                   tb321fu_bl_screen_off() ? "off" : "on");
        }
        IOPMrootDomain *root = act == CoverLogic::Nothing ? nullptr : IOService::getPMRootDomain();
        if (act == CoverLogic::Paused) {
            printf("tb321fu cover: too many sleeps in a minute, none for %u s\n", CoverLogic::kPauseMs / 1000);
        } else if (act == CoverLogic::Sleep) {
            // Without an interrupt seen, opening could not wake it again; the button still would, but then it is not a cover.
            const bool may = mode == 3 && root && gIrqs && tb321fu_buttons_ready();
            printf("tb321fu cover: sleep%s\n", may ? "" : mode == 3 ? " NOT asked for, no interrupt yet" : " would be asked for");
            if (may) {
                gShut = nowMs() | 1u;
                (void)root->receivePowerNotification(kIOPMSleepNow);
            }
        } else if (act == CoverLogic::Wake && mode == 3 && root && tb321fu_bl_screen_off()) {
            root->requestUserActive(root, "tb321fu cover");
        }
        keep();          // the sensor hub may have let go of the pin
        pause(seen, logic.busy() ? 50 : gArmed && gIrqs && !gShut ? 5000 : 250);
    }
}
}  // namespace

// The touch screen takes a magnet or a cover lying on it for a finger, and a finger keeps the system awake. So from the moment the cover asks
// for sleep no touch counts until it is open again, or until the screen has been on for a while with it still closed (the power button).
bool tb321fu_cover_shut(void)
{
    const uint64_t since = gShut;
    if (!since) {
        return false;
    }
    if (tb321fu_cover_mode != 3 || (!tb321fu_bl_screen_off() && nowMs() - since > kShutMs)) {
        gShut = 0;
        return false;
    }
    return true;
}

bool tb321fu_console_user(void)
{
    return IOUserClient::clientHasPrivilege(current_task(), kIOClientPrivilegeConsoleUser) == kIOReturnSuccess;
}

void tb321fu_cover_changed(void)
{
    static uint32_t started;
    thread_t thread = nullptr;
    if (!__atomic_exchange_n(&started, 1u, __ATOMIC_ACQ_REL)) {
        if (kernel_thread_start(coverThread, nullptr, &thread) == KERN_SUCCESS) {
            thread_deallocate(thread);
        } else {
            __atomic_store_n(&started, 0u, __ATOMIC_RELEASE);
        }
    }
    __atomic_fetch_add(&gEvents, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&gEvents);
}

void tb321fu_cover_hub(int32_t value, uint32_t message)
{
    static uint32_t said = 0;
    if (value != gHub && said < 100) {
        ++said;
        printf("tb321fu cover: hub says %d (message %u), pin %s\n", value, message, gPin ? closed() ? "closed" : "open" : "not read");
    }
    gHub = value;
}

// The system is on its way into sleep, and back.
void tb321fu_cover_going(bool sleeping, uint32_t testAfter)
{
    __atomic_store_n(&gGoing, 0u, __ATOMIC_RELEASE);
    gTestAfter = testAfter;
    if (__atomic_exchange_n(&gLate, 0u, __ATOMIC_ACQ_REL)) {
        armcpu_sleep_wake_after(testAfter);
    }
    if (sleeping && gArmed && tb321fu_cover_mode == 3) {
        __atomic_store_n(&gGoing, 1u, __ATOMIC_RELEASE);
    }
    if (!sleeping && tb321fu_cover_mode) {
        tb321fu_cover_changed();   // the thread looks at once
    }
}
bool tb321fu_cover_late(void) {return __atomic_load_n(&gLate, __ATOMIC_ACQUIRE);}

// The boot core alone, interrupts masked: the start of the sleep, and an interrupt during it. 1 when the cover was opened.
void tb321fu_cover_sleep_begin(void)
{
    if (gArmed) {
        keep();
        gAsleep.begin(closed(), counterMs());
    }
}
int tb321fu_cover_sleep_check(void)
{
    if (!gArmed || tb321fu_cover_mode != 3) {
        return 0;
    }
    // The contact settles: the level that holds for 20 ms counts.
    int level = closed();
    const uint64_t start = counterMs();
    for (uint64_t steady = start; counterMs() - steady < 20 && counterMs() - start < 200;) {
        if (const int now = closed(); now != level) {
            level = now;
            steady = counterMs();
        }
    }
    if (!gAsleep.step(level, counterMs())) {
        return 0;
    }
    __atomic_store_n(&gOpened, 1u, __ATOMIC_RELEASE);
    return 1;
}
