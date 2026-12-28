// SPDX-License-Identifier: BSD-2-Clause-Patent
// What a sleep turns down beside the cores: the memory's standing request, the shared cache's clock and the graphics' speed. Awake, the graphics
// and their start both ask for the memory's highest clock for good, so without this a sleeping tablet keeps its memory at 4224 MHz.
//
// kern.tb321fu_night (over the cable: remote.py set night N): 1 memory, 2 shared cache, 4 graphics, 8 the inner paths, 16 the picture, added up; plus 32 or 64 for a lower
// memory rung (1555 MHz without, 768, 547). 128 more does it at once, awake, for ten seconds, and puts everything back: for tests. 255 only looks and logs.
//
// The graphics go down in a thread as the system prepares to sleep; memory and cache in the very last step, on the boot core alone with interrupts
// masked, and up again in the first step of the wake, before any other core runs.
#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include <sys/sysctl.h>
#include "QcomRpmh.h"
#include "Tb321fuBranches.h"
#include "Tb321fuLinuxClocks.h"
#include "Tb321fuClocks.h"
#include "Tb321fuPower.h"
#include "Tb321fuRoadsEarly.h"

extern "C" volatile uint32_t tb321fu_gpu_wanted, native_gpu_dcvs[15];     // gpu: the row asked for, the row it runs at
extern "C" bool tb321fu_gpu_rest_going(bool sleeping);          // gpu/Gpu.cpp; false: still on its way
bool tb321fu_night_restless;
#define LOG(format, ...) printf("tb321fu night: " format "\n", ##__VA_ARGS__)

namespace {
enum : uint32_t { kMemory = 1, kCache = 2, kGraphics = 4, kPaths = 8, kPicture = 16, kAll = 31, kRungs = 96, kNow = 128, kLook = 255 };
constexpr uint32_t kRung[4] = {3, 2, 1, 1};
volatile uint32_t gNight = kAll | 64, gBusy;
struct sysctl_oid gOid;
uint32_t gThis;                                                 // what this sleep turns down
uint32_t gGraphicsWas;
bool gGraphicsDown, gMemoryDown, gMemoryUp, gCacheDown, gPathsDown, gPathsUp;
uint32_t gClockLow, gClockHigh, gClockTicks;                    // the memory's clock as the ticks of a sleep saw it
volatile uint32_t *gStats;
volatile uint32_t *gPipes;                                       // the display's two picture pipes and their control, from 0xae05000
constexpr uint32_t kPipe[2] = {0, 0x2000}, kFlush = 0x11018, kAddress = 0x14, kFormat = 0x30, kColour = 0x3c, kSolid = 1u << 22;
bool gPictureDown;
struct Rest { uint32_t count; uint64_t ticks; } gBefore[3];

// The always-on processor's own count of how often and how long the chip, its main supply and the memory really rested (qcom,rpmh-stats-v4).
Rest rest(unsigned n)
{
    if (!gStats) return {};
    const uint32_t at = 0x48 + 32 * n;
    return {tb_load(gStats, at + 4), tb_load(gStats, at + 24) | uint64_t(tb_load(gStats, at + 28)) << 32};
}

void clockSeen()
{
    const uint32_t now = tb_memory_clock();
    if (!now) return;
    gClockLow = !gClockTicks || now < gClockLow ? now : gClockLow;
    gClockHigh = now > gClockHigh ? now : gClockHigh;
    ++gClockTicks;
}

// The screen's light is off in a sleep, but the panel goes on being fed, and the display block read the whole picture from memory for each refresh.
// With this bit (Linux: DPU_SSPP_SOLID_FILL) both pipes make up black by themselves. Taken at the next refresh; everything else runs on.
bool picture(bool down)
{
    if (!gPipes) return false;
    for (const uint32_t p : kPipe) if (!tb_load(gPipes, p + kAddress)) return false;
    for (const uint32_t p : kPipe) {
        const uint32_t format = tb_load(gPipes, p + kFormat);
        if (down) tb_store(gPipes, p + kColour, 0xff000000);
        tb_store(gPipes, p + kFormat, down ? format | kSolid : format & ~kSolid);
    }
    tb_store(gPipes, kFlush, 3);
    return true;
}

void graphics(bool down)
{
    if (down == gGraphicsDown) return;
    if (down) gGraphicsWas = tb321fu_gpu_wanted;
    tb321fu_gpu_wanted = down ? 1 : gGraphicsWas;
    gGraphicsDown = down;
    if (!down) return;
    unsigned waited = 0;
    for (; waited < 500 && native_gpu_dcvs[1] != 1; waited += 10) IOSleep(10);      // Display.cpp's speed thread looks every 100 ms
    if (waited >= 500) LOG("the graphics did not slow down in time");
}

void getReady(uint32_t what)
{
    if (!gStats) gStats = tb_clock_window(0x0c3f0000, 0x1000);
    if (what & kPicture && !gPipes) gPipes = tb_clock_window(0x0ae05000, 0x12000);
    if (what & kGraphics) graphics(true);
    if (what & (kMemory | kCache | kPaths)) {
        tb321fu_clocks_night(true);                             // the clocks' own thread has let go and stays away
        const bool memory = tb_memory_night_ready();
        if (!memory) what &= ~(kMemory | kPaths);
    }
    gClockLow = gClockHigh = gClockTicks = 0;
    gMemoryDown = gMemoryUp = gCacheDown = gPathsDown = gPathsUp = gPictureDown = false;
    for (unsigned n = 0; n < 3; ++n) gBefore[n] = rest(n);
    __atomic_store_n(&gThis, what, __ATOMIC_RELEASE);
}

void putBack()
{
    const uint32_t what = __atomic_exchange_n(&gThis, 0, __ATOMIC_ACQ_REL);
    tb321fu_clocks_night(false);
    graphics(false);
    if (!what) return;
    if (gMemoryDown && !gMemoryUp) {
        gMemoryUp = tb_memory_night(0);
        LOG("the memory's request %s", gMemoryUp ? "came back at the second try" : "did NOT come back");
    }
    if (gPathsDown && !gPathsUp) {
        gPathsUp = tb_paths_night(false);
        LOG("the paths' request %s", gPathsUp ? "came back at the second try" : "did NOT come back");
    }
    uint64_t hz;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    char text[160] = {};
    int at = 0;
    static const char *const name[3] = {"chip", "main supply", "memory"};
    for (unsigned n = 0; n < 3 && hz && at >= 0 && at < int(sizeof text); ++n) {
        const Rest now = rest(n);
        at += snprintf(text + at, sizeof text - size_t(at), "%s %s %u times %llu ms", n ? "," : "", name[n], now.count - gBefore[n].count, (now.ticks - gBefore[n].ticks) / (hz / 1000));
    }
    LOG("memory %s, paths %s, shared cache %s, picture %s, graphics %s; the memory ran at %u to %u MHz (%u looks), now %u; rested:%s", gMemoryDown ? "down" : "NOT down", gPathsDown ? "down" : "NOT down", gCacheDown ? "down" : "NOT down", gPictureDown ? "down" : "NOT down",
        what & kGraphics ? "down" : "as they were", gClockLow, gClockHigh, gClockTicks, tb_memory_clock(), text);
}

// ---- a look at what is on ----

void slots(const char *who, uint64_t at, uint32_t offset, unsigned count)
{
    LOG("reading %s", who);
    IOSleep(60);                                                // so that this line is out should the next one end everything
    volatile uint32_t *base = tb_clock_window(at, 0x10000);
    if (!base) return;
    const uint32_t version = tb_load(base, 0);
    const QcomRscLayout l = qcom_rsc_layout(version);
    LOG("%s: %08x %08x", who, version, tb_load(base, 0x0c));
    for (unsigned s = 0; s < count; ++s) {
        for (unsigned c = 0; c < 16; ++c) {
            const uint32_t slot = offset + l.tcs_stride * s, a = tb_load(base, slot + l.cmd_addr + l.cmd_stride * c);
            if (a) LOG("%s slot %u.%u: %05x = %08x, enabled %u", who, s, c, a, tb_load(base, slot + l.cmd_data + l.cmd_stride * c), tb_load(base, slot + l.cmd_enable) >> c & 1);
        }
        IOSleep(5);
    }
}

void look()
{
    if (tb_measure_ready())
        for (unsigned n = 0; n < 12; ++n) {
            LOG("runs at (tenths of MHz): the system network %u, the settings' %u, the memory's %u", tb_measured(kClockSystemNet), tb_measured(kClockSettingsNet), tb_measured(kClockMemoryNet));
            IOSleep(n < 6 ? 3 : 100);
        }
    static const struct { const char *name; uint32_t at; } domain[] = {{"pcie0", 0x6b004}, {"pcie0 phy", 0x6c000}, {"pcie1", 0x8d004}, {"pcie1 phy", 0x8e000},
        {"ufs", 0x77004}, {"ufs phy", 0x9e000}, {"usb", 0x39004}, {"usb3 phy", 0x50018}};
    if (volatile uint32_t *gcc = tb_clock_window(0x100000, 0x1f4000)) {
        for (const auto &d : domain) {
            const uint32_t v = tb_load(gcc, d.at);
            LOG("domain %s: %08x %s", d.name, v, v >> 31 ? "on" : "off");
        }
        unsigned n = 0;                                         // every branch that runs just now, or is asked to
        for (const uint32_t at : kBranches) {
            const uint32_t v = tb_load(gcc, at);
            if (v >> 31 && !(v & 1)) continue;
            LOG("branch %05x: %08x", at, v);
            if (++n % 8 == 0) IOSleep(5);
        }
        n = 0;
        for (const auto &r : kLinuxClocks) {
            const uint32_t v = tb_load(gcc, r.at);
            if (v == r.value) continue;
            LOG("differs %05x: %08x, Linux %08x", r.at, v, r.value);
            if (++n % 8 == 0) IOSleep(5);
        }
        LOG("differs: %u places", n);
    }
    if (!gStats) gStats = tb_clock_window(0x0c3f0000, 0x1000);
    for (uint32_t i = 0; gStats && i < 0x400; i += 16) {
        const uint32_t w[4] = {tb_load(gStats, i), tb_load(gStats, i + 4), tb_load(gStats, i + 8), tb_load(gStats, i + 12)};
        if (w[0] | w[1] | w[2] | w[3]) LOG("rests %03x: %08x %08x %08x %08x", i, w[0], w[1], w[2], w[3]);
        if (i % 128 == 112) IOSleep(5);
    }
    if (volatile uint32_t *db = tb_clock_window(0x81c60000, 0x20000))        // the names behind the requests' numbers (cmd-db, buses: slave 5)
        for (unsigned s = 0; s < 8; ++s) {
            const uint32_t slave = tb_load(db, 8 + 16 * s), counts = tb_load(db, 12 + 16 * s), heads = 144 + (slave >> 16);
            if ((slave & 0xffff) != 5 && (slave & 0xffff) != 3) continue;
            for (unsigned e = 0; e < counts >> 16 && e < 64; ++e) {
                const uint32_t name[3] = {tb_load(db, heads + 24 * e), tb_load(db, heads + 24 * e + 4), 0};
                LOG("%s %05x is %.8s", (slave & 0xffff) == 3 ? "rail" : "bus", tb_load(db, heads + 24 * e + 16), reinterpret_cast<const char *>(name));
                if (e % 8 == 7) IOSleep(5);
            }
        }
    slots("requests", 0x17a20000, 0xd00, 8);
    if (!tb321fu_bl_screen_off()) slots("display requests", 0x0af20000, 0x1c00, 6);
    LOG("reading the doors of the system network");              // last: a door without its clock would end everything
    IOSleep(60);
    for (const auto &r : kLinuxDoors) {
        volatile uint32_t *door = tb_clock_window(r.at & ~0xfffu, 0x1000);
        const uint32_t v = door ? tb_load(door, r.at & 0xfff) : 0;
        LOG("door %07x: %08x, Linux %08x%s", r.at, v, r.value, v == r.value ? "" : " DIFFERS");
        IOSleep(5);
    }
}

void nowThread(void *argument, wait_result_t)
{
    const uint32_t value = uint32_t(uintptr_t(argument));
    if (value == kLook) look();
    else {
        getReady(value & kAll);
        tb321fu_night_down();
        for (unsigned n = 0; n < 40; ++n) { IOSleep(250); tb321fu_night_tick(); }
        tb321fu_night_up();
        putBack();
    }
    __atomic_store_n(&gBusy, 0, __ATOMIC_RELEASE);
    thread_terminate(current_thread());
}

int nightSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *request)
{
    int changed = 0;
    uint32_t wanted = gNight;
    const int error = sysctl_io_number(request, wanted, sizeof wanted, &wanted, &changed);
    if (error || !changed) return error;
    return tb321fu_night_set(wanted);
}
}   // namespace

extern "C" int tb321fu_night_set(uint32_t value)
{
    if (value < kNow) {
        if (value & ~uint32_t(kAll | kRungs)) return EINVAL;
        gNight = value;
        return 0;
    }
    if (value > 255 || __atomic_exchange_n(&gBusy, 1, __ATOMIC_ACQ_REL)) return EBUSY;
    thread_t thread = nullptr;
    if (kernel_thread_start(nowThread, reinterpret_cast<void *>(uintptr_t(value)), &thread) != KERN_SUCCESS) {
        gBusy = 0;
        return ENOMEM;
    }
    thread_deallocate(thread);
    return 0;
}

// Every program has agreed to the sleep and is frozen next. Not earlier: WindowServer still draws after the first notice, waits for the graphics then and
// answers the power daemon only by its limit of 28 seconds (2026-12-28).
void tb321fu_night_last(void)
{
    if (__atomic_load_n(&gBusy, __ATOMIC_ACQUIRE)) tb321fu_night_restless = !tb321fu_gpu_rest_going(true);
}

void tb321fu_night_going(bool sleeping)
{
    if (sleeping) {
        // A test that still runs ends first: at most its ten seconds.
        for (unsigned n = 0; n < 1100 && __atomic_exchange_n(&gBusy, 1, __ATOMIC_ACQ_REL); ++n) IOSleep(10);
        tb321fu_screen_going(true);
        getReady(gNight & kAll);
        tb321fu_night_restless = true;                          // until the graphics rest too: tb321fu_night_last
    } else if (__atomic_load_n(&gBusy, __ATOMIC_ACQUIRE)) {
        tb321fu_screen_trail(8);
        putBack();                                              // first the memory and its paths, should one still be down: the graphics' firmware runs from there
        tb321fu_screen_trail(9);
        (void)tb321fu_gpu_rest_going(false);
        tb321fu_screen_going(false);
        __atomic_store_n(&gBusy, 0, __ATOMIC_RELEASE);
    }
}

void tb321fu_night_down(void)
{
    const uint32_t what = __atomic_load_n(&gThis, __ATOMIC_ACQUIRE) & (tb321fu_night_restless ? kPicture : kAll);
    if (what & kCache) gCacheDown = tb_cache_night(true);
    if (what & kPicture) gPictureDown = picture(true), IODelay(gPictureDown ? 20000 : 0);     // the picture in flight still needs the memory
    tb321fu_screen_down();
    tb321fu_screen_trail(1);
    if (what & kPaths) gPathsDown = true, (void)tb_paths_night(true);
    if (what & kMemory) gMemoryDown = true, (void)tb_memory_night(kRung[gNight >> 5 & 3]);
}

void tb321fu_night_up(void)
{
    if (gMemoryDown) gMemoryUp = tb_memory_night(0);
    if (gPathsDown) gPathsUp = tb_paths_night(false);
    if (gCacheDown) (void)tb_cache_night(false);
    tb321fu_screen_trail(5);
    tb321fu_screen_up();
    tb321fu_screen_trail(6);
    if (gPictureDown) (void)picture(false);
    tb321fu_screen_trail(7);
}

void tb321fu_night_tick(void) { clockSeen(); }

void tb321fu_night_start(void)
{
    tb321fu_screen_start();
    early_roads::start();
    tb321fu_nap_start();
    uint32_t value = 0;
    if (PE_parse_boot_argn("tb-night", &value, sizeof value) && !(value & ~uint32_t(kAll | kRungs))) gNight = value;
    gOid.oid_parent = &sysctl__kern_children;
    gOid.oid_number = OID_AUTO;
    gOid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gOid.oid_name = "tb321fu_night";
    gOid.oid_handler = nightSysctl;
    gOid.oid_fmt = "IU";
    gOid.oid_descr = "what a sleep turns down: 1 memory, 2 shared cache, 4 graphics, 8 paths, 16 picture; 32, 64 a lower memory rung; 128 more: now, for ten seconds; 255 look";
    gOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gOid);
}
