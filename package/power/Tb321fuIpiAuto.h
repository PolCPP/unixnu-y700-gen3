// SPDX-License-Identifier: BSD-2-Clause-Patent
// When the cores may call each other by SGI without anybody switching it (kern.tb321fu_ipi_auto). This is only the deciding part: no kernel type, no
// lock, no clock of its own, so the host tests run these very functions. All of them are called with one lock held (Tb321fuIpiAuto.c).
//
// Set to 1, and after every full wake: ten seconds of rest, a probe, on when the probe answers 0. A probe or a switch that came at a bad moment is
// repeated twice, five seconds apart. A sleep and a strike switch off by themselves (ArmCpuIpi.h). One strike, whoever caused it, ends all of this until
// the next start: it is marked in the same step that takes away what the probe has proven, so no switch can slip in between.
//
// The probe runs without the lock, because it takes some ten milliseconds. Whatever happens meanwhile (0, a sleep, a wake) starts a new turn, and the
// answer of an earlier turn counts for nothing.
#ifndef TB321FU_IPI_AUTO_H
#define TB321FU_IPI_AUTO_H
#include <stdint.h>

enum { kIpiAutoOff, kIpiAutoWaits, kIpiAutoProbes, kIpiAutoOn, kIpiAutoSleeps, kIpiAutoGaveUp, kIpiAutoStruck, kIpiAutoCannot };
enum { kIpiDoRest, kIpiDoWait, kIpiDoProbe };     // what the thread does next: rest until told, wait until .due, probe

struct tb_ipi_auto {
    uint64_t due;                       // the next step, in the caller's clock; 0 none
    uint64_t onSince, onFor;            // how long it was on
    uint64_t rest, again;               // ten seconds, five seconds in the caller's clock
    uint32_t turn;
    uint32_t wanted, asleep, state, tries;
    int32_t answer;                     // the last one of a probe or of the switch
    // since the start of the tablet: set to 1, probes, times switched on, answers other than 0, times given up, sleeps begun and full wakes while wanted
    uint32_t sets, probes, ons, refused, gaveUp, sleeps, wakes;
};

static inline void tb_ipi_auto_enter(struct tb_ipi_auto *a, uint32_t state, uint64_t due, uint64_t now)
{
    if (a->state == kIpiAutoOn && state != kIpiAutoOn) { a->onFor += now - a->onSince; }
    if (a->state != kIpiAutoOn && state == kIpiAutoOn) { a->onSince = now; }
    a->state = state;
    a->due = due;
}

static inline void tb_ipi_auto_begin(struct tb_ipi_auto *a, int isOn, uint64_t now)
{
    a->turn++;
    a->tries = 0;
    if (a->asleep) {
        tb_ipi_auto_enter(a, kIpiAutoSleeps, 0, now);
    } else if (isOn) {                  // a sleep that was called off before a core went, or switched on by hand
        tb_ipi_auto_enter(a, kIpiAutoOn, 0, now);
    } else {
        tb_ipi_auto_enter(a, kIpiAutoWaits, now + a->rest, now);
    }
}

// It did not work this time.
static inline void tb_ipi_auto_again(struct tb_ipi_auto *a, uint64_t now)
{
    if (a->tries < 3) {
        tb_ipi_auto_enter(a, kIpiAutoWaits, now + a->again, now);
    } else {
        a->gaveUp++;
        tb_ipi_auto_enter(a, kIpiAutoGaveUp, 0, now);
    }
}

// 0 done; -1 not after a strike. After 0 the caller switches off, with the same lock held.
static inline int tb_ipi_auto_set(struct tb_ipi_auto *a, int on, int struck, int isOn, uint64_t now)
{
    if (!on) {
        a->wanted = 0;
        a->turn++;
        tb_ipi_auto_enter(a, kIpiAutoOff, 0, now);
        return 0;
    }
    if (struck) { return -1; }
    if (a->wanted && a->state != kIpiAutoGaveUp) { return 0; }
    a->sets += !a->wanted;
    a->wanted = 1;
    tb_ipi_auto_begin(a, isOn, now);
    return 0;
}

static inline int tb_ipi_auto_over(const struct tb_ipi_auto *a) { return !a->wanted || a->state == kIpiAutoStruck || a->state == kIpiAutoCannot; }

// macOS begins a sleep. The way itself goes off when the first core goes, not here: a sleep can still be called off.
static inline void tb_ipi_auto_sleep(struct tb_ipi_auto *a, uint64_t now)
{
    a->asleep = 1;
    if (tb_ipi_auto_over(a)) { return; }
    a->sleeps++;
    a->turn++;
    tb_ipi_auto_enter(a, kIpiAutoSleeps, 0, now);
}

// A full wake, or a sleep that was called off. A dark wake says nothing: the tablet goes back to sleep in a moment.
static inline void tb_ipi_auto_wake(struct tb_ipi_auto *a, int isOn, uint64_t now)
{
    a->asleep = 0;
    if (tb_ipi_auto_over(a)) { return; }
    a->wakes++;
    tb_ipi_auto_begin(a, isOn, now);
}

// The thread, each time it looks: what to do now.
static inline int tb_ipi_auto_step(struct tb_ipi_auto *a, int struck, uint64_t now)
{
    if (tb_ipi_auto_over(a)) { return kIpiDoRest; }
    if (struck) {
        a->turn++;
        tb_ipi_auto_enter(a, kIpiAutoStruck, 0, now);
        return kIpiDoRest;
    }
    if (a->due == 0) { return kIpiDoRest; }
    if (now < a->due) { return kIpiDoWait; }
    a->probes++;
    a->tries++;
    tb_ipi_auto_enter(a, kIpiAutoProbes, 0, now);
    return kIpiDoProbe;
}

// The probe's answer (armcpu_ipi_control(2)) to the turn it was asked in. 1: switch on now, with the same lock held.
static inline int tb_ipi_auto_probed(struct tb_ipi_auto *a, uint32_t turn, int answer, int struck, uint64_t now)
{
    if (a->turn != turn) { return 0; }
    a->answer = answer;
    if (answer == 0 && !struck) { return 1; }
    if (answer == 0) { a->due = now; return 0; }                        // the next step finds the strike
    if (answer == -4) { tb_ipi_auto_begin(a, 1, now); return 0; }       // on already, by hand
    a->refused++;
    if (answer == -1) {                                                 // this board has no such switch
        tb_ipi_auto_enter(a, kIpiAutoCannot, 0, now);
    } else if (answer == -2) {                                          // an SGI did not arrive: not before the next wake
        a->gaveUp++;
        tb_ipi_auto_enter(a, kIpiAutoGaveUp, 0, now);
    } else {
        tb_ipi_auto_again(a, now);
    }
    return 0;
}

// The answer of the switch (armcpu_ipi_control(1)).
static inline void tb_ipi_auto_switched(struct tb_ipi_auto *a, int answer, uint64_t now)
{
    a->answer = answer;
    if (answer == 0) {
        a->ons++;
        tb_ipi_auto_enter(a, kIpiAutoOn, 0, now);
    } else {
        a->refused++;
        tb_ipi_auto_again(a, now);
    }
}
#endif
