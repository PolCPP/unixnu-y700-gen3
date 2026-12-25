// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the Wi-Fi driver of UniXNU-tb710fu takes from its own board package, for the tb321fu.
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>

extern "C" void native_ethernet_start(void);
extern "C" volatile int32_t native_tb710fu_wifi_stats[16];

static const unsigned kCarries = 5, kWaitSeconds = 45;
static IOLock *smmuLock;

// The stream table of the apps SMMU: touch and Wi-Fi both look for a free entry and then write it.
extern "C" bool native_tb321fu_smmu_lock_create(void)
{
    if (!smmuLock) {
        smmuLock = IOLockAlloc();
    }
    return smmuLock != nullptr;
}

extern "C" IOLock *tb710fu_apps_smmu_lock(void)
{
    return smmuLock;
}

// The driver maps the SMMU itself, and the USB console took its bank long before any thread of ours starts.
extern "C" vm_offset_t tb710fu_cdc_smmu_va(void)
{
    return 0;
}

extern "C" int tb710fu_cdc_smmu_settled(void)
{
    return 1;
}

// WindowServer waits for the clock that clocksyncd derives from an Ethernet interface, so one has to come up in any case.
static void standIn(void *, wait_result_t)
{
    for (unsigned i = 0; i < kWaitSeconds * 10 && !native_tb710fu_wifi_stats[15]; ++i) {
        if (native_tb710fu_wifi_stats[1]) {
            break;
        }
        IOSleep(100);
    }
    if (!native_tb710fu_wifi_stats[15]) {
        printf("tb321fu wifi: no interface (stage %d, error %d), the stand-in card starts\n", native_tb710fu_wifi_stats[0],
               native_tb710fu_wifi_stats[1]);
        native_ethernet_start();
    }
    thread_terminate(current_thread());
    __builtin_unreachable();
}

extern "C" bool native_tb321fu_wifi_carries(void)
{
    uint32_t mode = 0;
    if (!PE_parse_boot_argn("wifi", &mode, sizeof(mode)) || mode < kCarries || !smmuLock) {
        return false;
    }
    thread_t thread = nullptr;
    if (kernel_thread_start(standIn, nullptr, &thread) != KERN_SUCCESS) {
        return false;
    }
    thread_deallocate(thread);
    return true;
}
