// SPDX-License-Identifier: BSD-2-Clause-Patent
// The chip's deepest sleep, stage one: what the last core tells the power controller, and what the chip counted while it slept. After the
// OPPO Pad Mini port (GuangYiDing/OPPO-Pad-Mini-macOS-Release, Opd2515Sleep.cpp, Opd2515Rproc.cpp, BSD-2-Clause-Patent). Included once, by Tb321fuSleep.cpp.
#pragma once
#include <string.h>
#include "QcomRpmh.h"
#include "Tb321fuClocks.h"
#include "Tb321fuPower.h"
#include "Tb321fuGraphicsOff.h"
#include "Tb321fuSupply.h"

extern "C" int tb321fu_smem_words(uint16_t item, uint32_t *words, uint32_t count);    // Tb710fuAdsp.cpp: the start of an item everybody may read
extern "C" int tb321fu_smem_adsp(uint16_t item, uint32_t *words, uint32_t count);     // the same: also what only the sound processor shares
extern "C" int tb321fu_audio_rest(int down), tb321fu_sensors_rest(int down);          // Tb710fuAudio.cpp, Tb321fuSensors.cpp
extern "C" bool tb321fu_gpu_resting(void);                                               // gpu/Gpu.cpp
extern "C" volatile uint64_t armcpu_sleep_mark;                                       // ArmCpu.cpp
extern "C" int tb321fu_aoss_say(const char *text);                                   // the same: a message to the always-on processor

namespace chip_sleep {
namespace {
// Value of `set deep`: the state's place, plus 8: OS-initiated mode, as Linux uses it on this chip; 16: the sound processor rests too; 32: the
// memory's and the inner paths' requests go to nothing with the last core; 64: also the configuration path and what the boot firmware left on.
constexpr uint32_t kPlace = 7, kCoordinated = 8, kDspRests = 16, kNoMemory = 32, kNoPaths = 64;
constexpr uint32_t kGicWords = 32 + 64 + 256 + 1024 + 1;
volatile uint32_t *gRsc, *gWho, *gGic, *gCounts, *gOuterAll, *gOuterFrame;
uint32_t *gGicWas;
volatile uint32_t gHow;
// `set order N`: 0 the wake's requests one after the other in the list's order. 1 the inner paths beside each other (SN2 SN3 SN0, as OPPO has them) after the memory
// and the way to the registers. 2 the same, and SN2, SN3 and SN0 go out together: only the last one is waited for. 3 only the rails and the very last one are waited for.
// 4 as 2, and of those three only the last says "now" (commit).
// 6 Linux's way on this very tablet (tb_roads_ahead): needs `set alarm` + 16 and `set supply 65` for the rails to stay as they do there.
// 5 as 2, CE0 and ACV are not asked for again (as OPPO), and mxc wakes where mx and cx do.
uint32_t gOrder;
// `set order` 10 and 12: as 0, 11: as 6, but the memory (MC0) and the shared cache (SH0) wake with the words of this tablet's Linux (10, 11) or of OPPO (12), not at the most.
uint32_t gWords;
constexpr uint32_t kMemoryWords[3][2] = {{0, 0}, {0x600ab82b, 0x600a7785}, {0x63fd4ff5, 0x63e80fa0}};
constexpr uint32_t kWakeOrder[] = {0x50000, 0x50004, 0x50030, 0x50008, 0x50018, 0x5001c, 0x50010, 0x50014, 0x50024, 0x50020, 0x50060, 0x50034, 0x50068, 0x50040, 0x5003c, 0x50044,
                                   0x50048, 0x50028, 0x5002c, 0x50038, 0x5004c};
uint32_t gTry, gTried;                                             // `set order 8` and `9`: the three inner roads to nothing and back for 5 or 500 ms while still awake; they stay in the sleep itself
// `set order` + 16: the graphics' clocks and base supply stay on although they rest (Tb321fuGraphicsOff.h; then the memory's rest never ends).
uint32_t gGraphics;
uint32_t gKeep;                                                    // `set keep N`: requests that stay in a sleep, kKept's places
constexpr uint32_t kKept[8] = {0x50000, 0x50004, 0x50034, 0x5001c, 0x50010, 0x50068, 0x50008, 0x50030};   // MC0 SH0 CE0 SN3 SN0 ACV SH1 CN0
bool gNoOuter, gOtherMost, gScreenRails, gMemoryLeast, gSameOrder;                                      // `set alarm`: not the timer beside the processors; every other bus wakes at the most; the display's rails stay
int32_t gModeAnswer = 1, gItem;
bool gModeOurs;
uint32_t gGicLost, gGicFirst, gLines;
constexpr unsigned kCounted = 6;
struct Rested { uint32_t count; uint64_t ticks; } gBefore[kCounted], gAfter[kCounted];

uint64_t ticksNow() { uint64_t t; __asm__ volatile("isb\n\tmrs %0, cntvct_el0" : "=r"(t)); return t; }
uint64_t hertz() { uint64_t hz; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz)); return hz; }

int32_t suspendMode(uint64_t mode) {
    register uint64_t x0 __asm__("x0") = 0x8400000f;     // PSCI_SET_SUSPEND_MODE: 0 the firmware coordinates the cores, 1 the system does
    register uint64_t x1 __asm__("x1") = mode;
    register uint64_t x2 __asm__("x2") = 0;
    register uint64_t x3 __asm__("x3") = 0;
    __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : : "memory", "cc", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12",
                     "x13", "x14", "x15", "x16", "x17");
    return int32_t(x0);
}

// The rails that only the display, the video decoder and the cameras are on. Awake at the level those ask for (Tb321fuVideo.cpp: 256, nominal).
struct Rail { const char *name; uint32_t at, wake, most; } gRails[] = {{"mmcx.lvl", 0, 0, 0}, {"mxc.lvl", 0, 0, 0}};   // most: the place of 0x180, where mx and cx wake
void railsFind() {
    if (gRails[0].at) return;
    constexpr uint32_t bytes = 0x20000;
    volatile uint32_t *db = tb_clock_window(0x81c60000, bytes);
    uint32_t *copy = db ? static_cast<uint32_t *>(IOMallocData(bytes)) : nullptr;
    if (!copy) return;
    for (uint32_t i = 0; i < bytes; i += 4) copy[i / 4] = tb_load(db, i);
    for (Rail &r : gRails) {
        QcomRpmhResource found = {};
        uint32_t level = 0;
        if (!qcom_cmd_db_find(reinterpret_cast<const uint8_t *>(copy), bytes, r.name, &found) && !qcom_rpmh_level_index(&found, 256, &level) && level) r.wake = r.most = level, r.at = found.address;
        if (r.at && !qcom_rpmh_level_index(&found, 0x180, &level) && level) r.most = level;
        printf("[TB321FU-SLEEP] rail %s: %x, awake at place %u of %u\n", r.name, r.at, r.wake, found.level_count);
    }
    IOFreeData(copy, bytes);
}

// A thread: everything that needs memory or a mapping. False: no deep state then.
bool ready(uint32_t how) {
    if (!gRsc) gRsc = tb_clock_window(0x17a20000, 0x10000);
    (void)tb_measure_ready();
    (void)graphics_off::ready();
    if (!gWho) gWho = tb_clock_window(0x0c320000, 0x1000);
    if (!gGic) gGic = tb_clock_window(0x17100000, 0x10000);
    if (!gCounts) gCounts = tb_clock_window(0x0c3f0000, 0x1000);
    if (!gOuterAll) gOuterAll = tb_clock_window(0x17420000, 0x1000);
    if (!gOuterFrame) gOuterFrame = tb_clock_window(0x17421000, 0x1000);
    if (!gGicWas) gGicWas = static_cast<uint32_t *>(IOMallocZeroData(kGicWords * 4));
    if (!gRsc || !gGic || !gCounts || !gGicWas) return false;
    if (how) railsFind();
    gHow = how;
    return true;
}

// The processors' own count (shared memory item 631: kind, count, entered, left, sum), then the chip's three.
void rested(Rested out[kCounted]) {
    uint32_t w[8] = {};
    gItem = tb321fu_smem_words(631, w, 8);
    if (gItem >= 32) out[0] = {w[1], w[6] | uint64_t(w[7]) << 32};
    for (uint32_t n = 0; gCounts && n < 3; ++n)
        out[n + 1] = {tb_load(gCounts, 0x4c + 32 * n), tb_load(gCounts, 0x60 + 32 * n) | uint64_t(tb_load(gCounts, 0x64 + 32 * n)) << 32};
    // The sound processor's (606) and the small part of it that listens on its own (613); a rest that still lasts counts so far.
    for (uint32_t n = 0; n < 2; ++n) {
        uint32_t v[8] = {};
        if (tb321fu_smem_adsp(n ? 613 : 606, v, 8) < 32) continue;
        const uint64_t in = v[2] | uint64_t(v[3]) << 32, left = v[4] | uint64_t(v[5]) << 32, now = ticksNow();
        out[4 + n] = {v[1], (v[6] | uint64_t(v[7]) << 32) + (in > left && now > in ? now - in : 0)};
    }
}

// ---- the requests that go away with the last core and are back before it runs (after Opd2515SleepVotes.h; Linux: rpmh-rsc.c, bcm-voter.c) ----
constexpr uint32_t kSets = 0xd00, kSleepSet = 3, kWakeSet = 5, kActive = 3, kFast = 7, kNothing = 1u << 30;   // tcs-config of rsc@17a00000: 3 active, 2 sleep, 2 wake, fast path
struct Vote { uint32_t bus, sleep, wake; } gVotes[32];   // two sets of sixteen each way
unsigned gVoteCount;
int32_t gVoteAnswer;               // votes written; -1 none known, -12 the graphics were still on their way, -13 the storage did not rest, -11 the sound processor did not rest, -16 a request was still under way, -5 not the layout this was made for
uint32_t gRailsGone;               // which of supply::gRails were among them
uint32_t gDspMs;                   // how long the last core waited for the sound processor
uint32_t gSeen[2];                 // of the last sleep: commands the controller says it carried out, sleep and wake
uint32_t gMemoryClock[2];          // MHz as the last core went and as it came back: the wake set asks for the most, so only that set can have raised it

void votesOff(const QcomRscLayout &l) {
    for (uint32_t t = kSleepSet; t < kWakeSet + 2; ++t) tb_store(gRsc, kSets + l.tcs_stride * t + l.cmd_enable, 0);
}
// The OPPO's sound processor hung for good when the requests went away while it still worked: at most 1.5 s for it to lie down.
bool dspRests() {
    const uint64_t from = ticksNow();
    for (;;) {
        uint32_t v[6] = {};
        const bool known = tb321fu_smem_adsp(606, v, 6) >= 24;
        gDspMs = uint32_t((ticksNow() - from) / (hertz() / 1000));
        if (known && (v[2] | uint64_t(v[3]) << 32) > (v[4] | uint64_t(v[5]) << 32)) return true;
        if (!known || gDspMs > 1500) return false;
        IODelay(200);
    }
}
int32_t votesPut(const QcomRscLayout &l);
int32_t gAhead;                    // Linux's way: 1 the requests given back ahead, 2 back again, -1 not answered
int32_t votesWrite() {
    gVoteCount = gRailsGone = 0;
    gSeen[0] = gSeen[1] = 0;
    if ((gHow & kPlace) != 3 || !(gHow & (kNoMemory | kNoPaths))) return 0;
    if (tb321fu_night_restless) return -12;
    if (supply::refused()) return -13;
    const QcomRscLayout l = qcom_rsc_layout(tb_load(gRsc, 0));
    if (l.tcs_stride != 672 || l.cmd_stride != 24) return -5;
    uint32_t bus[8] = {}, word[8] = {};
    gRailsGone = supply::rails();
    // The first to come back: xo, mx, mxc, cx, mmcx (OPPO's order), then what lives on them.
    const bool dark = (gHow & kNoMemory) && tb321fu_screen_dark() > 1;
    const auto main = [](unsigned n) { if (gRailsGone >> n & 1) gVotes[gVoteCount++] = {supply::gRails[n].at, 0, supply::gRails[n].wake}; };
    const auto screen = [&](const Rail &r) { if (dark && !gScreenRails && r.at) gVotes[gVoteCount++] = {r.at, 0, r.wake}; };
    main(0), main(1), screen(gRails[1]), main(2), screen(gRails[0]);
    if (gOrder == 6) {                                                                             // as this tablet's Linux writes them, see tb_roads_ahead
        const unsigned n = tb_night_asked(bus, word);
        if (n < 2 || bus[0] != 0x50000 || bus[1] != 0x50004) { gVoteCount = 0; return -1; }
        const Vote ours[] = {{0x50000, kNothing, word[0] | 0x3fff}, {0x50004, 0, (word[1] | 0x3fff) & ~kNothing}, {0x50008, kNothing, 0x60000001}, {0x50010, kNothing, 0x60004001},
            {0x50030, kNothing, 0x60000001}, {0x5003c, 0, 0x20004001}, {0x50044, 0, 0x20004001}, {0x50040, kNothing, 0x60004001}, {0x50068, kNothing, 0x60000003},
            {0x50058, 0x60000000, 0x60000001}, {0x5005c, 0x60000000, 0x60000001}};                 // MC0 SH0+SH1 SN0 CN0 QUP0+QUP2+QUP1 ACV MC4 SH5
        for (const Vote &v : ours) gVotes[gVoteCount++] = v;
        if (gWords) gVotes[0].wake = kMemoryWords[gWords][0], gVotes[1].wake = kMemoryWords[gWords][1] & ~kNothing;
        if (!dspRests()) { gVoteCount = 0; return -11; }
        gAhead = 1;
        if (!tb_roads_ahead(true)) { gVoteCount = 0; return -16; }
        return votesPut(l);
    }
    if (gHow & kNoMemory) {
        const unsigned n = tb_night_asked(bus, word);
        static_assert(5 + 5 + 1 + 3 + 2 + 10 <= sizeof gVotes / sizeof gVotes[0]);               // the rails, these, ACV, the paths, the display's, the rest
        if (n > 5) return -1;
        for (unsigned i = 0; i < n; ++i) gVotes[gVoteCount++] = {bus[i], kNothing, i < 2 ? word[i] | 0x3fff : word[i]}, gVotes[gVoteCount - 1].sleep = !i && gMemoryLeast ? 0x60004001 : kNothing;   // MC0 and SH0 wake at the most
        if (n) gVotes[gVoteCount++] = {0x50068, kNothing, 0x60000001};                             // ACV, as the GPU's start asked for it
    }
    if (gHow & kNoPaths) {
        static const Vote more[] = {{0x50008, kNothing, 0x60000001}, {0x50030, kNothing, 0x60000001}, {0x50040, kNothing, 0x60004001}};   // SH1, CN0, QUP1
        for (const Vote &v : more) gVotes[gVoteCount++] = v;
    }
    if (gVoteCount && tb321fu_screen_dark()) {                                                     // the display's way to the memory, MM0 and MM1, as the boot firmware asked
        static const Vote more[] = {{0x50028, kNothing, 0x6232909f}, {0x5002c, kNothing, 0x60000001}};
        for (const Vote &v : more) gVotes[gVoteCount++] = v;
    }
    if (gVoteCount && supply::buses()) {
        // Every other bus node of this chip that serves the processors, the storage, USB, Wi-Fi and the small serial ports. What the boot firmware asked there
        // nobody can read, so the two on the way to the storage, USB and Wi-Fi (SN2, SN4) wake at the most and the others at the least, never at nothing.
        static const struct { uint32_t group; Vote vote; } other[] = {{1, {0x50014, kNothing, 0x60000001}}, {1, {0x50024, kNothing, 0x60000001}},                       // SN1 SN5
            {2, {0x50018, kNothing, 0x60003fff}}, {4, {0x50020, kNothing, 0x60003fff}}, {8, {0x50038, kNothing, 0x60000001}},                                          // SN2; SN4; IP0
            {16, {0x5003c, kNothing, 0x60004001}}, {16, {0x50044, kNothing, 0x60004001}}, {16, {0x50048, kNothing, 0x60004001}},                                       // QUP0 QUP2 QUP3
            {32, {0x5004c, kNothing, 0x60000001}}, {64, {0x50060, kNothing, 0x60000001}}};                                                                            // CO0; CN1
        for (const auto &o : other) if (supply::bus(o.group)) gVotes[gVoteCount++] = o.vote;
    }
    // The wake's words of the least kind (no average, the lowest peak) may leave SN0 and SN2 standing when both come from nothing: OPPO's words, a lot for the system's
    // inner paths and a least with an average for the others (some are masks, not amounts). ACV is one of those and stays as it is.
    if (gOtherMost)
        for (unsigned i = 0; i < gVoteCount; ++i) {
            const uint32_t bus = gVotes[i].bus;
            if (bus == 0x50010 || bus == 0x50018 || bus == 0x5001c) gVotes[i].wake = 0x675edd7b;
            else if (bus >> 16 == 5 && bus != 0x50068) gVotes[i].wake |= 0x60004000;
        }
    if (const uint32_t keep = gKeep | (gTry ? 0x18 : 0)) {
        unsigned left = 0;
        for (unsigned i = 0; i < gVoteCount; ++i) {
            bool stays = false;
            for (uint32_t k = 0; k < 8; ++k) stays |= keep >> k & 1 && gVotes[i].bus == kKept[k];
            stays |= gTry && gVotes[i].bus == 0x50018;
            if (!stays) gVotes[left++] = gVotes[i];
        }
        gVoteCount = left;
    }
    if (gWords)
        for (unsigned i = 0; i < gVoteCount; ++i)
            if (gVotes[i].bus == 0x50000 || gVotes[i].bus == 0x50004) gVotes[i].wake = kMemoryWords[gWords][gVotes[i].bus >> 2 & 1];
    if (gOrder == 5)
        for (unsigned i = 0; i < gVoteCount; ++i) {
            if (gVotes[i].bus == 0x50034 || gVotes[i].bus == 0x50068) gVotes[i].wake = kNothing;
            if (gRails[1].at && gVotes[i].bus == gRails[1].at) gVotes[i].wake = gRails[1].most;
        }
    if (gOrder) {
        const auto place = [](uint32_t bus) { uint32_t n = 0; while (n < sizeof kWakeOrder / 4 && kWakeOrder[n] != bus) ++n; return bus >> 16 == 5 ? n + 1 : 0; };   // the rails first, as they are
        for (unsigned i = 1; i < gVoteCount; ++i)
            for (unsigned k = i; k && place(gVotes[k].bus) < place(gVotes[k - 1].bus); --k) { const Vote v = gVotes[k]; gVotes[k] = gVotes[k - 1]; gVotes[k - 1] = v; }
    }
    if (!gVoteCount) return -1;
    if (!dspRests()) { gVoteCount = 0; return -11; }
    return votesPut(l);
}
int32_t votesPut(const QcomRscLayout &l) {
    const bool same = gSameOrder || gOrder == 6;
    for (uint32_t t = 0; t <= kFast; t = t + 1 == kActive ? kFast : t + 1) {
        const uint32_t at = kSets + l.tcs_stride * t;
        if (tb_load(gRsc, at + l.cmd_enable) && !(tb_load(gRsc, at + l.status) & 1)) { gVoteCount = 0; return -16; }
    }
    votesOff(l);
    for (uint32_t t = kSleepSet; t < kWakeSet + 2; ++t) tb_store(gRsc, kSets + l.tcs_stride * t + l.wait_for_cmpl, 0);
    for (uint32_t t = kSleepSet; t < kWakeSet + 2; ++t)                                            // off for certain before they change (Linux: write_tcs_reg_sync)
        for (unsigned n = 0; tb_load(gRsc, kSets + l.tcs_stride * t + l.cmd_enable) && n < 1000; ++n) IODelay(1);
    for (unsigned i = 0; i < gVoteCount; ++i)
        for (uint32_t wake = 0; wake < 2; ++wake) {
            const uint32_t n = wake || same ? i : gVoteCount - 1 - i;                                         // the first to come back are the last to go
            const uint32_t at = kSets + l.tcs_stride * ((wake ? kWakeSet : kSleepSet) + n / 16) + l.cmd_stride * (n % 16);
            tb_store(gRsc, at + l.cmd_msgid, 8 | 1u << 16 | (wake && (gOrder != 6 || gVotes[i].bus >> 16 != 5 || gVotes[i].wake & kNothing) ? 1u << 8 : 0));                              // a write of 8 bytes; the wake's want an answer
            tb_store(gRsc, at + l.cmd_addr, gVotes[i].bus);
            tb_store(gRsc, at + l.cmd_data, wake ? gVotes[i].wake : gVotes[i].sleep);
        }
    const auto inner = [](unsigned i) { return i < gVoteCount && (gVotes[i].bus == 0x50018 || gVotes[i].bus == 0x5001c || gVotes[i].bus == 0x50010); };
    uint32_t loose = 0;                                                                              // wake commands the next does not wait for
    for (unsigned i = 0; i + 1 < gVoteCount; ++i)
        if ((gOrder == 2 || gOrder == 4 || gOrder == 5) ? inner(i) && inner(i + 1) : gOrder == 6 ? gVotes[i].bus >> 16 == 5 && !(gVotes[i].wake & kNothing) : gOrder == 3 && gVotes[i].bus >> 16 == 5) {
            loose |= 1u << i;
            if (gOrder == 4) tb_store(gRsc, kSets + l.tcs_stride * (kWakeSet + i / 16) + l.cmd_stride * (i % 16) + l.cmd_data, gVotes[i].wake & ~(1u << 30));
        }
    for (uint32_t t = 0; t < 2; ++t) {
        const unsigned have = gVoteCount > 16 * t ? gVoteCount - 16 * t : 0;
        const uint32_t all = have >= 16 ? 0xffff : (1u << have) - 1;
        tb_store(gRsc, kSets + l.tcs_stride * (kWakeSet + t) + l.wait_for_cmpl, all & ~(loose >> 16 * t));                // each done before the next, and before a core runs
        tb_store(gRsc, kSets + l.tcs_stride * (kSleepSet + t) + l.cmd_enable, all);
        tb_store(gRsc, kSets + l.tcs_stride * (kWakeSet + t) + l.cmd_enable, all);
    }
    return int32_t(gVoteCount);
}
void votesTakeBack() {
    if (gVoteAnswer <= 0) return;
    const QcomRscLayout l = qcom_rsc_layout(tb_load(gRsc, 0));
    for (unsigned i = 0; i < gVoteCount; ++i)
        for (uint32_t wake = 0; wake < 2; ++wake)
            if (tb_load(gRsc, kSets + l.tcs_stride * ((wake ? kWakeSet : kSleepSet) + (wake || gSameOrder || gOrder == 6 ? i : gVoteCount - 1 - i) / 16) + l.cmd_stride * ((wake || gSameOrder || gOrder == 6 ? i : gVoteCount - 1 - i) % 16) + l.cmd_data + 4) & 1u << (wake ? 16 : 8)) gSeen[wake] |= 1u << i;
    votesOff(l);
}

// How long the memory spent at each speed and in each of its own rests, as the power controller counts it (Linux: qcom_stats.c, ddr_stats). A thread: before a sleep
// and after it.
struct Mode { uint32_t name; uint64_t ticks; } gModes[20];
void memoryModes(bool after) {
    if (!gCounts || tb_load(gCounts, 0xb8) != 0xa1157a75 || tb321fu_aoss_say("{class: ddr, action: freqsync}")) return;
    IOSleep(20);
    const uint32_t count = tb_load(gCounts, 0xbc);
    char text[360] = {};
    int at = 0;
    for (uint32_t n = 0; n < count && n < 20 && at >= 0 && at < int(sizeof text); ++n) {
        const Mode now = {tb_load(gCounts, 0xc0 + 16 * n), tb_load(gCounts, 0xc8 + 16 * n) | uint64_t(tb_load(gCounts, 0xcc + 16 * n)) << 32};
        const uint64_t ms = (now.ticks - gModes[n].ticks) / (hertz() / 1000);
        if (after && gModes[n].name == now.name && ms && ((now.name >> 8 & 0xff) < 2))
            at += now.name >> 8 & 0xff ? snprintf(text + at, sizeof text - size_t(at), ", %u MHz %llu ms", now.name >> 16, ms) : snprintf(text + at, sizeof text - size_t(at), ", rest %x %llu ms", now.name & 0xff, ms);
        gModes[n] = now;
    }
    if (after) printf("[TB321FU-SLEEP] the memory since before the sleep:%s\n", text[0] ? text + 1 : " no count");
}

// In threads, as the system goes to sleep and comes back.
int gSound, gSensors;
void parts(bool sleeping) {
    static bool resting;
    if (sleeping == resting || (sleeping && !(gHow & kDspRests))) return;
    resting = sleeping;
    if (sleeping) memoryModes(false);
    gSensors = tb321fu_sensors_rest(sleeping);
    gSound = tb321fu_audio_rest(sleeping);
    if (sleeping) printf("[TB321FU-SLEEP] sound %s (%d), sensors %s (%d)\n", gSound ? "NOT at rest" : "at rest", gSound, gSensors ? "NOT at rest" : "at rest", gSensors);
}

// What the interrupt distributor holds beside the enables, which ArmCpu puts back: groups, edges, priorities, routes, the main switch.
template <typename F> void gicWords(F each) {
    gLines = ((tb_load(gGic, 4) & 31) + 1) * 32;
    if (gLines > 1020) gLines = 1020;
    for (uint32_t i = 32; i < gLines; i += 32) each(i / 32, 0x80 + i / 8);
    for (uint32_t i = 32; i < gLines; i += 16) each(32 + i / 16, 0xc00 + i / 4);
    for (uint32_t i = 32; i < gLines; i += 4) each(96 + i / 4, 0x400 + i);
    for (uint32_t i = 32; i < gLines; ++i) each(352 + i, 0x6000 + 8 * i);
}

// Tells the power controller when this processor wants to run again (Linux: rpmh_rsc_write_next_wakeup); ~0: nothing planned.
void nextWake(uint64_t at) {
    tb_store(gRsc, 0x40, uint32_t(at));
    tb_store(gRsc, 0x38, (uint32_t(at >> 32) & 0xffffff) | 0x80000000u);
}

// The processor's own timer stands still in these states (local-timer-stop in the device tree): Linux wakes by the timer beside the processors instead
// (timer@17420000, frame 0; its interrupts are SPI 8, and 6 for the virtual one). It runs on its own count, so it gets what is left, not a time.
struct Outer { uint32_t frames, access, control[2], pending; bool set; } gOuter;
void outerSet(uint64_t left) {
    gOuter = {};
    if (!gOuterAll || !gOuterFrame) return;
    gOuter.frames = tb_load(gOuterAll, 8);
    tb_store(gOuterAll, 0x40, 0x3f);                                                            // CNTACR0: as Linux asks for it
    gOuter.access = tb_load(gOuterAll, 0x40);
    for (uint32_t line = 38; line <= 40; line += 2) {
        const auto change = [&](uint32_t at, uint32_t clear, uint32_t set) { tb_store(gGic, at, (tb_load(gGic, at) & ~clear) | set); };
        change(0x80 + line / 32 * 4, 0, 1u << line % 32);                                       // group 1
        change(0x400 + line / 4 * 4, 0xffu << 8 * (line % 4), 0x80u << 8 * (line % 4));
        change(0xc00 + line / 16 * 4, 3u << 2 * (line % 16), 0);                                // a level
        tb_store(gGic, 0x6000 + 8 * line, 0), tb_store(gGic, 0x6004 + 8 * line, 0);             // the boot core
        tb_store(gGic, 0x100 + line / 32 * 4, 1u << line % 32);
    }
    for (uint32_t n = 0; n < 2; ++n) {                                                          // 0 the physical timer, 1 the virtual one
        uint32_t high, low;
        do { high = tb_load(gOuterFrame, 8 * n + 4); low = tb_load(gOuterFrame, 8 * n); } while (high != tb_load(gOuterFrame, 8 * n + 4));
        const uint64_t at = (uint64_t(high) << 32 | low) + left;
        tb_store(gOuterFrame, 0x2c + 16 * n, 0);
        tb_store(gOuterFrame, 0x20 + 16 * n, uint32_t(at));
        tb_store(gOuterFrame, 0x24 + 16 * n, uint32_t(at >> 32));
        tb_store(gOuterFrame, 0x2c + 16 * n, 1);
    }
    __asm__ volatile("dsb sy");
    gOuter.set = true;
}
void outerStop() {
    if (!gOuter.set) return;
    gOuter.pending = tb_load(gGic, 0x204);
    for (uint32_t n = 0; n < 2; ++n) gOuter.control[n] = tb_load(gOuterFrame, 0x2c + 16 * n), tb_store(gOuterFrame, 0x2c + 16 * n, 0);
    tb_store(gGic, 0x184, 1u << 6 | 1u << 8);
    __asm__ volatile("dsb sy");
}

// The boot core alone, interrupts masked.
void down(uint32_t seconds) {
    if (!gHow) return;
    gOuter.set = false;
    armcpu_sleep_mark = tb321fu_screen_trail_place();
    rested(gBefore);
    gGicLost = gGicFirst = 0;
    gGicWas[kGicWords - 1] = tb_load(gGic, 0);
    gicWords([](uint32_t n, uint32_t at) { gGicWas[n] = tb_load(gGic, at); });
    if ((gHow & kPlace) == 3 && seconds && !gNoOuter) outerSet(seconds * hertz() + hertz() / 200);   // a little after our own, which ends a wait that did not go deep
    gModeAnswer = 1;
    if (gHow & kCoordinated) {
        for (unsigned n = 0; n < 200 && gModeAnswer; ++n) {      // refused while another core is still on its way out
            gModeAnswer = suspendMode(1);
            if (gModeAnswer) IODelay(100);
        }
        gModeOurs = gModeAnswer == 0;
    }
    supply::down((gHow & kPlace) == 3 && gHow & kNoMemory && !tb321fu_night_restless);
    tb321fu_screen_trail(10);
    tb321fu_screen_note(24, 0), tb321fu_screen_note(25, 0); tb321fu_screen_note(26, 0);
    if ((gHow & kPlace) == 3 && gHow & kNoMemory && !(gGraphics & 1) && !tb321fu_night_restless && tb321fu_gpu_resting()) graphics_off::off(7);
    if (gTry) gTried = tb_roads_try(gTry);
    gVoteAnswer = votesWrite();
    if (gVoteAnswer <= 0) gRailsGone = 0;
    gMemoryClock[0] = tb_memory_clock();
    // For the next start, should this sleep never end (Tb321fuScreen.cpp shows it): the counter, and of each of the chip's three rests how often, the last one's begin and end.
    const uint64_t now = ticksNow();
    tb321fu_screen_note(0, uint32_t(now)), tb321fu_screen_note(1, uint32_t(now >> 32)), tb321fu_screen_note(2, uint32_t(gVoteAnswer));
    for (uint32_t n = 0; gCounts && n < 3; ++n)
        for (uint32_t i = 0; i < 5; ++i) tb321fu_screen_note(4 + 5 * n + i, tb_load(gCounts, 0x4c + 32 * n + 4 * i));
    // A little after our own timer: it must have run out when the core is back.
    if ((gHow & kPlace) == 3) nextWake(seconds ? ticksNow() + seconds * hertz() + hertz() / 200 : ~0ull);
}
void up() {
    if (!gHow) return;
    outerStop();
    if (gAhead == 1) gAhead = tb_roads_ahead(false) ? 2 : -1;
    graphics_off::on();
    gMemoryClock[1] = tb_memory_clock();
    votesTakeBack();
    tb321fu_screen_trail(11);
    supply::up();
    if (gModeOurs) { (void)suspendMode(0); gModeOurs = false; }
    if ((gHow & kPlace) == 3) nextWake(~0ull);
    if (gGicWas[kGicWords - 1] != tb_load(gGic, 0)) { ++gGicLost; tb_store(gGic, 0, gGicWas[kGicWords - 1] & 0x7fffffff); }
    gicWords([](uint32_t n, uint32_t at) {
        if (tb_load(gGic, at) == gGicWas[n]) return;
        if (!gGicLost++) gGicFirst = at;
        tb_store(gGic, at, gGicWas[n]);
    });
    rested(gAfter);
}

void report() {
    static const char *const name[kCounted] = {"processors", "chip", "main supply", "memory", "sound", "sound's small part"};
    char text[320] = {};
    int at = 0;
    for (unsigned n = 0; n < kCounted && at >= 0 && at < int(sizeof text); ++n)
        at += snprintf(text + at, sizeof text - size_t(at), "%s %s %u times %llu ms", n ? "," : "", name[n], gAfter[n].count - gBefore[n].count,
                       (gAfter[n].ticks - gBefore[n].ticks) / (hertz() / 1000));
    printf("[TB321FU-SLEEP] rested:%s; mode %d; interrupt controller lost %u (first %x); count item %d\n[TB321FU-SLEEP] rested, requests: %d, carried out %x and %x, waited %u ms for the sound; the memory at %u MHz before, %u after\n", text, gModeAnswer, gGicLost, gGicFirst, gItem,
           gVoteAnswer, gSeen[0], gSeen[1], gDspMs, gMemoryClock[0], gMemoryClock[1]);
    if (gOuter.set) printf("[TB321FU-SLEEP] the outer timer: frames %x access %x, at the wake %x %x, pending %x\n", gOuter.frames, gOuter.access, gOuter.control[0], gOuter.control[1], gOuter.pending);
    graphics_off::report();
    if (gOrder == 6) printf("[TB321FU-SLEEP] Linux's way: the requests given back ahead %s\n", gAhead == 2 ? "are back" : gAhead < 0 ? "NOT ANSWERED" : "were not touched");
    gAhead = 0;
    if (gTry) printf("[TB321FU-SLEEP] the three roads off for %u ms while awake: %s, back: %s\n", gTry, gTried & 1 ? "answered" : "NO ANSWER", gTried & 2 ? "answered" : "NO ANSWER");
    supply::report(gRailsGone);
}

// Who kept the chip up: one line per second, a count for each of 28 requesters (Linux: sys_pm_vx.c). Needs `set deep 128` first.
void blockers() {
    memoryModes(true);
    if (!gWho) return;
    const uint32_t head = tb_load(gWho, 0), rows = head >> 8 & 0xff, kind = head & 0xff;
    printf("[TB321FU-SLEEP] blockers: %08x %08x\n", head, tb_load(gWho, 4));
    if ((kind != 0xaa && kind != 0xcc && kind != 0xdd) || !rows) return;
    for (uint32_t r = 0, at = 8; r < rows && r < 16 && at + 32 <= 0x400; ++r, at += 32) {
        const uint32_t time = tb_load(gWho, at);
        if (!time) break;
        char text[200] = {};
        int used = 0;
        for (uint32_t n = 0; n < 28 && used >= 0 && used < int(sizeof text); ++n)
            if (const uint32_t v = tb_load(gWho, at + 4 + (n & ~3u)) >> (8 * (n & 3)) & 0xff)
                used += snprintf(text + used, sizeof text - size_t(used), " %u=%u", n, v);
        printf("[TB321FU-SLEEP] blockers %x:%s\n", time, text);
    }
}

// Who asks for the memory (132) and who holds the chip's main supply, at which level (133): the power controller writes its answer behind the
// memory's own counts (facts from Linux: qcom_stats.c, sys_pm_vx.c). A thread.
int who(bool supply) {
    static const char *const name[28] = {"TZ", "L3", "HLOS", "HYP", "SECPROC", "AUDIO", "AOP", "DEBUG", "GPU", "DISPLAY", "COMPUTE_DSP", "TME_HW", "TME_SW", "MDM_SW", "MDM_HW", "MDM_Q6",
        "WLAN_RF", "WLAN_BB", "CAM_IFE0", "CAM_IFE1", "CAM_IFE2", "PCI0", "PCI1", "DDR_AUX", "ARC_CPRF", "25", "26", "27"};
    if (!gCounts) gCounts = tb_clock_window(0x0c3f0000, 0x1000);
    if (!gCounts || tb_load(gCounts, 0xb8) != 0xa1157a75 || tb_load(gCounts, 0xbc) > 20) return -5;
    const uint32_t from = 0xc0 + 16 * tb_load(gCounts, 0xbc);
    const int answer = tb321fu_aoss_say(supply ? "{class: misc_debug, res: cx_vote}" : "{class: ddr, res: drvs_ddr_votes}");
    if (answer) return answer;
    IOSleep(20);
    char text[400] = {};
    int at = 0;
    for (uint32_t n = 0; n < 28 && at >= 0 && at < int(sizeof text); ++n) {
        const uint32_t v = supply ? tb_load(gCounts, from + (n & ~3u)) >> (8 * (n & 3)) & 0xff : tb_load(gCounts, from + 4 * n);
        if (!v || v == 0xdeaddead || v == 0xffffdead || (supply && v == 0xff)) continue;
        at += supply ? snprintf(text + at, sizeof text - size_t(at), " %s=%u", name[n], v) : snprintf(text + at, sizeof text - size_t(at), " %s=%u/%u", name[n], v >> 14 & 0x3fff, v & 0x3fff);
    }
    printf("[TB321FU-SLEEP] who %s:%s\n", supply ? "holds the main supply (level)" : "asks for the memory (average/peak)", text[0] ? text : " nobody");
    return 0;
}

int watch(uint32_t what) {
    return tb321fu_aoss_say(what == 128 ? "{class: lpm_mon, type: cxpc, dur: 1000, flush: 5, ts_adj: 1}" :
                            what == 129 ? "{class: lpm_mon, type: rbsc, dur: 1000, flush: 5, ts_adj: 1}" :
                                          "{class: lpm_mon, type: cxpc, dur: 1000, flush: 1, log_once: 1}");
}
}   // namespace
}   // namespace chip_sleep
