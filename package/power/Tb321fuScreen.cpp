// SPDX-License-Identifier: BSD-2-Clause-Patent
// The screen's electronics in a sleep (Tb321fuScreenRest.h has the steps). Off by default.
//
// Over the cable, remote.py set screen N: 0 nothing, 1 the panel lies down and the picture feed stops, 2 the display's clocks too, 3 its power too,
// 4 also its memory path's requests (Tb321fuChipSleep.h, needs `set deep` with 32), 5 and its rails, mmcx and mxc. 129: step 1 now, awake, for three seconds. 255: every word, logged.
#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <sys/errno.h>
#include "Tb321fuClocks.h"
#include "Tb321fuPower.h"

namespace {
volatile uint32_t *gScreen, *gGcc;
// The trail: every register before it is touched, in a page that a restart by the watchdog leaves alone (the end of Android's ramoops, which no part
// of this system uses). The next start prints it when it does not end. Words: magic, touches, place, level; from 16 on pairs, the last 488 touches; from 992 on the notes.
constexpr uint64_t kTrailPage = 0xa23ff000;
constexpr uint32_t kTrailMagic = 0x4c494154, kTrailRoom = 488, kNotesAt = 992, kNotes = 32, kWrote = 1u << 31, kInGcc = 1u << 30, kDone = 1u << 29;
volatile uint32_t *gTrail;
bool gTrailing;
void trailWord(uint32_t at, uint32_t value) { tb_store(gTrail, 4 * at, value); __asm__ volatile("dsb sy"); }
uint32_t touch(volatile uint32_t *base, uint32_t at, uint32_t flags, uint32_t value)
{
    const bool on = gTrailing && gTrail;
    const uint32_t n = on ? tb_load(gTrail, 4) : 0, pair = 16 + 2 * (n % kTrailRoom);
    if (on) { trailWord(pair, at | flags); trailWord(pair + 1, value); trailWord(1, n + 1); }
    if (flags & kWrote) tb_store(base, at, value); else value = tb_load(base, at);
    if (on) { __asm__ volatile("dsb sy"); trailWord(pair + 1, value); trailWord(pair, at | flags | kDone); }
    return value;
}
uint32_t rd(uint32_t at) { return touch(gScreen, at, 0, 0); }
void wr(uint32_t at, uint32_t value) { (void)touch(gScreen, at, kWrote, value); }
uint32_t gccRd(uint32_t at) { return touch(gGcc, at, kInGcc, 0); }
void gccWr(uint32_t at, uint32_t value) { (void)touch(gGcc, at, kInGcc | kWrote, value); }
void wait(uint32_t us) { IODelay(us); }
#include "Tb321fuScreenRest.h"

#define LOG(format, ...) printf("tb321fu screen: " format "\n", ##__VA_ARGS__)
constexpr uint32_t kTrailEnd = 99, kNowStep = 129, kLook = 255, kDeepest = 5;
constexpr uint32_t kPage = 0xd7bff000;           // the last page of the display's reserved memory: mapped for the display, and nobody's picture reaches it
volatile uint32_t gWanted, gBusy;
bool gArmed, gWent, gDown, gUp;
uint32_t gDownUs, gUpUs, gDownStores, gUpStores;
const char *gDownStep = "", *gDownFailed = "";
uint32_t gDownAt, gDownWord;

uint32_t since(uint64_t from)
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time() - from, &ns);
    return uint32_t(ns / 1000);
}

bool ready()
{
    if (!gGcc) gGcc = tb_clock_window(0x00127000, 0x1000);
    if (!screen_rest::gPacket) screen_rest::gPacket = tb_clock_window(kPage, 0x1000);
    if (!screen_rest::gWas) screen_rest::gWas = static_cast<uint32_t *>(IOMallocZeroData(screen_rest::kWords * 4));
    if (!gScreen) gScreen = tb_clock_window(0x0ae00000, 0x110000);
    if (!gTrail) gTrail = tb_clock_window(kTrailPage, 0x1000);
    screen_rest::gPacketAt = kPage;
    return gGcc && screen_rest::gPacket && screen_rest::gWas && gScreen;
}

void goDown(uint32_t level)
{
    const uint64_t from = mach_absolute_time();
    gWent = true;
    screen_rest::gKeep = level & 0x70;
    level &= 7;
    if (gTrail) { trailWord(0, 0); trailWord(1, 0); trailWord(kNotesAt, 0); trailWord(kNotesAt + 1, 0); trailWord(3, level | screen_rest::gKeep); trailWord(2, 0); trailWord(0, kTrailMagic); gTrailing = true; }
    gDown = screen_rest::down(level > 3 ? 3 : level);
    gDownUs = since(from), gDownStores = screen_rest::gStores, gDownStep = screen_rest::gStep, gDownFailed = screen_rest::gFailed;
    gDownAt = screen_rest::gFailedAt, gDownWord = screen_rest::gFailedWord;
    screen_rest::gFailed = "", screen_rest::gStores = 0;
}
void goUp()
{
    const uint64_t from = mach_absolute_time();
    gUp = !screen_rest::gLevel || screen_rest::up();
    gUpUs = since(from), gUpStores = screen_rest::gStores;
}

// A thread, after the way up: how it went, whether pictures flow, and which settings did not take.
void report()
{
    if (!gWent) return;
    gWent = false;
    LOG("%s in %u us, %u stores, %s%s%s (%x = %x)", gDown ? "at rest" : "did NOT rest", gDownUs, gDownStores, gDownStep, gDownFailed[0] ? ": " : "", gDownFailed, gDownAt, gDownWord);
    LOG("%s in %u us, %u stores, %s%s%s (%x = %x), level %u", gUp ? "awake" : "NOT awake", gUpUs, gUpStores, screen_rest::gStep, screen_rest::gFailed[0] ? ": " : "",
        screen_rest::gFailed, screen_rest::gFailedAt, screen_rest::gFailedWord, screen_rest::gLevel);
    if (screen_rest::gLevel) return;                                          // the registers may be out of reach
    uint32_t frames[2];
    for (unsigned i = 0; i < 2; ++i) frames[i] = rd(screen_rest::kIntf[i] + 0xac);
    IOSleep(100);
    for (unsigned i = 0; i < 2; ++i) frames[i] = rd(screen_rest::kIntf[i] + 0xac) - frames[i];
    LOG("pictures in 100 ms: %u %u; links %x %x, states %x %x, packets %x %x, errors %x %x, clocks %x %x", frames[0], frames[1], rd(screen_rest::kDsi[0] + 4), rd(screen_rest::kDsi[1] + 4),
        rd(screen_rest::kDsi[0] + 8), rd(screen_rest::kDsi[1] + 8), rd(screen_rest::kDsi[0] + 0xc), rd(screen_rest::kDsi[1] + 0xc), rd(screen_rest::kDsi[0] + 0xb4),
        rd(screen_rest::kDsi[1] + 0xb4), rd(screen_rest::kDsi[0] + 0x120), rd(screen_rest::kDsi[1] + 0x120));
    unsigned other = 0;
    const uint32_t *w = screen_rest::gWas;
    for (const auto &b : screen_rest::kBlocks) {
        for (uint32_t i = 0; i < b.words; ++i) {
            const uint32_t now = rd(b.at + 4 * i);
            if (now == w[i]) continue;
            if (other++ < 60) LOG("other word %s+%x: %08x, was %08x", b.name, 4 * i, now, w[i]);
            if (other % 8 == 7) IOSleep(5);
        }
        w += b.words;
    }
    LOG("%u words are not as before", other);
}

void look()
{
    if (!screen_rest::works()) { LOG("not looked: %s (%x = %x)", screen_rest::gFailed, screen_rest::gFailedAt, screen_rest::gFailedWord); screen_rest::gFailed = ""; return; }
    LOG("memory path %08x %08x %08x", gccRd(4), gccRd(0xc), gccRd(0x18));
    unsigned lines = 0;
    for (const auto &b : screen_rest::kBlocks) {
        LOG("reading %s", b.name);
        IOSleep(10);                                                          // so that this line is out should the next word end everything
        for (uint32_t i = 0; i < b.words; i += 8) {
            uint32_t v[8] = {}, any = 0;
            for (uint32_t k = 0; k < 8 && i + k < b.words; ++k) any |= v[k] = rd(b.at + 4 * (i + k));
            if (any) LOG("%s+%03x: %08x %08x %08x %08x %08x %08x %08x %08x", b.name, 4 * i, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
            if (any && ++lines % 8 == 0) IOSleep(5);
        }
    }
    LOG("looked");
}

void nowThread(void *argument, wait_result_t)
{
    if (!ready()) LOG("no room");
    else if (uint32_t(uintptr_t(argument)) == kLook) look();
    else {
        goDown(1);
        IOSleep(3000);
        goUp();
        report();
        tb321fu_screen_trail(kTrailEnd);
        gTrailing = false;
    }
    __atomic_store_n(&gBusy, 0, __ATOMIC_RELEASE);
    thread_terminate(current_thread());
}
#include "Tb321fuNap.h"
}   // namespace

extern "C" int tb321fu_screen_set(uint32_t value)
{
    if (value < 128 && (value & 15) <= kDeepest) { gWanted = value; return 0; }
    if (value != kNowStep && value != kLook) return EINVAL;
    if (__atomic_exchange_n(&gBusy, 1, __ATOMIC_ACQ_REL)) return EBUSY;
    thread_t thread = nullptr;
    if (kernel_thread_start(nowThread, reinterpret_cast<void *>(uintptr_t(value)), &thread) != KERN_SUCCESS) {
        gBusy = 0;
        return ENOMEM;
    }
    thread_deallocate(thread);
    return 0;
}

// Tb321fuNight.cpp: threads, before the last step and after the first.
void tb321fu_screen_going(bool sleeping)
{
    if (sleeping) {
        if (!gWanted) return;
        for (unsigned n = 0; n < 500 && __atomic_exchange_n(&gBusy, 1, __ATOMIC_ACQ_REL); ++n) IOSleep(10);      // a test that still runs ends first
        gArmed = ready();
    } else if (gArmed) {
        gArmed = false;
        report();
        tb321fu_screen_trail(kTrailEnd);
        gTrailing = false;
        __atomic_store_n(&gBusy, 0, __ATOMIC_RELEASE);
    }
}
// The boot core alone, interrupts masked. The frame driver writes to the display from threads only, and none runs between these two.
void tb321fu_screen_down(void) { if (gArmed) goDown(gWanted); }
void tb321fu_screen_up(void) { if (gArmed && gWent) goUp(); }
unsigned tb321fu_screen_dark(void) { return gArmed && (gWanted & 7) >= 4 && screen_rest::gLevel == 3 ? (gWanted & 7) - 3 : 0; }
uint32_t tb321fu_screen_trail_now(void) { return gTrailing && gTrail ? tb_load(gTrail, 8) : 0; }
uint64_t tb321fu_screen_trail_place(void) { return gTrailing && gTrail ? kTrailPage + 8 : 0; }
void tb321fu_screen_note(uint32_t n, uint32_t value) { if (gTrailing && gTrail && n < kNotes) trailWord(kNotesAt + n, value); }
void tb321fu_screen_trail(uint32_t place) { if (gTrailing && gTrail) trailWord(2, place); }
void tb321fu_nap_start(void) { nap::start(); }
void tb321fu_screen_start(void)
{
    volatile uint32_t *t = tb_clock_window(kTrailPage, 0x1000);
    if (!t) return;
    const uint32_t magic = tb_load(t, 0), n = tb_load(t, 4), place = tb_load(t, 8);
    if (magic != kTrailMagic || place == kTrailEnd) { LOG("trail: none (%x)", magic); return; }
    LOG("trail: the start before ended at place %u, screen %u, %u touches", place, tb_load(t, 12), n);
    if (const uint32_t ahead = tb_load(t, 4 * (kNotesAt + 26))) LOG("trail: the requests given back ahead: %s, group %u, %s", ahead >> 16 == 1 ? "going" : "coming back", ahead & 255, ahead >> 8 & 1 ? "answered" : "NO ANSWER");
    if (const uint32_t step = tb_load(t, 4 * (kNotesAt + 24))) LOG("trail: the roads' try while awake ended at step %u, answers %u; the network ran at %u before and %u without askers (tenths of MHz)", step & 255, step >> 8, tb_load(t, 4 * (kNotesAt + 25)) & 0xffff, tb_load(t, 4 * (kNotesAt + 25)) >> 16 & 0x3fff);
    if (volatile uint32_t *counts = tb_clock_window(0x0c3f0000, 0x1000); counts && (tb_load(t, 4 * kNotesAt) || tb_load(t, 4 * kNotesAt + 4))) {
        // As the last core went, and now: did the power controller write down that the chip went to rest, and that it came back?
        const auto note = [&](uint32_t i) { return tb_load(t, 4 * (kNotesAt + i)); };
        uint64_t now;
        __asm__ volatile("isb\n\tmrs %0, cntvct_el0" : "=r"(now));
        LOG("trail: went at %llu with %d requests, now %llu", note(0) | uint64_t(note(1)) << 32, int(note(2)), now);
        for (uint32_t k = 0; k < 3; ++k) {
            const auto count = [&](uint32_t i) { return tb_load(counts, 0x4c + 32 * k + 4 * i); };
            LOG("trail: %s: %u times, last from %llu to %llu; now %u, %llu, %llu", k == 0 ? "chip" : k == 1 ? "main supply" : "memory", note(4 + 5 * k), note(5 + 5 * k) | uint64_t(note(6 + 5 * k)) << 32,
                note(7 + 5 * k) | uint64_t(note(8 + 5 * k)) << 32, count(0), count(1) | uint64_t(count(2)) << 32, count(3) | uint64_t(count(4)) << 32);
        }
    }
    for (uint32_t i = n > kTrailRoom ? n - kTrailRoom : 0, last = 0; i < n; ++i) {
        const uint32_t pair = 4 * (16 + 2 * (i % kTrailRoom)), a = tb_load(t, pair);
        if (a == last && i + 1 < n) continue;                                 // waiting for one and the same word
        last = a;
        if (i + 200 < n && i + kTrailRoom / 2 < n) continue;
        LOG("trail %u: %s %s%05x %08x%s", i, a & kWrote ? "write" : "read", a & kInGcc ? "gcc " : "", a & 0xffffff, tb_load(t, pair + 4), a & kDone ? "" : " NOT DONE");
    }
    tb_store(t, 0, 0);
}
