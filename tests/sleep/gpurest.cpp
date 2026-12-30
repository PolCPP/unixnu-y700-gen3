// SPDX-License-Identifier: BSD-2-Clause-Patent
// GpuRest.h against a pretended controller: clang++ -std=c++17 -Wall -Wextra -o /tmp/gpurest gpurest.cpp && /tmp/gpurest
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include "../../package/gpu/GpuRest.h"
using namespace gpu_rest;
enum { kBusyFor = 1, kNoAnswer = 2, kCoreStuck = 4, kNoSleep = 8, kNoWake = 16, kNoEnd = 32, kBusFull = 64, kLeftOn = 128 };
struct Tablet {
    unsigned faults = 0, us = 0, bad = 0;
    std::map<uint32_t, uint32_t> reg;
    bool held = false, asleep = false, answered = false;
    // The registers Linux names for this family (a6xx_gmu.xml), as numbers of words from the graphics' start.
    bool known(uint32_t at) {
        for (uint32_t w : {0x1f8ecu, 0x1f8f0u, 0x1f8f1u, 0x1f8c3u, 0x1f800u, 0x1f840u, 0x1f991u, 0x1f993u, 0x23b04u, 0x23b06u, 0x23b07u, 0x23b08u, 0x23b0cu, 0x23b10u, 0x23b14u})
            if ((0x6a000 + at) / 4 == w) return true;
        return false;
    }
    uint32_t rd(uint32_t at) {
        if (!known(at)) { ++bad; printf("  unknown read %x\n", at); }
        if (at == kBusy) return (faults & kBusyFor ? kGpuBusy : 0) | (answered && !(faults & kCoreStuck) ? 0 : kGxBusy);
        if (at == kRsccAnswer) return (reg[kRsccAsk] & kRsccWake) && !(faults & kNoWake) ? kRsccWake : 0;
        return reg[at];
    }
    void wr(uint32_t at, uint32_t v) {
        if (!known(at)) { ++bad; printf("  unknown write %x\n", at); }
        if (at == kReset) held = v & 1;
        if (at == kRsccAsk && v == 1) { if (!held) { ++bad; printf("  sequencer stopped under a running controller\n"); } asleep = !(faults & kNoSleep); }
        if (at == kRsccAsk && v == kRsccWake && !(faults & kNoWake)) { if (!held) { ++bad; printf("  woken under a running controller\n"); } asleep = false; }
        reg[at] = v;
    }
    uint32_t rscc(uint32_t at) { return at == kRsccStatus ? (asleep ? kRsccSleeps : 0) : at == kRsccRuns ? (faults & kNoEnd ? 1 : 0) : (++bad, 0); }
    void wait(unsigned n) { us += n; }
    bool slumber() { if (reg[kCounter]) { ++bad; printf("  counter still on\n"); } return answered = !(faults & kNoAnswer); }
    // A hung core, for cut().
    bool stopped = false, empty = false, cutOff = false;
    unsigned resets = 0;
    void stop() { stopped = true; }
    bool halt() { if (!stopped) { ++bad; printf("  halted before it was stopped\n"); } return empty = !(faults & kBusFull); }
    bool off() { return cutOff || (answered && !(faults & (kCoreStuck | kLeftOn))); }
    void reset() { if (!held || !empty) { ++bad; printf("  reset with the controller running or requests under way\n"); } ++resets; cutOff = true; }
};
static int failed;
static void check(bool ok, const char *what, unsigned f) { if (!ok) { ++failed; printf("FAIL %s, faults %u\n", what, f); } }
int main() {
    for (const auto &[a, b, good] : {std::tuple{1u, 2u, true}, {3u, 3u, true}, {0u, 2u, false}, {1u, 1u, false}, {~0u, ~0u, false}, {1u, ~0u, false}, {~0u, 2u, false}}) {
        const uint32_t answer[2] = {a, b};
        check(drained(answer) == good, "the halts' answers", a);
    }
    for (unsigned f = 0; f < 64; ++f) {
        Tablet t; t.faults = f; t.reg[kCounter] = 1;
        Report r{};
        const bool still_ = quiet(t, r);
        check(still_ == !(f & kBusyFor), "quiet", f);
        if (!still_) { check(!t.held && t.reg[kCounter] == 1, "busy: nothing touched", f); continue; }
        const bool clean = down(t, r);
        check(clean == !(f & (kNoAnswer | kCoreStuck | kNoSleep)), "clean", f);
        check(clean == !r.step, "a reason exactly when not clean", f);
        const std::string why = r.step ? r.step : "";
        check(why == (f & kNoAnswer ? "slumber not answered" : f & kCoreStuck ? "core stays busy" : f & kNoSleep ? "sequencer does not sleep" : ""), "the first reason stays", f);
        check(t.held && t.reg[kRsccAsk] == 0 && t.reg[kFence] == 0 && t.reg[kAoMsk] == ~0u && t.reg[kHostMsk] == ~0u, "held afterwards", f);
        check(t.asleep == !(f & kNoSleep), "requests gone", f);
        for (int tries = 0; tries < 2; ++tries) {                      // and again, as after a try that failed
            const bool up = wake(t, r);
            check(up == !(f & (kNoWake | kNoEnd)), "wakes", f);
            check(t.held && t.reg[kRsccAsk] == 0 && t.reg[kFalBit] == 1 && t.reg[kFalNextBit] == 1, "ready for the firmware", f);
            if (up) check(!t.asleep, "sequencer awake", f);
            t.held = false;                                            // the firmware ran
            (void)still(t, r);
            check(t.held && t.reg[kRsccAsk] == 0, "still again", f);
        }
        check(t.us < 500000, "every wait ends", f);
        check(!t.bad, "only known registers, in order", f);
    }
    for (unsigned f = 0; f < 256; ++f) {                               // the core hangs or works for too long: it is never waited for, only taken off
        Tablet t; t.faults = f; t.reg[kCounter] = 1;
        Report r{};
        const Cut how = cut(t, r);
        if (f & kBusFull) {
            check(how == kCutNot && r.step && !t.resets && !t.held && !t.answered && t.reg[kCounter] == 1, "requests under way: nothing is reset", f);
            continue;
        }
        check((how == kCutClean) == !(f & (kNoAnswer | kCoreStuck | kNoSleep | kLeftOn)) && how != kCutNot, "cut", f);
        check((how == kCutClean) == !r.step, "a reason exactly when by force", f);
        check(t.off() && t.held && t.reg[kRsccAsk] == 0 && t.reg[kFence] == 0, "off and held afterwards", f);
        check(t.resets == ((f & (kNoAnswer | kCoreStuck | kLeftOn)) ? 1u : 0u), "the core's reset only when the controller leaves it on", f);
        check(wake(t, r) == !(f & (kNoWake | kNoEnd)), "wakes after a cut", f);
        check(t.us < 500000 && !t.bad, "every wait of a cut ends, in order", f);
    }
    printf(failed ? "%d FAILED\n" : "gpurest PASS\n", failed);
    return failed != 0;
}
