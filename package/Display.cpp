// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <IOKit/IOService.h>
#include <IOKit/IOCatalogue.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOUserClient.h>
#include <kern/clock.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <kern/debug.h>
#include <kern/task.h>
#include <kern/thread.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include <sys/proc.h>
#include "CpuSpeed.h"
#include "../dualboot/splash.h"

extern kmod_info_t g_kernel_kmod_info;
extern "C" void native_legacy_display_static_init(void) __asm__("__GLOBAL__sub_I_NativeLegacyDisplay.cpp");
extern "C" void native_gop_presenter_static_init(void) __asm__("__GLOBAL__sub_I_NativeGOPPresenter.cpp");
extern "C" void native_aes_static_init(void) __asm__("__GLOBAL__sub_I_NativeAES.cpp");
extern "C" void native_ethernet_static_init(void) __asm__("__GLOBAL__sub_I_Ethernet.cpp");
extern "C" void native_pointer_static_init(void) __asm__("__GLOBAL__sub_I_Pointer.cpp");
extern "C" IOService *native_legacy_display_allocate(void);
extern "C" bool native_software_aes_load(kern_return_t *result);
extern "C" void native_software_aes_start(void);
extern "C" bool native_ethernet_load(kern_return_t *result);
extern "C" void native_ethernet_start(void);
extern "C" bool native_pointer_load(kern_return_t *result);
extern "C" void native_pointer_start(void);
extern "C" void native_tb321fu_touch_start(void);
extern "C" void native_tb321fu_gpu_start(void);
extern "C" void tb710fu_wifi_probe(void);
extern "C" void native_tb321fu_sound_start(void);
extern "C" void native_tb321fu_backlight_start(IOService *display);
extern "C" void native_sound_static_init(void) __asm__("__GLOBAL__sub_I_Tb710fuAudioService.cpp");
extern "C" bool native_tb321fu_wifi_carries(void);
extern "C" bool native_tb321fu_smmu_lock_create(void);
extern "C" kern_return_t OSKextLoadKextWithIdentifier(const char *identifier);
extern "C" volatile uint32_t native_legacy_formats[10];
extern "C" volatile uint64_t native_legacy_half_rows[9];
extern "C" volatile uint32_t native_legacy_direct[16];
extern "C" volatile uint32_t native_legacy_splash;
extern "C" volatile uint32_t native_legacy_pace[10], native_legacy_steady, native_legacy_steps[7];
extern "C" volatile uint32_t native_legacy_early[3], native_legacy_frames_seen;
extern "C" volatile uint64_t native_legacy_frames[128][5];
extern "C" void sched_perfcontrol_update_recommended_cores(uint32_t cores);
extern "C" uint32_t tb321fu_sleep_count(void);           // power/Tb321fuSleep.cpp
extern "C" void tb321fu_beat_picture(void);                     // power/Tb321fuTrace.h
extern "C" uint32_t tb321fu_prime_mode, tb321fu_prime_given, tb321fu_prime_left;            // tb321fu-prime-core.patch
extern "C" struct processor *thread_bind(struct processor *);
extern "C" struct processor *cpu_to_processor(int cpu);
extern "C" uint64_t thread_tid(thread_t);
extern "C" bool native_legacy_direct_quiet(void);
extern "C" bool native_ufs_dpu_off(void);
extern "C" int native_ufs_slots_end(void) __attribute__((weak_import));   // ShengUfs, UfsSlotsSwitch.h
extern "C" uint32_t tb321fu_wdt_ending;

// The watchdog's reset found the display reading the compositor's memory through its own page tables, and the chip came up in its emergency
// mode (run-7p-143520). Before a reset the boot loader's memory is on screen again and the display's bank is as the boot loader left it.
static void displayQuiet(void *, wait_result_t)
{
    while (__atomic_load_n(&tb321fu_wdt_ending, __ATOMIC_ACQUIRE) != 1) {
        IOSleep(200);
    }
    const bool still = native_legacy_direct_quiet();
    const bool off = still && native_ufs_dpu_off();
    // One storage command at a time again, as before the slots, so the reset meets at most one.
    if (native_ufs_slots_end && !native_ufs_slots_end()) printf("tb321fu ufs: the slots did not end before the reset\n");
    printf("tb321fu display: before the reset, boot memory on screen %u, translation off %u\n", still, off);
    __atomic_store_n(&tb321fu_wdt_ending, 2, __ATOMIC_RELEASE);
}
extern "C" volatile uint64_t native_legacy_half_copies[13];
extern "C" volatile uint64_t native_legacy_half_fence[5];
extern "C" volatile uint32_t native_legacy_half_rate;
extern "C" volatile uint64_t native_legacy_swap_timeouts;
extern "C" void native_tb321fu_tasks_cpu(int cpu, uint32_t ticks[3], uint32_t *idle_ms, uint64_t *visits);
extern "C" int native_tb321fu_tasks_copy_thread(void);
extern "C" void native_tb321fu_tasks_swap_thread(int *pid, uint64_t *tid, int *state, uint32_t *hint,
                                                 uint32_t *user, uint32_t *system, int *cpu);
extern "C" void native_tb321fu_tasks_copier(int slot);
extern "C" void native_tb321fu_tasks_copier_report(uint64_t *tid, uint32_t *user, uint32_t *system,
                                                   uint32_t classes[4]);
extern "C" void native_tb321fu_tasks_report(void);
extern "C" int native_tb321fu_tasks_cores(void);
extern "C" void native_tb321fu_tasks_core(int cpu, uint32_t *mpidr, uint32_t *disabled, uint32_t *copier,
                                          uint32_t *swap);
extern "C" volatile uint32_t armcpu_core_timer[8], armcpu_core_sgi[8], armcpu_gic_boot[8];
extern "C" unsigned armcpu_stats_row(unsigned index, char *row, unsigned size);
extern "C" bool armcpu_ipi_spi_read(uint32_t core, uint32_t *state, uint64_t *route);
extern "C" bool armcpu_ipi_route_halves(uint32_t core, uint32_t words[2]);
extern "C" OSObject *native_legacy_surface_create(OSObject *, void *, OSDictionary *);
extern "C" IOReturn native_legacy_surface_allocate(OSObject *);
extern "C" IOMemoryDescriptor *native_legacy_surface_descriptor(OSObject *);
extern "C" uint64_t native_legacy_surface_width(OSObject *);
extern "C" uint64_t native_legacy_surface_height(OSObject *);
extern "C" uint64_t native_legacy_surface_stride(OSObject *);
extern "C" uint32_t native_legacy_surface_format(OSObject *);
extern "C" uint32_t native_legacy_surface_planes(OSObject *);

static const uint32_t kPanelWidthMm = 118;
static const uint32_t kPanelHeightMm = 190;
static const unsigned kClientLines = 8;
static const unsigned kBusyLeaves = 8, kBusyPerLine = 3, kBusyStanding = 3, kBusyCandidates = 8;
static const size_t kLineBytes = 244;
static const unsigned kCores = 8, kIpiSpiBase = 1008, kGicReportMs = 60000, kRouteReportMs = 840000;

static IOService *pendingDisplay;
static IORegistryEntry *unitScaleChosen;
static bool unitScaleAdded, unitRotationAdded;
static uint64_t copyTicks, copyLongest, lastSwap;
static uint32_t copyConversions, copyOthers;

extern "C" {
volatile uint32_t native_legacy_stage;
volatile int native_legacy_meta_status = -1;
volatile uint32_t native_legacy_init_result, native_legacy_start_result, native_legacy_probe_match;
volatile uint32_t native_legacy_parent_match, native_legacy_released, native_legacy_dt_attached;
volatile uint64_t native_legacy_object, native_legacy_nub;
volatile int native_legacy_surface_status = -1;
volatile uint32_t native_legacy_surface_found;
volatile uint64_t native_legacy_video_base, native_legacy_video_bytes;
volatile uint64_t native_legacy_gop_physical, native_legacy_gop_bytes;
volatile uint32_t native_legacy_gop_width, native_legacy_gop_height;
volatile int native_legacy_unit_scale_status = -1;
volatile uint32_t native_legacy_chosen_scale, native_legacy_chosen_rotation;
volatile uint32_t native_legacy_pm_stage, native_legacy_pm_calls, native_legacy_pm_ordinal;
volatile int native_legacy_pm_status = -1;
volatile uint32_t native_legacy_prepare_calls;
volatile uint32_t native_legacy_swap_accepted_count, native_legacy_swap_rejected_count;
volatile uint32_t native_legacy_swap_rejected_reason;
volatile uint32_t native_legacy_swap_stages[3];
volatile uint32_t native_legacy_transfer_calls;
volatile int native_legacy_transfer_status = -1;
volatile uint64_t native_legacy_copy_count, native_legacy_copy_bytes;
volatile uint32_t native_legacy_retirement_calls, native_legacy_registration_calls;
volatile uint32_t native_legacy_frame_count, native_legacy_vsync_events, native_legacy_vsync_hz;
volatile uint32_t native_legacy_gpu_fallbacks;
volatile uint64_t native_legacy_rejected_surface[7];
volatile uint32_t native_legacy_client_calls, native_legacy_client_opens;
volatile int native_legacy_client_pid;
volatile uint32_t native_legacy_guard_slot;
volatile uint64_t native_legacy_guard_caller;
}

static void finishUnitScalePolicy(bool keep)
{
    if (unitScaleChosen && !keep) {
        if (unitScaleAdded) {
            unitScaleChosen->removeProperty("display-scale");
        }
        if (unitRotationAdded) {
            unitScaleChosen->removeProperty("display-rotation");
        }
    }
    OSSafeReleaseNULL(unitScaleChosen);
    unitScaleAdded = false;
    unitRotationAdded = false;
}

static bool publishOrMatchWord(IORegistryEntry *entry, const char *key, uint32_t value, bool &added)
{
    OSObject *previous = entry->getProperty(key);
    if (previous) {
        OSData *data = OSDynamicCast(OSData, previous);
        uint32_t word = 0;
        if (!data || data->getLength() != sizeof(word)) {
            return false;
        }
        memcpy(&word, data->getBytesNoCopy(), sizeof(word));
        return word == value;
    }
    OSData *data = OSData::withBytes(&value, sizeof(value));
    bool result = data && entry->setProperty(key, data);
    OSSafeReleaseNULL(data);
    added = result;
    return result;
}

static bool bootVideo(PE_Video &video)
{
    return !PE_current_console(&video) && video.v_baseAddr && video.v_width && video.v_height && video.v_depth == 32 &&
           !video.v_rotate && video.v_width <= 16384 && video.v_height <= 16384 &&
           video.v_rowBytes >= video.v_width * 4 && video.v_rowBytes <= UINT64_MAX / video.v_height;
}

static uint32_t dotsPerInch(const PE_Video &video)
{
    uint64_t across = (uint64_t)video.v_width * 254 * 2 + kPanelWidthMm * 10;
    uint64_t down = (uint64_t)video.v_height * 254 * 2 + kPanelHeightMm * 10;
    return (uint32_t)((across / (kPanelWidthMm * 20) + down / (kPanelHeightMm * 20) + 1) / 2);
}

static bool busyChild(IOService *service)
{
    bool found = false;
    OSIterator *children = service->getChildIterator(gIOServicePlane);
    if (children) {
        while (OSObject *child = children->getNextObject()) {
            IOService *candidate = OSDynamicCast(IOService, child);
            if (candidate && candidate->getBusyState()) {
                found = true;
                break;
            }
        }
        children->release();
    }
    return found;
}

static uint64_t busyLeaves(IOService **first)
{
    IORegistryIterator *iterator = IORegistryIterator::iterateOver(gIOServicePlane, kIORegistryIterateRecursively);
    if (!iterator) {
        printf("tb321fu display: busy services not listed\n");
        return 0;
    }
    char line[400];
    int at = 0;
    unsigned shown = 0;
    uint64_t set = 0;
    while (shown < kBusyLeaves) {
        OSObject *object = iterator->getNextObject();
        if (!object) {
            break;
        }
        IOService *service = OSDynamicCast(IOService, object);
        if (!service || !service->getBusyState() || busyChild(service)) {
            continue;
        }
        if (!shown) {
            service->retain();
            *first = service;
        }
        set = set * 31 + service->getRegistryEntryID();
        at += snprintf(line + at, sizeof(line) - at, "%s%.28s (%.28s) %u", at ? ", " : "", service->getName(),
                       service->getMetaClass()->getClassName(), (unsigned)service->getBusyState());
        if (++shown % kBusyPerLine == 0) {
            printf("tb321fu display: busy %s\n", line);
            at = 0;
        }
    }
    iterator->release();
    if (at) {
        printf("tb321fu display: busy %s\n", line);
    }
    return set;
}

static void busyCandidates(IOService *service)
{
    char line[kLineBytes + 2], entry[160];
    size_t at = (size_t)snprintf(line, sizeof(line), "tb321fu display: busy %.28s (%.28s) state %x, candidates",
                                 service->getName(), service->getMetaClass()->getClassName(),
                                 (unsigned)service->getState());
    bool first = true;
    unsigned shown = 0;
    SInt32 generation = 0;
    OSOrderedSet *drivers = gIOCatalogue->findDrivers(service, &generation);
    for (unsigned i = 0; drivers && shown < kBusyCandidates; i++) {
        OSDictionary *personality = OSDynamicCast(OSDictionary, drivers->getObject(i));
        if (!personality) {
            break;
        }
        if (!service->passiveMatch(personality)) {
            continue;
        }
        OSString *driver = OSDynamicCast(OSString, personality->getObject(gIOClassKey));
        OSString *bundle = OSDynamicCast(OSString, personality->getObject(gIOModuleIdentifierKey));
        OSNumber *score = OSDynamicCast(OSNumber, personality->getObject(gIOProbeScoreKey));
        size_t length = (size_t)snprintf(entry, sizeof(entry), "%.48s (%.64s) %d",
                                         driver ? driver->getCStringNoCopy() : "?",
                                         bundle ? bundle->getCStringNoCopy() : "?",
                                         score ? (int)score->unsigned32BitValue() : 0);
        if (at + 2 + length + 1 > kLineBytes) {
            printf("%s\n", line);
            at = (size_t)snprintf(line, sizeof(line), "tb321fu display: candidates+");
            first = true;
        }
        at += (size_t)snprintf(line + at, sizeof(line) - at, "%s%s", first ? " " : ", ", entry);
        first = false;
        shown++;
    }
    if (drivers) {
        drivers->release();
    }
    printf("%s%s\n", line, shown ? "" : " none");
}

static uint32_t milliseconds(uint64_t abstime)
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(abstime, &ns);
    return (uint32_t)(ns / 1000000);
}

// The driver takes the time of its copies from the counter itself (NativeLegacyDisplay.cpp halfClock), which is not mach_absolute_time's
// unit once the timebase is scaled (tb-clock=1).
static uint32_t counterMilliseconds(uint64_t ticks)
{
    uint64_t hz = 0;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    return hz ? (uint32_t)(ticks / (hz / 1000)) : 0;
}

static void speedReport(void);
static void loadReport(void)
{
    uint32_t ticks[3] = {}, idle = 0;
    uint64_t visits = 0;
    native_tb321fu_tasks_cpu(0, ticks, &idle, &visits);
    const uint32_t now = milliseconds(mach_absolute_time());
    printf("tb321fu display: cpu %u idle %u user %u system %u, idle thread %u ms visits %llu, now %u ms, "
           "last swap %u ms, copy %u ms longest %u ms\n", 0U, ticks[0], ticks[1], ticks[2], idle,
           (unsigned long long)visits, now, milliseconds(lastSwap), counterMilliseconds(copyTicks), counterMilliseconds(copyLongest));
    const unsigned cores = (unsigned)native_tb321fu_tasks_cores();
    for (unsigned cpu = 0; cpu < cores && cpu < kCores; cpu++) {
        uint32_t coreTicks[3] = {}, coreIdle = 0, mpidr = 0, disabled = 0, copies = 0, swaps = 0;
        uint64_t coreVisits = 0;
        native_tb321fu_tasks_cpu((int)cpu, coreTicks, &coreIdle, &coreVisits);
        native_tb321fu_tasks_core((int)cpu, &mpidr, &disabled, &copies, &swaps);
        printf("tb321fu display: core %u mpidr %x, idle %u user %u system %u, idle thread %u ms visits %llu, timer %u "
               "ipi %u sigp disabled %u, copier %u swap %u\n", cpu, mpidr, coreTicks[0], coreTicks[1], coreTicks[2],
               coreIdle, (unsigned long long)coreVisits, armcpu_core_timer[cpu], armcpu_core_sgi[cpu], disabled, copies,
               swaps);
    }
    char row[231];
    for (unsigned index = 0; index <= kCores && armcpu_stats_row(index, row, sizeof(row)); index++) {        // the cores' own rows only with diag=1
        printf("tb321fu display: armcpu %s\n", row);
    }
    static bool gicShown;
    if (!gicShown && now >= kGicReportMs) {
        gicShown = true;
        const uint32_t typer = armcpu_gic_boot[3];
        printf("tb321fu display: gic typer %08x, %u lines\n", typer, ((typer & 31) + 1) * 32);
        for (uint32_t core = 0; core < kCores; core++) {
            uint32_t ipiState = 0;
            uint64_t route = 0;
            if (armcpu_ipi_spi_read(core, &ipiState, &route)) {
                printf("tb321fu display: ipi spi %u, set %u group %u edge %u enabled %u, route %llx\n",
                       kIpiSpiBase + core, ipiState & 1, (ipiState >> 1) & 1, (ipiState >> 2) & 1, (ipiState >> 3) & 1,
                       (unsigned long long)route);
            }
        }
    }
    static bool routesShown;
    if (!routesShown && now >= kRouteReportMs) {
        routesShown = true;
        for (uint32_t core = 0; core < kCores; core++) {
            uint32_t words[2] = {};
            if (armcpu_ipi_route_halves(core, words)) {
                printf("tb321fu display: ipi route %u, words %08x %08x\n", core, words[0], words[1]);
            }
        }
    }
    int pid = 0, state = 0, swapCpu = -1;
    uint64_t tid = 0;
    uint32_t hint = 0, user = 0, system = 0;
    native_tb321fu_tasks_swap_thread(&pid, &tid, &state, &hint, &user, &system, &swapCpu);
    printf("tb321fu display: swap thread pid %d tid %llu, state %d hint %u, user %u system %u ms, conversions %u "
           "other %u, cpu %d\n", pid, (unsigned long long)tid, state, hint, user, system, copyConversions, copyOthers,
           swapCpu);
    uint64_t half[9];
    for (unsigned i = 0; i < 9; i++) {
        half[i] = native_legacy_half_rows[i];
    }
    printf("tb321fu display: half rows converted %llu skipped %llu, frames %llu full %llu, hash %u ms map %u ms, "
           "last %u to %u\n", (unsigned long long)half[0], (unsigned long long)half[1], (unsigned long long)half[4],
           (unsigned long long)half[2], counterMilliseconds(half[3]), counterMilliseconds(half[5]), (uint32_t)(half[6] >> 32),
           (uint32_t)half[6]);
    uint64_t held[13];
    for (unsigned i = 0; i < 13; i++) {
        held[i] = native_legacy_half_copies[i];
    }
    printf("tb321fu display: held copies %llu of %llu, failed %llu dropped %llu noloop %llu cancelled %llu "
           "timeouts %llu, rate %u\n", (unsigned long long)held[1], (unsigned long long)held[0],
           (unsigned long long)held[2], (unsigned long long)held[3], (unsigned long long)held[12],
           (unsigned long long)held[4], (unsigned long long)native_legacy_swap_timeouts, native_legacy_half_rate);
    printf("tb321fu display: held waited %u ms longest %u ms, back %u ms longest %u ms, refused %llu ungated %llu\n",
           milliseconds(held[5]), milliseconds(held[6]), milliseconds(held[7]), milliseconds(held[8]),
           (unsigned long long)held[9], (unsigned long long)held[10]);
    printf("tb321fu display: held fence checked %llu waited %llu, %llu ms longest %llu us, given up %llu\n",
           (unsigned long long)native_legacy_half_fence[0], (unsigned long long)native_legacy_half_fence[1],
           (unsigned long long)native_legacy_half_fence[2] / 1000, (unsigned long long)native_legacy_half_fence[3],
           (unsigned long long)native_legacy_half_fence[4]);
    uint64_t copier = 0;
    uint32_t copierUser = 0, copierSystem = 0, classes[4] = {};
    native_tb321fu_tasks_copier_report(&copier, &copierUser, &copierSystem, classes);
    printf("tb321fu display: copy parts, flush %u ms release %u ms, copier tid %llu user %u system %u ms, at the slots "
           "running %u set %u port %u other %u, at hand overs %u\n", counterMilliseconds(half[7]), counterMilliseconds(half[8]),
           (unsigned long long)copier, copierUser, copierSystem, classes[0], classes[1], classes[2], classes[3],
           (uint32_t)held[11]);
    const volatile uint32_t *direct = native_legacy_direct;
    if (direct[0] || direct[2] || direct[7]) {
        printf("tb321fu display: direct flips %u, surfaces %u let go %u map failures %u copied %u back to boot %u, latch longest %u us "
               "mean %u us late %u, gpu waits %u mean %u us longest %u us over 8 ms %u over 250 ms %u, panel ticks %u of %u ns\n", direct[0], direct[1],
               direct[6], direct[2], direct[7], direct[8], direct[4], direct[0] ? direct[5] / direct[0] : 0, direct[3], direct[9],
               direct[9] ? direct[10] / direct[9] : 0, direct[11], direct[13], direct[12], direct[14], direct[15]);
        const volatile uint32_t *pace = native_legacy_pace;
        printf("tb321fu display: motion up to 9.5 ms %u, 18 ms %u, 26.5 ms %u, 35 ms %u, 52 ms %u, 100 ms %u, compositor %u us "
               "gpu %u us latch %u us, early %u\n", pace[0], pace[1], pace[2], pace[3], pace[4], pace[5], pace[6], pace[7],
               pace[8], pace[9]);
        const volatile uint32_t *steps = native_legacy_steps;
        printf("tb321fu display: steady %u, half rate %u falls %u held %u, refreshes one %u two %u more %u, uneven %u\n", native_legacy_steady,
               steps[2], steps[1], steps[0], steps[3], steps[4], steps[5], steps[6]);
        printf("tb321fu display: early %u, retired early %u, back to the surface just left %u\n", native_legacy_early[0],
               native_legacy_early[1], native_legacy_early[2]);
    }
    speedReport();
    native_tb321fu_tasks_report();
}

// The speed and heat of the cores (CpuSpeed.h), read and reported.
extern "C" {
volatile uint32_t tb321fu_tune[8];      // set by the computer: [0] unused, [1] keep work off cores 0 and 1, [2] retire frames early, [3] list the last frames,
                                        // [4] busy threads go to the fastest core (1), the user interface wakes there too (2),
                                        // [5] fingers read every 8 ms as before, [6] the display's beat (native_legacy_steady)
}
[[clang::require_constant_initialization]] static struct {
    CpuSpeed::Domain domain[CpuSpeed::kDomains];
    volatile uint32_t *regs[CpuSpeed::kDomains], *sensor[3], *l3;
    unsigned sensors, hottest, peak;
    bool started;
} speed = {};

static volatile uint32_t *speedMap(uint64_t at, uint64_t bytes)
{
    IODeviceMemory *memory = IODeviceMemory::withRange(at, bytes);
    IOMemoryMap *map = memory ? memory->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    OSSafeReleaseNULL(memory);
    return map ? reinterpret_cast<volatile uint32_t *>(map->getVirtualAddress()) : nullptr;   // the maps stay for good
}

static uint32_t speedLoad(volatile uint32_t *base, uint32_t offset)
{
    uint32_t value;
    __asm__ volatile("ldr %w0, [%1]\n\tdsb ld" : "=r"(value) : "r"(base + offset / 4) : "memory");
    return value;
}

// The compositor's thread hands every frame over here. All cores counted alike, so it changed cores in three of four frames and met cold caches
// each time (run-7p-214747: 6.5 ms of work for a frame, and no less on the fastest core). With tb321fu-prime=3 it stays on core 7; others may use
// that core while it rests and give way to it (it runs at priority 79).
static uint32_t primeShown;
static uint64_t compositorBound;                   // the thread that lives on core 7
extern "C" void native_legacy_compositor_here(void)
{
    tb321fu_beat_picture();
    const bool wanted = tb321fu_tune[4] == 3;
    if (__probable(!wanted && !compositorBound)) {
        return;
    }
    const uint64_t me = thread_tid(current_thread());
    if (wanted && me != compositorBound) {
        thread_bind(cpu_to_processor(7));
        compositorBound = me;
    } else if (!wanted && me == compositorBound) {
        thread_bind(nullptr);
        compositorBound = 0;
    }
}

// The computer's settings, taken over outside any lock.
static void takeSettings(void)
{
    static uint32_t cores = 0;
    native_legacy_early[0] = tb321fu_tune[2];
    native_legacy_steady = tb321fu_tune[6];
    if (tb321fu_tune[1] != cores) {
        cores = tb321fu_tune[1];
        sched_perfcontrol_update_recommended_cores(cores ? 0xfc : 0xffffffff);
        printf("tb321fu cpu: work on %s\n", cores ? "cores 2 to 7" : "all cores");
    }
    // While the system falls asleep core 0 is the last one that runs, so the scheduler lets it take work again (its "last resort"), and nothing takes that back
    // after the wake. Ask again, a few times: the other cores come back one after the other. The same request twice changes nothing.
    static uint32_t slept = 0, again = 0;
    if (const uint32_t now = tb321fu_sleep_count(); now != slept) {
        slept = now;
        again = 50;
    }
    if (again && --again % 10 == 0 && cores) {
        sched_perfcontrol_update_recommended_cores(0xfc);
    }
    const uint32_t prime = tb321fu_tune[4];
    if (prime != primeShown) {
        primeShown = prime;
        tb321fu_prime_mode = prime == 3 ? 1 : prime;       // with 3 the compositor lives there; nobody else is sent there on waking
        printf("tb321fu cpu: fastest core %u, given %u threads, left alone %u times\n", prime, tb321fu_prime_given, tb321fu_prime_left);
    }
    if (tb321fu_tune[3]) {
        tb321fu_tune[3] = 0;
        const uint32_t count = native_legacy_frames_seen;
        for (uint32_t n = count > 120 ? count - 120 : 0; n < count; ++n) {
            const volatile uint64_t *f = native_legacy_frames[n & 127];
            printf("tb321fu frame: %u %llu %llu %llu %llu %llu %llu %llu\n", n, f[0], f[1], f[2], f[3], f[4] >> 16, f[4] >> 8 & 255, f[4] & 255);
        }
    }
}

// Work goes to every core alike, but the compositor needs 13 to 19 ms for a frame on cores 0 and 1 (Cortex-A520) and 7 to 9 on the others, so with
// tb321fu-fast-cores=1 the scheduler leaves those two to interrupts and bound threads. Only once all cores run: with core 0 alone the
// scheduler would keep it as its last resort for good.
extern "C" void tb321fu_gpu_tick(unsigned hottest);      // gpu/Gpu.cpp
static void speedThread(void *, wait_result_t)
{
    uint32_t before[CpuSpeed::kCpus][3] = {};
    for (unsigned turn = 0;; ++turn) {
        IOSleep(100);
        if (turn >= 200 && !__atomic_load_n(&tb321fu_wdt_ending, __ATOMIC_ACQUIRE)) {
            takeSettings();
        }
        unsigned known = 0;
        int hottest = 0, gpu = 0;
        for (unsigned bank = 0; bank < 3; ++bank) {
            static const unsigned count[3] = {15, 16, 13};
            for (unsigned n = 0; n < count[bank] && speed.sensor[bank]; ++n) {
                int now = 0;
                if (CpuSpeed::temperature(speedLoad(speed.sensor[bank], 0xa0 + 4 * n), &now)) {
                    ++known;
                    hottest = now > hottest ? now : hottest;
                    gpu = bank == 2 && n >= 1 && n <= 8 && now > gpu ? now : gpu;   // gpuss-0 to 7
                }
            }
        }
        tb321fu_gpu_tick((unsigned)gpu);
        speed.sensors = known;
        speed.hottest = (unsigned)hottest;
        speed.peak = speed.hottest > speed.peak ? speed.hottest : speed.peak;
        unsigned busy[CpuSpeed::kDomains] = {};
        for (unsigned cpu = 0; cpu < CpuSpeed::kCpus; ++cpu) {
            uint32_t now[3] = {}, idle = 0;
            uint64_t visits = 0;
            native_tb321fu_tasks_cpu((int)cpu, now, &idle, &visits);
            const uint32_t rest = now[0] - before[cpu][0], work = now[1] - before[cpu][1] + now[2] - before[cpu][2];
            const unsigned share = work + rest && turn ? (unsigned)(work * 100ull / (work + rest)) : 0;
            memcpy(before[cpu], now, sizeof(now));
            unsigned &most = busy[CpuSpeed::kDomainOf[cpu]];
            most = share > most ? share : most;
        }
        for (unsigned id = 0; id < CpuSpeed::kDomains; ++id) {
            speed.domain[id].busy = busy[id];
        }
    }
}

static void speedReport(void)
{
    if (!speed.started) {
        return;
    }
    printf("tb321fu cpu: fast cores %u, %u sensors, hottest %u.%u C, peak %u.%u C, l3 %08x %08x %08x\n", tb321fu_tune[1], speed.sensors,
           speed.hottest / 10, speed.hottest % 10, speed.peak / 10, speed.peak % 10,
           speed.l3 ? speedLoad(speed.l3, 0x20) : 0, speed.l3 ? speedLoad(speed.l3, 0x90) : 0, speed.l3 ? speedLoad(speed.l3, 0x320) : 0);
    for (unsigned id = 0; id < CpuSpeed::kDomains; ++id) {
        const CpuSpeed::Domain &d = speed.domain[id];
        printf("tb321fu cpu: domain %u %s, %u rows %u to %u MHz boost %u, first row %u asked %u MHz runs %u MHz, busy %u\n", id, d.why,
               d.rows, d.rows ? d.khz[0] / 1000 : 0, d.rows ? d.khz[d.rows - 1] / 1000 : 0, d.boostKhz / 1000, d.first,
               d.rows ? d.khz[d.current] / 1000 : 0,
               speed.regs[id] ? (speedLoad(speed.regs[id], 0x20) & 0xff) * CpuSpeed::kStepKhz / 1000 : 0, d.busy);
    }
}

static void startSpeed(void)
{
    for (unsigned id = 0; id < CpuSpeed::kDomains; ++id) {
        volatile uint32_t *regs = speed.regs[id] = speedMap(0x17d91000ull + id * 0x1000, 0x1000);
        if (regs) {
            CpuSpeed::scan(speed.domain[id], [regs](uint32_t offset) { return speedLoad(regs, offset); });
        }
    }
    for (unsigned bank = 0; bank < 3; ++bank) {
        speed.sensor[bank] = speedMap(0x0c228000ull + bank * 0x1000, 0x1000);
    }
    speed.l3 = speedMap(0x17d90000ull, 0x1000);
    // The cache all cores share has the same factory table and one request, at 0x90; the boot loader leaves it at 1555 MHz.
    unsigned cache = 0;
    if (speed.l3 && PE_parse_boot_argn("tb321fu-fast-cache", &cache, sizeof(cache)) && cache == 1 && (speedLoad(speed.l3, 0) & 1)) {
        unsigned best = 0, rows = 0;
        uint32_t bestKhz = 0, before = 0;
        for (; rows < CpuSpeed::kRows; ++rows) {
            const uint32_t raw = speedLoad(speed.l3, 0x100 + rows * 4);
            const uint32_t khz = (raw >> 30) ? (raw & 0xff) * CpuSpeed::kStepKhz : 300000;
            if (khz <= before || khz > 2600000) {
                break;
            }
            before = bestKhz = khz;
            best = rows;
        }
        const uint32_t first = speedLoad(speed.l3, 0x90);
        if (rows > 2 && best > first) {
            speed.l3[0x90 / 4] = best;
            __asm__ volatile("dsb sy" ::: "memory");
        }
        printf("tb321fu cpu: shared cache %u rows, row %u to %u, %u MHz\n", rows, first, speedLoad(speed.l3, 0x90), bestKhz / 1000);
    }
    unsigned cores = 0, early = 0, prime = 3;   // 3: a dragged window at 120 pictures a second instead of 60 (cost.py, 2026-12-28)
    PE_parse_boot_argn("tb321fu-prime", &prime, sizeof(prime));
    tb321fu_tune[4] = prime <= 3 ? prime : 3;
    PE_parse_boot_argn("tb321fu-fast-cores", &cores, sizeof(cores));
    PE_parse_boot_argn("dpu-early", &early, sizeof(early));
    tb321fu_tune[1] = cores == 1;
    tb321fu_tune[2] = early == 1;
    thread_t thread = nullptr;
    speed.started = true;
    if (kernel_thread_start(speedThread, nullptr, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    }
    speedReport();
}

// The start screen that the menu drew (dualboot/splash.h): its bar fills by the clock until the compositor's first frame is on screen, and the text
// behind it, which the display shows again before a reset, goes black then. With no frame after three minutes the text comes on screen.
static volatile uint32_t *splashPipes;             // from 0xae05000
static void splashThread(void *, wait_result_t)
{
    volatile uint32_t *picture = speedMap(SPLASH_BASE, uint64_t(SPLASH_WIDTH) * SPLASH_HEIGHT * 4);
    uint64_t begun = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &begun);
    const uint32_t length = SPLASH_BAR_END - SPLASH_BAR_TOP;
    uint32_t drawn = length * SPLASH_MENU_PART / 100;
    for (uint32_t ms = 0;;) {
        const uint32_t at = splashPipes[0x14 / 4];
        if (at != SPLASH_BASE) {
            printf("tb321fu display: start screen left after %u ms, pipes at %08x\n", ms, at);
            if (at != SPLASH_TEXT_BASE) {
                volatile uint32_t *text = speedMap(SPLASH_TEXT_BASE, uint64_t(SPLASH_WIDTH) * SPLASH_HEIGHT * 4);
                for (uint32_t i = 0; text && i < SPLASH_WIDTH * SPLASH_HEIGHT; ++i) {
                    text[i] = 0;
                }
            }
            return;
        }
        // Desktop after about 11 s: 90 per cent by then, and the rest ever slower.
        const uint32_t most = SPLASH_MENU_PART * 10, part = ms < 11000 ? most + (900 - most) * ms / 11000 : 1000 - 100 * 10000 / (ms - 1000);
        for (const uint32_t wanted = length * part / 1000; picture && drawn < wanted; ++drawn) {
            for (uint32_t x = 0; x < SPLASH_BAR_W; ++x) {
                picture[(SPLASH_BAR_TOP + drawn) * SPLASH_WIDTH + SPLASH_BAR_X + x] = SPLASH_FILL;
            }
        }
        if (ms > 180000) {
            printf("tb321fu display: no frame, the text comes on screen\n");
            splashPipes[0x14 / 4] = SPLASH_TEXT_BASE;
            splashPipes[0x2014 / 4] = SPLASH_TEXT_BASE;
            __asm__ volatile("dsb sy" ::: "memory");
            splashPipes[(SPLASH_FLUSH - 0xae05000) / 4] = 3;
            return;
        }
        IOSleep(40);
        uint64_t now = 0;
        absolutetime_to_nanoseconds(mach_absolute_time(), &now);
        ms = uint32_t((now - begun) / 1000000);
    }
}

static void startSplash(void)
{
    thread_t thread = nullptr;
    splashPipes = speedMap(0xae05000, 0x12000);
    if (!splashPipes || splashPipes[0x14 / 4] != SPLASH_BASE || splashPipes[0x2014 / 4] != SPLASH_BASE) {
        return;
    }
    native_legacy_splash = SPLASH_BASE;
    if (kernel_thread_start(splashThread, nullptr, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    }
}

static uint32_t refused[16];                       // the last refused frame: both rectangles, options, size, and its surface

static void swapReport(void *, wait_result_t)
{
    uint64_t busySet = 0;
    unsigned standing = 0;
    bool candidatesShown = false;
    for (;;) {
        IOSleep(10000);
        const volatile uint32_t *formats = native_legacy_formats;
        printf("tb321fu display: swaps %u accepted %u rejected, bgra %u compressed %u half %u refused %u (%08x), "
               "cpu %u/%u, copies %llu, retired %u, clients %u\n",
               native_legacy_swap_accepted_count, native_legacy_swap_rejected_count, formats[0], formats[1], formats[2],
               formats[3], formats[4], formats[8], formats[9], native_legacy_copy_count,
               native_legacy_retirement_calls, native_legacy_client_opens);
        IOService *root = IOService::getServiceRoot();
        UInt32 busy = root ? root->getBusyState() : 0;
        static uint32_t refusedShown;
        if (native_legacy_swap_rejected_count != refusedShown) {
            refusedShown = native_legacy_swap_rejected_count;
            const uint32_t *f = refused;
            printf("tb321fu display: refused %u, reason %u, from %u %u %u %u to %u %u %u %u, options %x %x %x, size %u %u, surface %u by %u %08x\n", refusedShown, native_legacy_swap_rejected_reason, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9],
                   f[10], f[11], f[12], f[13], f[14], f[15]);
        }
        if (!root) {
            printf("tb321fu display: IOKit busy ?\n");
        } else {
            printf("tb321fu display: IOKit busy %u\n", (unsigned)busy);
        }
        loadReport();
        if (busy) {
            IOService *first = nullptr;
            uint64_t set = busyLeaves(&first);
            standing = set == busySet ? standing + 1 : 1;
            busySet = set;
            if (first && !candidatesShown && standing == kBusyStanding) {
                candidatesShown = true;
                busyCandidates(first);
            }
            if (first) {
                first->release();
            }
        } else {
            standing = 0;
        }
    }
}

static void startSwapReport(void)
{
    thread_t quiet = nullptr;
    unsigned scanout = 0;
    PE_parse_boot_argn("dpu-scanout", &scanout, sizeof(scanout));
    if (scanout == 2 && kernel_thread_start(displayQuiet, nullptr, &quiet) == KERN_SUCCESS) {
        thread_deallocate(quiet);
    }
    startSpeed();
    thread_t thread = nullptr;
    if (kernel_thread_start(swapReport, nullptr, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    } else {
        printf("tb321fu display: swap report thread refused\n");
    }
}

extern "C" {

__attribute__((noinline)) void native_legacy_display_checkpoint(void)
{
    if (native_legacy_stage == 10) {
        return;
    }
    printf("tb321fu display: not published, stage %u meta %d init %u surface %d/%u probe %u start %u dt %u scale %d\n",
           native_legacy_stage, native_legacy_meta_status, native_legacy_init_result, native_legacy_surface_status,
           native_legacy_surface_found, native_legacy_probe_match, native_legacy_start_result,
           native_legacy_dt_attached, native_legacy_unit_scale_status);
}

bool native_legacy_prepare_scanout(void)
{
    __atomic_fetch_add(&native_legacy_prepare_calls, 1, __ATOMIC_RELAXED);
    return true;
}

void native_legacy_pm_observed(unsigned stage, IOReturn status, unsigned long ordinal)
{
    native_legacy_pm_stage = stage;
    native_legacy_pm_status = status;
    native_legacy_pm_ordinal = (uint32_t)ordinal;
    __atomic_fetch_add(&native_legacy_pm_calls, 1, __ATOMIC_RELAXED);
}

void native_legacy_surface_rejected(uint64_t width, uint64_t height, uint32_t format, uint32_t planes, uint64_t stride,
                                    uint64_t allocation, uint64_t bytes)
{
    native_legacy_rejected_surface[0] = width;
    native_legacy_rejected_surface[1] = height;
    native_legacy_rejected_surface[2] = format;
    native_legacy_rejected_surface[3] = planes;
    native_legacy_rejected_surface[4] = stride;
    native_legacy_rejected_surface[5] = allocation;
    native_legacy_rejected_surface[6] = bytes;
}

void native_legacy_frame_observed(unsigned kind, uint64_t count, uint64_t minx, uint64_t miny, uint64_t maxx,
                                  uint64_t maxy)
{
    __atomic_fetch_add(&native_legacy_frame_count, 1, __ATOMIC_RELAXED);
}

void native_legacy_frame_colors_observed(const uint32_t *colors, const uint64_t *counts, uint64_t other)
{
}

void native_legacy_swap_stage(unsigned stage)
{
    if (stage < 3) {
        __atomic_fetch_add(&native_legacy_swap_stages[stage], 1, __ATOMIC_RELAXED);
    }
}

void native_legacy_vsync_observed(unsigned event, unsigned hz)
{
    __atomic_fetch_add(&native_legacy_vsync_events, 1, __ATOMIC_RELAXED);
    native_legacy_vsync_hz = hz;
    (void)event;                                                // 1, a tick, never comes on macOS: power/PanelBeat.h
}

extern const unsigned native_legacy_request_layout[6];
void native_legacy_swap_validation_observed(bool accepted, unsigned reason, const void *request, const void *surface)
{
    if (accepted) {
        native_legacy_swap_stage(0);
        __atomic_fetch_add(&native_legacy_swap_accepted_count, 1, __ATOMIC_RELAXED);
        lastSwap = mach_absolute_time();
        native_tb321fu_tasks_copy_thread();
    } else {
        __atomic_fetch_add(&native_legacy_swap_rejected_count, 1, __ATOMIC_RELAXED);
        native_legacy_swap_rejected_reason = reason;
        if (request && surface) {
            const unsigned char *bytes = static_cast<const unsigned char *>(request);
            const unsigned sizes[4] = {16, 16, 12, 8};
            const unsigned from[4] = {0, 1, 3, 4};
            uint32_t *to = refused;
            for (unsigned i = 0; i < 4; ++i) {
                memcpy(to, bytes + native_legacy_request_layout[from[i]], sizes[i]);
                to += sizes[i] / 4;
            }
            OSObject *held = static_cast<OSObject *>(const_cast<void *>(surface));
            refused[13] = (uint32_t)native_legacy_surface_width(held);
            refused[14] = (uint32_t)native_legacy_surface_height(held);
            refused[15] = native_legacy_surface_format(held);
        }
    }
}

void native_legacy_copy_timing_observed(uint64_t ticks, uint64_t bytes)
{
    __atomic_fetch_add(&native_legacy_copy_count, 1, __ATOMIC_RELAXED);
    native_legacy_copy_bytes = bytes;
    __atomic_fetch_add(&copyTicks, ticks, __ATOMIC_RELAXED);
    if (ticks > copyLongest) {
        copyLongest = ticks;
    }
    if (native_tb321fu_tasks_copy_thread()) {
        __atomic_fetch_add(&copyConversions, 1, __ATOMIC_RELAXED);
    } else {
        __atomic_fetch_add(&copyOthers, 1, __ATOMIC_RELAXED);
    }
}

void native_legacy_held_observed(unsigned event, int status)
{
    if (event == 0) {
        printf("tb321fu display: copier start %d, rate %u\n", status, native_legacy_half_rate);
    } else if (event == 1 || event == 2) {
        native_tb321fu_tasks_copier(event == 1);
    } else if (event == 3) {
        printf("tb321fu display: copier hand back with no work loop, copy %llu\n",
               (unsigned long long)(unsigned)status);
    }
}

void native_legacy_transfer_observed(IOReturn status, const void *request, uint64_t bytes)
{
    __atomic_fetch_add(&native_legacy_transfer_calls, 1, __ATOMIC_RELAXED);
    if (status == kIOReturnSuccess) {
        native_legacy_swap_stage(2);
    }
    native_legacy_transfer_status = status;
}

bool native_legacy_gpu_offer(void *display, IOMemoryDescriptor *memory, uint64_t stride, uint32_t width,
                             uint32_t height, uint32_t format)
{
    return false;
}

void native_legacy_gpu_fallback_observed(int status)
{
    __atomic_fetch_add(&native_legacy_gpu_fallbacks, 1, __ATOMIC_RELAXED);
}

void native_legacy_retirement_observed(IOService *display)
{
    __atomic_fetch_add(&native_legacy_retirement_calls, 1, __ATOMIC_RELAXED);
}

void native_legacy_registration_observed(IOService *display)
{
    const uint32_t call = __atomic_add_fetch(&native_legacy_registration_calls, 1, __ATOMIC_RELAXED);
    printf("tb321fu display: NativeLegacyDisplay registered, call %u\n", call);
}

void native_legacy_client_enter(task_t task, uint32_t type)
{
    __atomic_fetch_add(&native_legacy_client_calls, 1, __ATOMIC_RELAXED);
    native_legacy_client_pid = task ? proc_pid((proc_t)get_bsdtask_info(task)) : 0;
}

void native_legacy_client_observed(IOReturn status, IOUserClient *client)
{
    if (client && status == kIOReturnSuccess) {
        __atomic_fetch_add(&native_legacy_client_opens, 1, __ATOMIC_RELAXED);
    }
    if (native_legacy_client_calls <= kClientLines) {
        printf("tb321fu display: user client %.64s for pid %d, status %#x\n",
               client ? client->getMetaClass()->getClassName() : "none", native_legacy_client_pid, status);
    }
}

__attribute__((noinline)) bool native_legacy_gop_mapping_observed(IOService *object, IOMemoryMap *mapping,
                                                                  uint32_t width, uint32_t height)
{
    if ((uintptr_t)object != native_legacy_object) {
        panic("NativeLegacyDisplay: wrong mapping owner");
    }
    native_legacy_gop_physical = mapping->getPhysicalAddress();
    native_legacy_gop_bytes = mapping->getLength();
    native_legacy_gop_width = width;
    native_legacy_gop_height = height;
    unsigned enabled = 0;
    PE_parse_boot_argn("offline-legacy-unit-scale", &enabled, sizeof(enabled));
    if (!enabled) {
        return true;
    }
    native_legacy_unit_scale_status = 1;
    unsigned phase = 0;
    PE_parse_boot_argn("offline-legacy-phase", &phase, sizeof(phase));
    PE_Video video = {};
    if (enabled > 3 || phase != 4 || unitScaleChosen || PE_current_console(&video) || video.v_width != width ||
        video.v_height != height || video.v_rotate || mapping->getPhysicalAddress() != video.v_baseAddr) {
        return false;
    }
    unitScaleChosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
    if (!unitScaleChosen || !publishOrMatchWord(unitScaleChosen, "display-scale", enabled, unitScaleAdded) ||
        !publishOrMatchWord(unitScaleChosen, "display-rotation", video.v_rotate, unitRotationAdded)) {
        finishUnitScalePolicy(false);
        return false;
    }
    OSData *scale = OSDynamicCast(OSData, unitScaleChosen->getProperty("display-scale"));
    OSData *rotation = OSDynamicCast(OSData, unitScaleChosen->getProperty("display-rotation"));
    uint32_t actualScale = 0, actualRotation = 0;
    if (!scale || !rotation || scale->getLength() != 4 || rotation->getLength() != 4) {
        finishUnitScalePolicy(false);
        return false;
    }
    memcpy(&actualScale, scale->getBytesNoCopy(), 4);
    memcpy(&actualRotation, rotation->getBytesNoCopy(), 4);
    native_legacy_chosen_scale = actualScale;
    native_legacy_chosen_rotation = actualRotation;
    native_legacy_unit_scale_status = actualScale == enabled && actualRotation == video.v_rotate ? 0 : 2;
    printf("tb321fu display: GOP mapping %#llx+%#llx %ux%u, display-scale %u rotation %u, status %d\n",
           native_legacy_gop_physical, native_legacy_gop_bytes, width, height, actualScale, actualRotation,
           native_legacy_unit_scale_status);
    if (native_legacy_unit_scale_status) {
        finishUnitScalePolicy(false);
        return false;
    }
    return true;
}

__attribute__((noreturn, noinline)) void native_legacy_backend_guard(unsigned slot, void *object, void *caller)
{
    native_legacy_guard_slot = slot;
    native_legacy_guard_caller = (uintptr_t)caller;
    panic("NativeLegacyDisplay: leaf=%u caller=%llx stage=%u PM=%u swaps=%u/%u copy=%08x retire=%u", slot,
          (uint64_t)(uintptr_t)caller, native_legacy_stage, native_legacy_pm_stage, native_legacy_swap_accepted_count,
          native_legacy_swap_rejected_count, (unsigned)native_legacy_transfer_status, native_legacy_retirement_calls);
}

OSObject *native_legacy_default_surface_create(OSObject *root, uint32_t width, uint32_t height)
{
    if (!root || !width || !height || width > 16384 || height > 16384) {
        return nullptr;
    }
    const uint64_t stride = ((uint64_t)width * 4 + 127) & ~(uint64_t)127;
    const uint64_t bytes = (stride * height + 4095) & ~(uint64_t)4095;
    OSDictionary *properties = OSDictionary::withCapacity(6);
    if (!properties) {
        return nullptr;
    }
    const char *keys[] = {"IOSurfaceWidth", "IOSurfaceHeight", "IOSurfaceBytesPerRow", "IOSurfaceBytesPerElement",
                          "IOSurfacePixelFormat", "IOSurfaceAllocSize"};
    const uint64_t values[] = {width, height, stride, 4, 0x42475241, bytes};
    bool valid = true;
    for (unsigned i = 0; i < 6 && valid; ++i) {
        OSNumber *number = OSNumber::withNumber(values[i], 64);
        valid = number && properties->setObject(keys[i], number);
        OSSafeReleaseNULL(number);
    }
    OSObject *surface = valid ? native_legacy_surface_create(root, nullptr, properties) : nullptr;
    properties->release();
    if (!surface) {
        printf("tb321fu display: default surface %ux%u refused\n", width, height);
        return nullptr;
    }
    IOReturn status = native_legacy_surface_allocate(surface);
    IOMemoryDescriptor *memory = native_legacy_surface_descriptor(surface);
    valid = status == kIOReturnSuccess && memory && memory->getLength() >= bytes &&
            native_legacy_surface_width(surface) == width && native_legacy_surface_height(surface) == height &&
            native_legacy_surface_stride(surface) == stride && native_legacy_surface_format(surface) == 0x42475241 &&
            native_legacy_surface_planes(surface) == 0;
    printf("tb321fu display: default surface %ux%u stride %llu bytes %llu, status %#x valid %u\n", width, height,
           stride, bytes, status, valid);
    if (!valid) {
        surface->release();
        return nullptr;
    }
    return surface;
}

uint64_t native_legacy_surface_allocation(OSObject *surface)
{
    IOMemoryDescriptor *memory = native_legacy_surface_descriptor(surface);
    return memory ? memory->getLength() : 0;
}

void native_legacy_display_probe(void)
{
    if (native_legacy_stage) {
        return;
    }
    native_legacy_stage = 1;
    kern_return_t crypto = KERN_SUCCESS, network = KERN_SUCCESS, input = KERN_SUCCESS;
    bool aes = native_software_aes_load(&crypto);
    bool net = native_ethernet_load(&network);
    bool pointer = native_pointer_load(&input);
    printf("tb321fu display: metaclass registration starts\n");
    void *handle = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!handle) {
        printf("tb321fu display: metaclass registration refused\n");
        native_legacy_display_checkpoint();
        return;
    }
    native_legacy_display_static_init();
    native_gop_presenter_static_init();
    if (__builtin_expect(aes, true)) {
        native_aes_static_init();
    }
    // Likely, so the compiler keeps the calls in line: the kernel check reads their order from the addresses.
    if (__builtin_expect(net, true)) {
        native_ethernet_static_init();
    }
    if (__builtin_expect(pointer, true)) {
        native_pointer_static_init();
    }
    native_sound_static_init();
    native_legacy_meta_status = OSMetaClass::postModLoad(handle);
    printf("tb321fu display: metaclass NativeLegacyDisplay, status %d, IOCryptoAcceleratorFamily load %#x, "
           "IONetworkingFamily load %#x, IOHIDFamily load %#x\n", native_legacy_meta_status, crypto, network, input);
    if (native_legacy_meta_status) {
        native_legacy_display_checkpoint();
        return;
    }
    PE_Video video = {};
    native_legacy_stage = 2;
    if (!bootVideo(video)) {
        printf("tb321fu display: boot video %#lx %lux%lu depth %lu rowbytes %lu refused\n", video.v_baseAddr,
               video.v_width, video.v_height, video.v_depth, video.v_rowBytes);
        native_legacy_display_checkpoint();
        return;
    }
    IOService *display = native_legacy_display_allocate();
    native_legacy_object = (uintptr_t)display;
    if (!display) {
        printf("tb321fu display: NativeLegacyDisplay allocation refused\n");
        native_legacy_display_checkpoint();
        return;
    }
    native_legacy_parent_match = display->metaCast("IOMobileFramebufferLegacy") &&
                                 display->metaCast("IOMobileFramebuffer") && display->metaCast("IOService");
    native_legacy_stage = 3;
    native_legacy_init_result = display->init();
    unsigned phase = 0;
    PE_parse_boot_argn("offline-legacy-phase", &phase, sizeof(phase));
    printf("tb321fu display: NativeLegacyDisplay allocated, parent %u, init %u, phase %u\n", native_legacy_parent_match,
           native_legacy_init_result, phase);
    if (native_legacy_init_result && phase == 4) {
        pendingDisplay = display;
        return;
    }
    native_legacy_stage = 7;
    display->release();
    native_legacy_released = 1;
    native_legacy_stage = 8;
    native_legacy_display_checkpoint();
}

void native_legacy_display_late_probe(void)
{
    startSplash();
    native_tb321fu_gpu_start();
    if (!native_legacy_meta_status) {
        const bool lock = native_tb321fu_smmu_lock_create();
        native_software_aes_start();
        // With wifi=5 the Wi-Fi interface is en0 and starts the stand-in card itself when the radio does not come up.
        if (!native_tb321fu_wifi_carries()) {
            native_ethernet_start();
        }
        native_pointer_start();
        native_tb321fu_touch_start();
        if (lock) {
            tb710fu_wifi_probe();
            native_tb321fu_sound_start();
        }
        startSwapReport();
    }
    IOService *display = pendingDisplay;
    if (!display) {
        native_legacy_display_checkpoint();
        return;
    }
    pendingDisplay = nullptr;
    native_legacy_surface_status = OSKextLoadKextWithIdentifier("com.apple.iokit.IOSurface");
    OSDictionary *matching = OSDictionary::withCapacity(1);
    const OSObject *names[] = {OSString::withCString("IOCoreSurfaceRoot"), OSString::withCString("IOSurfaceRoot")};
    OSArray *list = names[0] && names[1] ? OSArray::withObjects(names, 2) : nullptr;
    if (!matching || !list || !matching->setObject(gIONameMatchKey, list)) {
        OSSafeReleaseNULL(matching);
    }
    OSSafeReleaseNULL(list);
    for (const OSObject *name : names) {
        if (name) {
            name->release();
        }
    }
    IOService *surface = matching ? IOService::waitForMatchingService(matching, 5000000000ULL) : nullptr;
    native_legacy_surface_found = surface != nullptr;
    OSSafeReleaseNULL(surface);
    OSSafeReleaseNULL(matching);
    printf("tb321fu display: IOSurface load %d, IOSurfaceRoot %s\n", native_legacy_surface_status,
           native_legacy_surface_found ? "found" : "not found in 5 s");
    PE_Video video = {};
    if (!native_legacy_surface_status && native_legacy_surface_found && bootVideo(video)) {
        native_legacy_video_base = video.v_baseAddr;
        native_legacy_video_bytes = video.v_rowBytes * video.v_height;
        native_legacy_stage = 4;
        IOService *nub = new IOService;
        native_legacy_nub = (uintptr_t)nub;
        bool nubAttached = false, nubStarted = false, attached = false, started = false, dtAttached = false;
        IORegistryEntry *armIO = nullptr;
        IOService *parent = IOService::getResourceService();
        IODeviceMemory *memory = IODeviceMemory::withRange(video.v_baseAddr, native_legacy_video_bytes);
        OSArray *ranges = OSArray::withCapacity(1);
        if (nub && memory && ranges && parent && nub->init()) {
            ranges->setObject(memory);
            nub->setDeviceMemory(ranges);
            OSSafeReleaseNULL(ranges);
            OSSafeReleaseNULL(memory);
            nub->setName("NativeGOPFramebuffer");
            uint32_t pitch = dotsPerInch(video);
            OSData *data = OSData::withBytes(&pitch, sizeof(pitch));
            if (data) {
                nub->setProperty("dot-pitch", data);
                data->release();
            }
            nubAttached = nub->attach(parent);
            if (nubAttached) {
                nubStarted = nub->start(parent);
            }
            printf("tb321fu display: nub NativeGOPFramebuffer %#llx+%#llx dot-pitch %u, attach %u start %u\n",
                   native_legacy_video_base, native_legacy_video_bytes, pitch, nubAttached, nubStarted);
            if (nubStarted) {
                armIO = IORegistryEntry::fromPath("/arm-io", gIODTPlane);
                const char type[] = "display-subsystem";
                OSData *kind = OSData::withBytes(type, sizeof(type));
                if (armIO && kind && nub->setProperty("device_type", kind)) {
                    nub->setName("gop-display", gIODTPlane);
                    dtAttached = nub->attachToParent(armIO, gIODTPlane);
                }
                OSSafeReleaseNULL(kind);
                native_legacy_dt_attached = dtAttached;
                SInt32 score = 0;
                native_legacy_probe_match = dtAttached && display->probe(nub, &score) == display;
                if (native_legacy_probe_match) {
                    attached = display->attach(nub);
                }
                printf("tb321fu display: gop-display under /arm-io %u, probe %u, attach %u\n", dtAttached,
                       native_legacy_probe_match, attached);
                if (attached) {
                    native_legacy_stage = 5;
                    started = display->start(nub);
                    native_legacy_start_result = started;
                }
                printf("tb321fu display: NativeLegacyDisplay start %u\n", started);
                if (started) {
                    native_legacy_stage = 10;
                    native_tb321fu_backlight_start(display);
                    finishUnitScalePolicy(true);
                    OSSafeReleaseNULL(armIO);
                    return;
                }
            }
        }
        native_legacy_stage = 6;
        finishUnitScalePolicy(false);
        if (attached) {
            display->detach(nub);
        }
        if (dtAttached) {
            nub->detachFromParent(armIO, gIODTPlane);
        }
        if (nubStarted) {
            nub->stop(parent);
        }
        if (nubAttached) {
            nub->detach(parent);
        }
        OSSafeReleaseNULL(ranges);
        OSSafeReleaseNULL(memory);
        OSSafeReleaseNULL(nub);
        OSSafeReleaseNULL(armIO);
    }
    native_legacy_stage = 7;
    display->release();
    native_legacy_released = 1;
    native_legacy_stage = 8;
    native_legacy_display_checkpoint();
}

}
