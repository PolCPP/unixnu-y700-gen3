// SPDX-License-Identifier: BSD-2-Clause-Patent
// The chip's main supply in a deep sleep. The graphics' start asks for it (cx, and mx, which the memories inside the chip live on) for good, so the chip
// never rested. Here the last core lets both go, after the storage controller went to rest (Tb321fuUfsPark.h), and has them back before it runs.
// After the OPPO Pad Mini port (Opd2515Sleep.cpp, Opd2515UfsPark.cpp, Opd2515PcieIdle.cpp, BSD-2-Clause-Patent). Included once, by Tb321fuChipSleep.h.
//
// `remote.py set supply N`, added up: 1 the storage controller rests in a deep sleep (its clocks but one; 32 that one too), 2 the PCIe part tells the power controller that it needs nothing (at once,
// stays until the next start), 4 the main supply cx goes (only with 1, and only when the storage did go to rest),
// 16 mx too, 8 the crystal's request too (both only with 4), 64 every other bus as well, whoever left a request there.
// 128 the USB part lets the computer go first (only its console; an accessory stays, and then the buses of 64 stay too), as in OPPO's port; its clocks
// towards the buses stop too, as the storage's do: aggre1 (SN2) carries both.
// OPPO's finding: one bus left out keeps the memory running. `set buses M` picks among them (kOther's groups, 127: all).
#pragma once
#include "Tb321fuUfsPark.h"

extern "C" uint32_t tb321fu_usb_console_state(void);              // osfmk/arm64/tb321fu_usb_console.c
extern "C" const char *tb321fu_usb_console_lend(uint32_t *bank), *tb321fu_usb_console_return(void);

namespace supply {
namespace {
constexpr uint32_t kStorage = 1, kPcie = 2, kMain = 4, kCrystal = 8, kMemories = 16, kPhyAux = 32, kBuses = 64, kUsb = 128, kKnown = 255;
volatile uint32_t gWant, gWhich = 127;
volatile uint32_t *gHc, *gGcc, *gUsbGcc;
// gcc-sm8650's aggre_usb3_prim_axi, usb30_prim_master, usb30_prim_mock_utmi, cfg_noc_usb3_prim_axi, from 0x139000; bit 0 on, bit 31 stands still. Back in the other order.
constexpr uint32_t kUsbClocks[4] = {0x8c, 0x18, 0x28, 0x88};
uint32_t gUsbWas[4], gUsbNow[4];
bool gUsbStopped;
ufs_park::State gState;
struct Rail { const char *name; uint32_t level, at, wake; } gRails[] = {{"xo.lvl", 0, 0, 0}, {"mx.lvl", 0x180, 0, 0}, {"cx.lvl", 0x180, 0, 0}};   // the order they come back in
int32_t gParked = 1, gBack = 1;                                 // 0 at rest, 1 not asked, negative: did not go or come back
uint32_t gLink, gUs[2];
volatile int32_t gUsb;                                          // 1 at rest, -1 in use, 0 not asked
bool gUsbLent;

uint64_t microseconds() { uint64_t t; __asm__ volatile("isb\n\tmrs %0, cntvct_el0" : "=r"(t)); return t * 5 / 96; }      // 19.2 MHz
struct Io {
    uint32_t hc(uint32_t at) { return tb_load(gHc, at); }
    void hc(uint32_t at, uint32_t v) { tb_store(gHc, at, v); __asm__ volatile("dsb sy"); }
    uint32_t gcc(uint32_t at) { return tb_load(gGcc, at); }
    void gcc(uint32_t at, uint32_t v) { tb_store(gGcc, at, v); __asm__ volatile("dsb sy"); }
    uint64_t us() { return microseconds(); }
    void waitUs(uint32_t n) { const uint64_t from = us(); while (us() - from <= n) {} }
    void beforeWake() {}
};

// A thread. 0, or an errno.
int set(uint32_t value) {
    if (value & ~kKnown || (value & kMain && !(value & kStorage)) || (value & (kCrystal | kMemories) && !(value & kMain))) return 22;
    if (value & kStorage) {
        if (!gHc) gHc = tb_clock_window(0x01d84000, 0x3000);
        if (!gGcc) gGcc = tb_clock_window(0x00177000, 0x1000);
        if (!gHc || !gGcc) return 12;
        printf("tb321fu supply: storage controller %08x, idle time %08x, interrupts %08x, clocks", tb_load(gHc, 0x30), tb_load(gHc, 0x18), tb_load(gHc, 0x24));
        for (const auto &b : ufs_park::kBranches) printf(" %x=%08x", b.off, tb_load(gGcc, b.off));
        printf("\n");
    }
    if (value & kUsb) {
        if (!gUsbGcc) gUsbGcc = tb_clock_window(0x00139000, 0x1000);
        if (!gUsbGcc) return 12;
        printf("tb321fu supply: USB power %08x, clocks", tb_load(gUsbGcc, 4));
        for (uint32_t c : kUsbClocks) printf(" %x=%08x", c, tb_load(gUsbGcc, c));
        printf("\n");
    }
    if (value & kPcie) {
        volatile uint32_t *sm = tb_clock_window(0x01d08000, 0x1000);
        if (!sm) return 12;
        const uint32_t was[2] = {tb_load(sm, 0x40), tb_load(sm, 0x48)};
        tb_store(sm, 0x40, 1);
        tb_store(sm, 0x48, 1);
        __asm__ volatile("dsb sy");
        printf("tb321fu supply: PCIe's own request %x %x, now %x %x\n", was[0], was[1], tb_load(sm, 0x40), tb_load(sm, 0x48));
    }
    if (value & kMain && !gRails[2].at) {
        constexpr uint32_t bytes = 0x20000;
        volatile uint32_t *db = tb_clock_window(0x81c60000, bytes);
        uint32_t *copy = db ? static_cast<uint32_t *>(IOMallocData(bytes)) : nullptr;
        if (!copy) return 12;
        for (uint32_t i = 0; i < bytes; i += 4) copy[i / 4] = tb_load(db, i);
        for (Rail &r : gRails) {
            QcomRpmhResource found = {};
            uint32_t place = 3;                                 // xo has no levels: 3 is on (Linux: clk-rpmh.c)
            if (!qcom_cmd_db_find(reinterpret_cast<const uint8_t *>(copy), bytes, r.name, &found) && (!r.level || (!qcom_rpmh_level_index(&found, r.level, &place) && place))) r.wake = place, r.at = found.address;
            printf("tb321fu supply: %s is %x, awake at place %u\n", r.name, r.at, r.wake);
        }
        IOFreeData(copy, bytes);
        if (!gRails[1].at || !gRails[2].at) { gRails[2].at = 0; return 19; }
    }
    gWant = value;
    return 0;
}

void usbClocks(bool stop) {
    if (stop == gUsbStopped || !gUsbGcc) return;
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t n = stop ? i : 3 - i, at = kUsbClocks[n];
        if (stop) gUsbWas[n] = tb_load(gUsbGcc, at);
        if (!(gUsbWas[n] & 1)) continue;
        tb_store(gUsbGcc, at, stop ? gUsbWas[n] & ~1u : gUsbWas[n] & 0x7fffffff);
        __asm__ volatile("dsb sy");
        const uint64_t from = microseconds();
        while (tb_load(gUsbGcc, at) >> 31 != stop && microseconds() - from < 200) {}
        if (stop) gUsbNow[n] = tb_load(gUsbGcc, at);
    }
    gUsbStopped = stop;
}
// `set order` + 64: USB's two power switches (0x150018 its fast PHY, 0x139004 the controller) go off too, + 128: the storage controller's (0x177004). This tablet's Linux has
// them and the Wi-Fi link's off in a sleep; all of them keep their registers (qcom,retain-regs in the device tree; bit 11 here).
uint32_t gPower, gPowerWas[3], gPowerNow[3];
bool gPowerOff;
volatile uint32_t *gPowerGcc;
void powerSwitches(bool off) {
    static const uint32_t at[3] = {0x50018, 0x39004, 0x77004}, more[4] = {0x39068, 0x39060, 0x39064, 0x39024};      // more: the PHY's three clocks and USB's slow one
    static uint32_t moreWas[4];
    if (off == gPowerOff || !gPowerGcc) return;
    const auto wait = [](uint32_t reg, bool set) { const uint64_t from = microseconds(); while (tb_load(gPowerGcc, reg) >> 31 != set && microseconds() - from < 1500) {} };
    const auto clocks = [&](bool stop) {
        for (uint32_t i = 0; i < 4 && gPower & 1; ++i) {
            const uint32_t n = stop ? i : 3 - i;
            if (stop) moreWas[n] = tb_load(gPowerGcc, more[n]);
            if (moreWas[n] & 1) tb_store(gPowerGcc, more[n], stop ? moreWas[n] & ~1u : moreWas[n] & 0x7fffffff);
        }
        __asm__ volatile("dsb sy");
        IODelay(20);
    };
    if (off) clocks(true);
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t n = off ? i : 2 - i;
        if (!(gPower >> (n == 2) & 1)) continue;
        if (off) gPowerWas[n] = tb_load(gPowerGcc, at[n]);
        if (gPowerWas[n] & 1 || !(gPowerWas[n] & 0x800)) continue;                              // off already, or it would forget
        tb_store(gPowerGcc, at[n], (gPowerWas[n] & 0x7fffffff & ~1u) | off);
        __asm__ volatile("dsb sy");
        wait(at[n], !off);
        if (off) gPowerNow[n] = tb_load(gPowerGcc, at[n]);
    }
    if (!off) clocks(false);
    gPowerOff = off;
}
// The boot core alone, interrupts masked, before the requests are written. wanted: this sleep is a deep one whose requests go.
void down(bool wanted) {
    gParked = gBack = 1;
    if (!wanted || !(gWant & kStorage) || !gHc || !gGcc) return;
    Io io;
    const uint64_t from = microseconds();
    gParked = ufs_park::park(io, gState, ufs_park::kUfsParkAll & ~(gWant & kPhyAux ? 0 : uint32_t(ufs_park::kUfsParkPhyAux)));   // OPPO leaves the lanes' slow clock on
    gUs[0] = uint32_t(microseconds() - from);
    const bool still = !gParked && gWant & kUsb && gUsb == 1;
    if (still) usbClocks(true);
    if (!gParked && gPower && (still || !(gPower & 1))) powerSwitches(true);
}
// Which of gRails go in this sleep; 0: none.
uint32_t rails() { return gParked || !(gWant & kMain) || !gRails[2].at ? 0 : 4u | (gWant & kMemories ? 2u : 0u) | (gWant & kCrystal && gRails[0].at ? 1u : 0u); }
bool bus(uint32_t group) { return gWhich & group; }
bool buses() { return !gParked && gWant & kBuses && !(gWant & kUsb && gUsb != 1); }
// Threads, as the system goes to sleep and comes back.
void usb(bool sleeping) {
    if (sleeping) {
        if (!(gWant & kUsb) || gUsb == 1) return;
        IOSleep(150);                                           // the last lines still go out
        uint32_t bank = 0, state = tb321fu_usb_console_state();
        const char *why = state == 2 ? tb321fu_usb_console_lend(&bank) : nullptr;
        gUsb = why || state == 3 ? -1 : 1;                      // 1: nothing moves there
        gUsbLent = state == 2 && !why;
        if (why) printf("tb321fu supply: USB does not rest: %s\n", why);
    } else if (gUsb) {
        const char *why = gUsbLent ? tb321fu_usb_console_return() : nullptr;
        printf("tb321fu supply: USB %s, back: %s\n", gUsb == 1 ? "was at rest" : "was NOT at rest", why ? why : "yes");
        if (gUsbWas[0]) printf("tb321fu supply: USB clocks %08x %08x %08x %08x, asleep %08x %08x %08x %08x\n", gUsbWas[0], gUsbWas[1], gUsbWas[2], gUsbWas[3], gUsbNow[0], gUsbNow[1], gUsbNow[2], gUsbNow[3]);
        gUsbWas[0] = 0;
        if (gPower) printf("tb321fu supply: power switches %08x %08x %08x, asleep %08x %08x %08x\n", gPowerWas[0], gPowerWas[1], gPowerWas[2], gPowerNow[0], gPowerNow[1], gPowerNow[2]);
        gUsb = 0, gUsbLent = false;
    }
}
// Asked to rest, and it did not: then the storage may still work, and nobody's requests may go.
bool refused() { return gParked < 0; }
// The same, when the requests are back. Without its disk the system can only hang: then it restarts at once.
void up() {
    powerSwitches(false);
    usbClocks(false);
    if (gParked == 1) return;
    Io io;
    const uint64_t from = microseconds();
    gBack = ufs_park::unpark(io, gState);
    if (gBack == ufs_park::kNoBus) gLink = 0;
    else do gLink = tb_load(gHc, ufs_park::kHcs); while (ufs_park::lost(gBack, gLink) && gBack >= 0 && microseconds() - from < 50000);
    gUs[1] = uint32_t(microseconds() - from);
    if (ufs_park::lost(gBack, gLink)) {
        tb321fu_screen_trail(12);
        register uint64_t x0 __asm__("x0") = 0x84000009;        // PSCI_SYSTEM_RESET
        __asm__ volatile("smc #0" : "+r"(x0) : : "memory", "cc", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17");
    }
}
void report(uint32_t went) {
    if (gParked != 1) printf("tb321fu supply: storage at rest %d in %u us, back %d in %u us, link %x; main supply %s, the memories' %s, crystal %s\n", gParked, gUs[0], gBack, gUs[1], gLink, went & 4 ? "let go" : "kept", went & 2 ? "let go" : "kept", went & 1 ? "let go" : "kept");
}
}   // namespace
}   // namespace supply
