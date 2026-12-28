// SPDX-License-Identifier: BSD-2-Clause-Patent
// The clock of the memory, the system cache and the shared L3 for what the processors do (Tb321fuMemoryPolicy.h decides). After BaldurMemory.cpp
// of UniXNU-baldur; the facts are those of this tablet's device tree and of the published Linux drivers for the SM8650.
//
// Requests go through slot 7 of the application processor's RPMh interface (rsc@17a00000, drv-2 at 0x17a20000, 8 slots: 0 to 2 active, 3 and 4
// sleep, 5 and 6 wake, 7 "fast path"), which the device tree keeps for exactly this (qcom,dcvs-fp: buses MC4 and SH5). The GPU's start uses slot 0,
// the audio DSP 1, Wi-Fi 2. The slot's interrupt stays off, so nobody else notices.
//
// The standing request: before the GPU's firmware is checked, Gpu.cpp (cryptoVote) asks with the same owner for all the bandwidth there is on MC0
// and SH0 (0x3fff) and never takes it back, so the memory is likely at its highest all the time. tb321fu_mem_rest lowers these two, and only
// these two, to one rung; taking that back sends the GPU start's own words again.
//
// The quick mode is a second bit of the bus ACV, which the GPU's start leaves at its first (on). It is about delay, not bandwidth.
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include <pexpert/pexpert.h>
#include <string.h>
#include "QcomRpmh.h"
#include "Tb321fuClocks.h"
#include "Tb321fuMemoryPolicy.h"
#include "Tb321fuPower.h"

extern "C" uint32_t tb710fu_rpmh_irq_update(uintptr_t address, uint32_t mask, uint32_t value);   // Sound.cpp: the word all users share

#define LOG(format, ...) IOLog("tb321fu memory: " format "\n", ##__VA_ARGS__)

namespace {
using namespace TbMemory;
constexpr uint32_t kSlots = 0xd00, kSlot = 7, kDatabaseBytes = 0x20000, kIssuedDone = 1u << 8 | 1u << 16;
constexpr uint32_t kGpuWord = kCommit | kValid | kMost;         // what cryptoVote sends for MC0 and SH0

struct Counter {                                                // qcom,bwmon: counts bytes in units of 64 KiB
    const char *name;
    uint64_t page;
    uint32_t irq, irqBits, enable, clear, window, bytes;
    volatile uint32_t *base;
    uint32_t windowMs;
    bool good;
};
Counter gCores = {"processors (240b7400)", 0x240b7000, 0x50c, 0xf0, 0x6a0, 0x6a4, 0x6a8, 0x6d0, nullptr, 0, false};     // bwmon4 at +0x400
Counter gAll = {"memory (24091000)", 0x24091000, 0x0c, 0x0f, 0x10, 0x14, 0x20, 0x38, nullptr, 0, false};                 // bwmon5

volatile uint32_t *gRsc, *gClock, *gCache;
QcomRscLayout gLayout;
Bus gMc4, gSh5, gMc0, gSh0, gAcv, gPath[3];                    // gPath: the other three the GPU start holds at their most: CE0, SN3, SN0
int gOpened;                                                    // 0 not tried, 1 reads, 2 requests too, -1 refused
bool gTried, gCounting;
bool gPaths, gRestSent, gRestBad, gQuick, gQuickBad, gQuickTold;
uint32_t gStuck;                                                // looks in a row that found the slot still busy
uint32_t gHigh;                                                 // MHz the clock read with the top rung asked for
uint32_t gSent, gRest;                                          // rungs asked for: slot 7's own, the standing one (0: as the GPU left it)
Falling gRung, gL3Fall;
uint32_t gRequests, gWaited, gLost, gMbCores = kUnknown, gMbAll = kUnknown;
uint64_t gCountedAt;
struct {                                                        // the shared cache: qcom,epss-l3 at 0x17d90000, one request at 0x90
    CpuSpeed::Domain table;
    uint32_t found, asked;
    int state;                                                  // 0 not read, 1 usable, -1 not
    bool moved;
} gL3 = {};
struct { uint64_t looks, all, cores, rungs, clock, ms; uint32_t most; unsigned lines; } gTold;

uint32_t clockMHz()                                             // mccc: the period in picoseconds
{
    const uint32_t period = gClock ? tb_load(gClock, 0x50) : 0;
    return period > 100 && period < 100000 ? 1000000 / period : 0;
}

// ---- the bandwidth counters ----

void restart(const Counter &c)
{
    tb_store(c.base, c.clear, 1);
    tb_store(c.base, c.clear, 0);                               // does not clear itself on every chip
}
void begin(Counter &c)
{
    tb_store(c.base, c.irq, tb_load(c.base, c.irq) & ~c.irqBits);
    tb_store(c.base, c.enable, 0);
    restart(c);
    tb_store(c.base, c.window, 0xffffff);
    c.windowMs = (tb_load(c.base, c.window) & 0xffffff) / 19200;
    tb_store(c.base, c.enable, 1);
}

bool openCounter(Counter &c)
{
    LOG("reading the counter for the %s", c.name);
    IOSleep(60);                                                // so that this line is out should the next one end everything
    c.base = tb_clock_window(c.page, 0x1000);
    if (!c.base) return false;
    if (const uint32_t on = tb_load(c.base, c.enable); on) {
        LOG("the counter for the %s is in use (%08x), left alone", c.name, on);
        return false;
    }
    begin(c);
    return true;
}

// Both must see what is known to have been read. Everybody else runs meanwhile, so more is right as well.
void tryCounters(bool cores, bool all)
{
    constexpr size_t kSize = 48u << 20;
    uint8_t *much = cores || all ? static_cast<uint8_t *>(IOMallocData(kSize)) : nullptr;
    if (!much) return;
    memset(much, 1, kSize);
    if (cores) restart(gCores);
    if (all) restart(gAll);
    const uint64_t from = mach_absolute_time();
    uint64_t sum = 0, ns = 0;
    for (size_t i = 0; i < kSize; i += 64) sum += *reinterpret_cast<volatile uint64_t *>(much + i);
    const uint32_t seen[2] = {cores ? tb_load(gCores.base, gCores.bytes) / 16 : 0, all ? tb_load(gAll.base, gAll.bytes) / 16 : 0};
    absolutetime_to_nanoseconds(mach_absolute_time() - from, &ns);
    IOFreeData(much, kSize);
    gCores.good = cores && seen[0] >= 40 && seen[0] < 4000 && gCores.windowMs >= 40;
    gAll.good = all && seen[1] >= 40 && seen[1] < 4000 && gAll.windowMs >= 40;
    LOG("48 MB read in %llu us (%llu); counted %u MB for the processors (%s), %u MB at the memory (%s), windows %u and %u ms", ns / 1000, sum & 1,
        seen[0], gCores.good ? "usable" : "NOT usable", seen[1], gAll.good ? "usable" : "NOT usable", gCores.windowMs, gAll.windowMs);
}

uint32_t rate(const Counter &c, uint64_t ns)
{
    if (!c.good) return kUnknown;
    const uint32_t bytes = tb_load(c.base, c.bytes);
    restart(c);
    return ns > 1000000 && ns / 1000000 + 2 < c.windowMs ? uint32_t(uint64_t(bytes) * 65536 * 1000 / ns) : kUnknown;
}

// ---- requests ----

uint32_t slotReg(uint32_t reg) { return kSlots + gLayout.tcs_stride * kSlot + reg; }
bool idle() { return tb_load(gRsc, slotReg(gLayout.status)) & 1; }

bool send(const uint32_t *address, const uint32_t *value, unsigned commands = 2, uint32_t waits = ~0u)    // waits: which commands' answers the slot waits for
{
    if (!idle()) {
        ++gWaited;
        ++gStuck;
        return false;
    }
    gStuck = 0;
    QcomRpmhWrite writes[16];
    const unsigned count = qcom_rpmh_active_request(&gLayout, kSlot, address, value, commands, writes, 16);
    for (unsigned i = 0; i < count; ++i) tb_store(gRsc, kSlots + writes[i].offset, writes[i].offset == slotReg(gLayout.wait_for_cmpl) - kSlots ? writes[i].value & waits : writes[i].value);
    gRequests += count != 0;
    return count != 0;
}

// The slot free again and both commands marked as carried out.
bool answered(unsigned commands = 2, uint32_t waits = ~0u)
{
    for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
    bool done = idle();
    for (unsigned c = 0; c < commands; ++c) done = done && (!(waits >> c & 1) || (tb_load(gRsc, slotReg(gLayout.cmd_data + 4 + gLayout.cmd_stride * c)) & kIssuedDone) == kIssuedDone);
    gLost += !done;
    return done;
}

bool ask(uint32_t rung)                                         // not waited for: the next one sees whether the slot is free again
{
    const uint32_t address[2] = {gMc4.address, gSh5.address}, value[2] = {vote(gMc4, kRungs[rung].memory), vote(gSh5, kRungs[rung].cache)};
    if (!send(address, value)) return false;
    gSent = rung;
    return true;
}

bool standing(uint32_t rung)
{
    const uint32_t address[2] = {gMc0.address, gSh0.address};
    const uint32_t value[2] = {rung ? vote(gMc0, kRungs[rung].memory) : kGpuWord, rung ? vote(gSh0, kRungs[rung].cache) : kGpuWord};
    // The database's unit and width have to tell the rungs apart; what does not fit into the request would ask for something else.
    if (rung && ((value[0] & kMost) == kMost || (value[1] & kMost) == kMost || (value[0] & kMost) < 100 || (value[1] & kMost) < 100)) {
        LOG("the standing request cannot be put into the buses' units (%08x %08x)", value[0], value[1]);
        gRestSent = true;
        return false;
    }
    if (rung && (!gHigh || !clockMHz())) {
        LOG("the standing request stays: the memory's clock cannot be read, so nobody could tell whether enough is left");
        gRestSent = true;
        return false;
    }
    for (unsigned n = 0; n < 500 && gStuck < 3 && !idle(); ++n) IODelay(10);
    if (!send(address, value)) return false;
    gRest = rung;                                               // sent, so it has to be taken back even without an answer
    gRestSent = true;
    const bool done = answered();
    IOSleep(3);
    const uint32_t now = clockMHz();
    LOG("standing request %s (%s), the memory runs at %u MHz", rung ? "lowered" : "as the GPU start left it", done ? "answered" : "NO ANSWER", now);
    // Less than asked for: the units mean something else here, and display and storage might starve. gHigh is what the top rung read as.
    if (rung && uint64_t(now) * kRungs[kTop].memory * 10 < uint64_t(gHigh) * kRungs[rung].memory * 9) {
        LOG("that is less than the %u MHz asked for", kRungs[rung].memory / 1000);
        return false;
    }
    return done;
}

bool restAllowed();

bool quick(bool on)
{
    const uint32_t value = kCommit | kValid | (on ? kAcvQuick : kAcvOn);        // the second is the GPU start's own word
    if (!send(&gAcv.address, &value, 1)) return false;
    gQuick = on;
    if (!gQuickTold || gQuickBad) {
        gQuickTold = true;
        const bool done = answered(1);
        LOG("the memory's quick mode %s (%s)", on ? "asked for" : "as it was", done ? "answered" : "NO ANSWER");
        gQuickBad = gQuickBad || !done;
    }
    return true;
}

// The GPU's start asks first; before that, or without it, there is no such request and lowering would mean asking for too little.
bool restAllowed()
{
    static int allowed = -1;
    if (allowed < 0) {
        uint32_t level = 0;
        allowed = PE_parse_boot_argn("tb321fu-gpu", &level, sizeof level) && level >= 9;
        if (!allowed) LOG("standing request and quick mode stay as they are: they need the GPU start's own request (tb321fu-gpu 9 or more)");
    }
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return allowed && ns > 120 * NSEC_PER_SEC;
}

int open()
{
    LOG("reading the request interface and the command database");
    volatile uint32_t *database = tb_clock_window(0x81c60000, kDatabaseBytes);
    uint8_t *copy = static_cast<uint8_t *>(IOMallocData(kDatabaseBytes));
    gRsc = tb_clock_window(0x17a20000, 0x10000);
    if (!database || !copy || !gRsc) {
        if (copy) IOFreeData(copy, kDatabaseBytes);
        LOG("refused: not everything could be mapped");
        return -1;
    }
    for (uint32_t i = 0; i < kDatabaseBytes; i += 4) {
        const uint32_t w = tb_load(database, i);
        memcpy(copy + i, &w, 4);
    }
    const bool fast = find(copy, kDatabaseBytes, "MC4", &gMc4) && find(copy, kDatabaseBytes, "SH5", &gSh5);
    const bool slow = find(copy, kDatabaseBytes, "MC0", &gMc0) && find(copy, kDatabaseBytes, "SH0", &gSh0);
    if (!find(copy, kDatabaseBytes, "ACV", &gAcv, false)) gQuickBad = true;
    gPaths = find(copy, kDatabaseBytes, "CE0", &gPath[0], false) && find(copy, kDatabaseBytes, "SN3", &gPath[1], false) && find(copy, kDatabaseBytes, "SN0", &gPath[2], false);
    IOFreeData(copy, kDatabaseBytes);
    const uint32_t version = tb_load(gRsc, 0), config = tb_load(gRsc, 0x0c);
    gLayout = qcom_rsc_layout(version);
    LOG("MC4 %05x unit %u width %u, SH5 %05x unit %u width %u; MC0 %05x unit %u width %u, SH0 %05x unit %u width %u", gMc4.address, gMc4.unit, gMc4.width,
        gSh5.address, gSh5.unit, gSh5.width, gMc0.address, gMc0.unit, gMc0.width, gSh0.address, gSh0.unit, gSh0.width);
    LOG("reading the memory's real clock (240ba050)");
    IOSleep(60);
    gClock = tb_clock_window(0x240ba000, 0x1000);
    const uint32_t now = clockMHz();
    LOG("the memory runs at %u MHz; interface %08x %08x, slot %u %s", now, version, config, kSlot, idle() ? "free" : "BUSY");
    const bool cores = openCounter(gCores), all = openCounter(gAll);
    tryCounters(cores, all);
    gCounting = true;
    // Eight slots of at least two commands, version 3, ours unused and without an interrupt.
    if (((version >> 16) & 0xff) != 3 || ((config >> 12) & 0x3f) != kSlot + 1 || ((config >> 27) & 0x1f) < 2 || !idle() || !fast || !slow ||
        tb_load(gRsc, slotReg(gLayout.cmd_enable))) {
        LOG("no requests: the interface is not as expected%s", fast && slow ? "" : ", or the database does not know the buses");
        return 1;
    }
    return 2;
}

// Once, before the first request that stays: does the memory follow, and does it go back?
void tryOut()
{
    gTried = true;
    if (tb710fu_rpmh_irq_update(uintptr_t(gRsc) + kSlots, 1u << kSlot, 0) == UINT32_MAX) {      // the first write to this interface
        LOG("no requests: the interface does not answer");
        gOpened = 1;
        return;
    }
    const uint32_t was = clockMHz();
    const bool up = ask(1) && answered();
    IOSleep(5);
    const uint32_t low = clockMHz();
    const bool top = ask(kTop) && answered();
    IOSleep(5);
    const uint32_t high = gHigh = clockMHz();
    const bool back = ask(0) && answered();
    IOSleep(5);
    LOG("tried: %u MHz, asked for little (%s) %u, for the highest (%s) %u, taken back (%s) %u", was, up ? "answered" : "NO ANSWER", low,
        top ? "answered" : "NO ANSWER", high, back ? "answered" : "NO ANSWER", clockMHz());
    if (!up || !top || !back) {
        LOG("no requests from now on");
        gOpened = 1;
    } else if (was && high <= was + was / 50) {
        LOG("the memory was at its highest already: requests only help once debug.tb321fu_mem_rest lowers the standing one");
    }
}

// ---- the shared cache ----

void l3Open()
{
    gL3.state = -1;
    gCache = tb_clock_window(0x17d90000, 0x1000);
    if (!gCache || !(tb_load(gCache, 0) & 1)) return;
    // Like a core domain's table, but a row on the other source counts as 300 MHz, and the request is at 0x90.
    gL3.found = tb_load(gCache, 0x90);
    uint32_t before = 0;
    bool known = false;
    for (unsigned i = 0; i < CpuSpeed::kRows; ++i) {
        const uint32_t raw = tb_load(gCache, 0x100 + i * 4), khz = raw >> 30 ? (raw & 0xff) * CpuSpeed::kStepKhz : 300000;
        if (khz <= before || khz > 2600000) break;
        before = khz;
        gL3.table.index[gL3.table.rows] = uint8_t(i);
        gL3.table.khz[gL3.table.rows++] = khz;
        known = known || i == gL3.found;
        if (i == gL3.found) break;                              // never above what was found
    }
    gL3.state = known && gL3.table.rows > 2 ? 1 : -1;
    gL3Fall.reset(gL3.found);
    gL3.asked = gL3.found;
    LOG("shared cache: %u rows up to the %u MHz found, %s", gL3.table.rows, before / 1000, gL3.state > 0 ? "usable" : "NOT usable");
}

void l3Ask(uint32_t row)
{
    if (row == gL3.asked) return;
    tb_store(gCache, 0x90, row);
    gL3.asked = row;
    gL3.moved = row != gL3.found;
}

void l3Look(const Look &look)
{
    if (!gL3.state) l3Open();
    if (gL3.state < 0) return;
    const uint32_t want = wantedL3(look);
    unsigned r = 0;
    while (r + 1 < gL3.table.rows && gL3.table.khz[r] < want) ++r;
    l3Ask(gL3Fall.next(gL3.table.index[r], look.ms));
}

void report(uint32_t mode)
{
    LOG("%s: %llu MB/s at the memory on average, %u at most, %llu by the processors; rung %llu.%llu of %u, memory %llu MHz on average; %u requests, %u waited, %u lost",
        mode == 3 ? "at the highest" : mode == 2 ? "by the work" : "only read", gTold.all / gTold.looks, gTold.most, gTold.cores / gTold.looks, gTold.rungs / gTold.looks,
        gTold.rungs * 10 / gTold.looks % 10, kTop, gTold.clock / gTold.looks, gRequests, gWaited, gLost);
    const unsigned lines = gTold.lines + 1;
    gTold = {};
    gTold.lines = lines;
}
}   // namespace

uint32_t tb_memory_look(const TbClockLook &in, uint32_t mode, uint32_t rest, uint32_t l3, uint32_t fast, const uint32_t khz[CpuSpeed::kDomains])
{
    static uint32_t before;
    if (!mode && !l3 && !fast) {
        if (before || gL3.moved || gQuick) tb_memory_release();
        before = 0;
        return 0;
    }
    if ((mode || fast) && !gOpened) gOpened = open();
    if ((mode > 1 || fast) && gOpened == 2 && !gTried) tryOut();
    if ((mode || fast) && gOpened > 0) {
        if (!gCounting) {                                       // after a sleep
            if (gCores.good) begin(gCores);
            if (gAll.good) begin(gAll);
            gCounting = true;
            gCountedAt = 0;
        }
        uint64_t ns = 0;
        if (gCountedAt) absolutetime_to_nanoseconds(in.now - gCountedAt, &ns);
        gMbCores = rate(gCores, ns), gMbAll = rate(gAll, ns);
        gCountedAt = in.now;
    } else {
        gMbCores = gMbAll = kUnknown;
    }
    Look look = {{}, gMbCores, gMbAll, in.lit, in.touched, in.moving, in.ms};
    for (unsigned d = 0; d < CpuSpeed::kDomains; ++d) look.khz[d] = uint32_t(uint64_t(khz[d] ? khz[d] : 3000000) * in.busy[d] / 1000);
    if (l3) l3Look(look);
    else if (gL3.moved) l3Ask(gL3.found), gL3Fall.reset(gL3.found);
    if (gOpened == 2 && (fast || gQuick) && (!gQuickBad || gQuick)) {
        static uint32_t calm;                                   // on at once, off after a tenth of a second
        const bool want = !gQuickBad && restAllowed() && (fast == 2 || (fast && wantedQuick(look)));
        calm = want ? 0 : calm + in.ms;
        if (want != gQuick && (want || !fast || calm >= kHoldMs)) (void)quick(want);
    }
    if (gOpened == 2 && (mode > 1 || gSent || gRest)) {
        const uint32_t want = mode == 2 ? gRung.next(wantedRung(look), in.ms) : mode == 3 ? kTop : 0;
        const uint32_t low = mode == 2 ? rest : 0;
        if (want > gSent) (void)ask(want);                      // up first, so that lowering the standing request never leaves a gap
        if (low != gRest && !gRestBad && (!low || restAllowed()) && !standing(low) && gRestSent) {
            LOG("the standing request stays as the GPU start left it from now on");
            gRestBad = true;
            if (gRest) (void)standing(0);
        }
        if (want < gSent) (void)ask(want);
        if (gStuck > 100) {
            LOG("the request slot does not come free: no requests from now on");
            gOpened = 1;
        }
    }
    if (mode != before && before && gTold.looks) report(before);
    before = mode;
    if (mode && gOpened > 0) {
        ++gTold.looks;
        gTold.ms += in.ms;
        gTold.rungs += gSent;
        gTold.clock += clockMHz();
        gTold.cores += gMbCores == kUnknown ? 0 : gMbCores;
        gTold.all += gMbAll == kUnknown ? 0 : gMbAll;
        if (gMbAll != kUnknown && gMbAll > gTold.most) gTold.most = gMbAll;
        if (gTold.ms >= (gTold.lines < 12 ? 20000u : 300000u)) report(mode);
    }
    const uint32_t most = in.busy[1] > in.busy[2] ? in.busy[1] : in.busy[2];
    const bool work = in.touched || in.moving || most >= 200 || in.busy[3] >= 200 || in.busy[0] >= 500;
    return mode <= 1 && !l3 && fast != 1 ? 40 : work ? 8 : in.lit ? 20 : 40;
}

void tb_memory_release()
{
    if (gOpened > 0) {
        if (gQuick) {
            for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
            if (!quick(false) || !answered(1)) LOG("the quick mode could NOT be taken back");
        }
        if (gRest) (void)standing(0);
        if (gSent) {
            for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
            if (!ask(0) || !answered()) LOG("the request could NOT be taken back");
        }
        if (gCounting && gCores.good) tb_store(gCores.base, gCores.enable, 0);
        if (gCounting && gAll.good) tb_store(gAll.base, gAll.enable, 0);
        gCounting = false;
    }
    gRung.reset(0);
    if (gL3.moved) l3Ask(gL3.found);
    gL3Fall.reset(gL3.found);
}

// ---- for a sleep (Tb321fuNight.cpp), while the clocks' thread keeps away ----

uint32_t tb_memory_clock() { return clockMHz(); }

// A thread, before the sleep: everything read and tried once, the counters off again. Only then may the request be lowered.
bool tb_memory_night_ready()
{
    if (!gL3.state) l3Open();
    if (!gOpened) gOpened = open();
    if (gOpened == 2 && !gTried) tryOut();
    tb_memory_release();
    return gOpened == 2 && gHigh && !gRestBad && restAllowed();
}

// The standing request to a rung, 0: as the GPU start left it. The boot core alone, interrupts masked: nothing here sleeps or logs.
static uint32_t gNightWord[5];
bool tb_memory_night(uint32_t rung)
{
    const uint32_t address[2] = {gMc0.address, gSh0.address};
    const uint32_t value[2] = {rung ? vote(gMc0, kRungs[rung].memory) : kGpuWord, rung ? vote(gSh0, kRungs[rung].cache) : kGpuWord};
    if (gOpened != 2 || rung > kTop) return false;
    if (rung && ((value[0] & kMost) == kMost || (value[1] & kMost) == kMost || (value[0] & kMost) < 30 || (value[1] & kMost) < 30)) return false;
    for (unsigned tries = 0; tries < 4; ++tries) {
        for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
        if (send(address, value) && answered()) { gNightWord[0] = value[0]; gNightWord[1] = value[1]; return true; }
    }
    return false;
}

// The system's inner paths, to their least and back. Not to nothing: Linux keeps SN0 at the least for good.
bool tb_paths_night(bool down)
{
    if (gOpened != 2 || !gPaths) return false;
    const uint32_t each = kCommit | kValid | (down ? 1 : kMost), address[3] = {gPath[0].address, gPath[1].address, gPath[2].address}, value[3] = {each, each, each};
    for (unsigned tries = 0; tries < 4; ++tries) {
        for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
        if (send(address, value, 3) && answered(3)) { gNightWord[2] = gNightWord[3] = gNightWord[4] = each; return true; }
    }
    return false;
}

// For the wake's own requests (Tb321fuChipSleep.h): the last word sent for each bus, so that a wake finds what the sleep left.
unsigned tb_night_asked(uint32_t address[8], uint32_t value[8])
{
    if (gOpened != 2 || !gPaths) return 0;
    const Bus *const bus[5] = {&gMc0, &gSh0, &gPath[0], &gPath[1], &gPath[2]};
    for (unsigned n = 0; n < 5; ++n) address[n] = bus[n]->address, value[n] = gNightWord[n];
    return gNightWord[0] && gNightWord[2] ? 5 : 0;
}

// What this tablet's own Linux 6.1 does (recorded in its recovery, 2026-12-27, with the memory at rest for the whole sleep and a good wake): everything but one request of
// each group is given back while still awake, so that the sleep set has only that one to drop and the wake set only that one to bring back. In a group (SN2 SN3 SN0; CN0
// CN1; QUP0 QUP2 QUP1) only the last says "now" (commit).
bool tb_roads_ahead(bool down)
{
    if (gOpened != 2 || !gPaths) return false;
    struct Group { unsigned n; uint32_t address[3], down[3], up[3]; };
    static const Group group[] = {
        {3, {0x50014, 0x50020, 0x50024}, {kCommit, kCommit, kCommit}, {0x60000001, 0x60003fff, 0x60000001}},              // SN1 SN4 SN5
        {3, {0x50038, 0x5004c, 0x50034}, {kCommit, kCommit, kCommit}, {0x60000001, 0x60000001, 0x60000001}},              // IP0 CO0 CE0
        {2, {0x50028, 0x5002c, 0}, {kCommit, kCommit, 0}, {0x6232909f, 0x60000001, 0}},                                   // MM0 MM1
        {3, {0x5003c, 0x50044, 0x50040}, {0x20004001, 0x20004001, 0x60004001}, {0x20004001, 0x20004001, 0x60004001}},     // QUP0 QUP2 QUP1
        {2, {0x50030, 0x50060, 0}, {0x20000001, kCommit, 0}, {0x20003fff, 0x60003fff, 0}},                                // CN0 CN1
        {3, {0x50018, 0x5001c, 0x50010}, {0, 0, 0x60004001}, {0x275edd7b, 0x275edd7b, 0x675edd7b}},                       // SN2 SN3 SN0
    };
    constexpr unsigned count = sizeof group / sizeof group[0];
    bool good = true;
    for (unsigned k = 0; k < count; ++k) {
        const unsigned at = down ? k : count - 1 - k;
        const Group &g = group[at];
        uint32_t waits = 0;                                     // only a "now" is answered for certain; Linux waits for no other
        for (unsigned c = 0; c < g.n; ++c) waits |= ((down ? g.down : g.up)[c] >> 30 & 1) << c;
        bool done = false;
        for (unsigned tries = 0; tries < 4 && !done; ++tries) {
            for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
            done = send(g.address, down ? g.down : g.up, g.n, waits) && answered(g.n, waits);
        }
        tb321fu_screen_note(26, (down ? 1u : 2u) << 16 | uint32_t(done) << 8 | at);
        good = good && done;
    }
    return good;
}

// Does it take a sleep at all to lose the tablet when nobody asks for the system's inner roads any more? Each step is noted for the next start first.
uint32_t tb_roads_try(uint32_t ms)
{
    if (gOpened != 2 || !gPaths) return 0;
    const uint32_t address[3] = {0x50018, 0x5001c, 0x50010}, off[3] = {kCommit, kCommit, kCommit}, on[3] = {0x20004001, 0x20004001, 0x60004001};    // Linux's
    const uint32_t before = tb_measured(kClockSystemNet);
    uint32_t good = 0;
    for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
    tb321fu_screen_note(24, 1);
    if (!send(address, off, 3)) return 0;
    tb321fu_screen_note(24, 11);                                // sent; nothing touched since
    good |= answered(3) ? 1 : 0;
    tb321fu_screen_note(24, 2 | good << 8);
    tb321fu_screen_note(25, 1u << 31 | (before & 0xffff));
    const uint32_t without = tb_measured(kClockSystemNet);
    tb321fu_screen_note(25, 3u << 30 | (without & 0x3fff) << 16 | (before & 0xffff));
    IODelay(ms * 1000);
    tb321fu_screen_note(24, 3 | good << 8);
    for (unsigned tries = 0; tries < 4 && !(good & 2); ++tries) {
        for (unsigned n = 0; n < 500 && !idle(); ++n) IODelay(10);
        const bool sent = send(address, on, 3);
        tb321fu_screen_note(24, 13 | good << 8);
        if (sent && answered(3)) good |= 2;
    }
    tb321fu_screen_note(24, 4 | good << 8);
    return good;
}

bool tb_cache_night(bool down)
{
    if (gL3.state <= 0) return false;
    l3Ask(down ? gL3.table.index[0] : gL3.found);
    return true;
}

int tb_memory_text(char *text, size_t size)
{
    return snprintf(text, size, "memory state %d clock %u rung %u rest %u quick %u all %d cores %d l3 %u of %u requests %u waited %u lost %u", gOpened, clockMHz(), gSent, gRest, gQuick,
                    int(gMbAll), int(gMbCores), gCache ? (tb_load(gCache, 0x20) & 0xff) * 192 / 10 : 0, gL3.asked, gRequests, gWaited, gLost);
}
