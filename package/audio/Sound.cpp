// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// Starts the sound of the tb321fu: the audio DSP (adsp=2), then the two speakers and their graph (audio=1..4), and a
// thread that prints one block of state each time something in it changed.
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include <string.h>

extern "C" void tb710fu_adsp_probe(void);
extern "C" void tb710fu_adsp_report(void);
extern "C" void tb710fu_audio_start(void);
extern "C" void native_tb321fu_motion_start(void);
extern "C" void tb321fu_extras_start(void);   // package/power/Tb321fuExtras.h
extern "C" void native_tb321fu_battery_start(void);
extern "C" void native_tb321fu_bluetooth_start(void) __attribute__((weak_import));
extern "C" void tb710fu_audio_report(void);
extern "C" volatile int32_t native_tb710fu_adsp_stats[16];
extern "C" volatile int32_t native_tb710fu_audio_stats[16];
extern "C" volatile int32_t native_tb710fu_audio_client[20];

// The apps RSC is shared: the GPU's votes use TCS 0, the audio DSP's TCS 1, but both use its one interrupt enable word and
// its interrupt line. Recursive, because the DSP's vote serves DSP events while it waits, and one of those votes again.
static IORecursiveLock *gRscLock;

extern "C" void native_tb321fu_rsc_lock(bool take)
{
    if (!take) {
        IORecursiveLockUnlock(__atomic_load_n(&gRscLock, __ATOMIC_ACQUIRE));
        return;
    }
    IORecursiveLock *lock = __atomic_load_n(&gRscLock, __ATOMIC_ACQUIRE);
    while (!lock) {
        IORecursiveLock *made = IORecursiveLockAlloc();
        if (!made) {
            IOSleep(1);
        } else if (__atomic_compare_exchange_n(&gRscLock, &lock, made, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            lock = made;
        } else {
            IORecursiveLockFree(made);
        }
    }
    IORecursiveLockLock(lock);
}

// Changes some bits of the RSC's interrupt enable word; the word before, or UINT32_MAX when it cannot be read.
extern "C" uint32_t tb710fu_rpmh_irq_update(uintptr_t address, uint32_t mask, uint32_t value)
{
    volatile uint32_t *word = reinterpret_cast<volatile uint32_t *>(address);
    native_tb321fu_rsc_lock(true);
    const uint32_t before = *word;
    if (before != UINT32_MAX) {
        *word = (before & ~mask) | (value & mask);
        __asm__ volatile("dsb sy" ::: "memory");
    }
    native_tb321fu_rsc_lock(false);
    return before;
}

static const unsigned kPauseMs = 2000, kPlayingEvery = 30;

static void report(void *, wait_result_t)
{
    // Not the counters that move with every period or message: those would print for as long as something plays.
    static const uint8_t dsp[] = {0, 1, 3, 11, 12, 13, 14}, sound[] = {0, 2, 3, 5, 8, 9, 10, 12, 15};
    static const uint8_t client[] = {0, 1, 2, 3, 5, 6, 8, 16, 17};
    int32_t before[sizeof(dsp) + sizeof(sound) + sizeof(client)], now[sizeof(before) / sizeof(before[0])];
    int32_t played = 0;
    memset(before, 0xff, sizeof(before));
    thread_set_thread_name(current_thread(), "tb321fu-sound-report");
    for (unsigned round = 0;; ++round) {
        unsigned n = 0;
        for (uint8_t at : dsp) {
            now[n++] = native_tb710fu_adsp_stats[at];
        }
        for (uint8_t at : sound) {
            now[n++] = native_tb710fu_audio_stats[at];
        }
        for (uint8_t at : client) {
            now[n++] = native_tb710fu_audio_client[at];
        }
        const bool moved = memcmp(before, now, sizeof(now)) != 0;
        if (moved || (round % kPlayingEvery == 0 && native_tb710fu_audio_stats[13] != played)) {
            memcpy(before, now, sizeof(now));
            played = native_tb710fu_audio_stats[13];
            tb710fu_adsp_report();
            tb710fu_audio_report();
        }
        IOSleep(kPauseMs);
    }
}

extern "C" void tb321fu_buttons_start(void), tb321fu_sleep_start(void);   // package/power/Tb321fuPower.h
extern "C" void tb321fu_clocks_start(void);                                // package/power/Tb321fuClocks.cpp

// Before launchd starts: the add-on that holds the DSP's images and the speaker settings is given back then.
extern "C" void native_tb321fu_sound_start(void)
{
    if (native_tb321fu_bluetooth_start) native_tb321fu_bluetooth_start();
    tb321fu_buttons_start();
    tb321fu_sleep_start();
    tb321fu_clocks_start();
    tb321fu_extras_start();
    uint32_t dsp = 0, sound = 0;
    PE_parse_boot_argn("adsp", &dsp, sizeof(dsp));
    PE_parse_boot_argn("audio", &sound, sizeof(sound));
    if (!dsp && !sound) {
        return;
    }
    tb710fu_adsp_probe();
    tb710fu_audio_start();
    native_tb321fu_motion_start();
    native_tb321fu_battery_start();
    thread_t thread = nullptr;
    if (kernel_thread_start(report, nullptr, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    }
}
