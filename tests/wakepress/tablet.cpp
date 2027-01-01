// SPDX-License-Identifier: BSD-2-Clause-Patent
// A pretended tablet for the power button and system sleep: the key, its record in the power chip and the bus controller, ArmCpu's wait
// (sleepBootWait, sleepDeepFinish), and as much of macOS's power management as decides between a dark and a full wake (IOPMrootDomain.cpp).
// The drivers run as they are. One scene per run; without a name the names are listed. SHOW=1 prints what the drivers say.
//
// Taken as so, not measured: macOS does not hear a request for the screen once the drivers go down, and the interrupt line can be late after a deep sleep.
#include "kernel.h"
#include <algorithm>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <stdarg.h>
#include <string>
#include <thread>
#include <vector>
#include "Tb321fuPower.h"

static int bad;
static std::string scene;
#define CHECK(x) do { if (!(x)) { ++bad; std::printf("WRONG %s line %d at %llu ms: %s\n", scene.c_str(), __LINE__, (unsigned long long)now, #x); } } while (0)
static uint64_t now = 1000;                         // ms
static bool masked;                                 // interrupts are off, no thread runs
static std::multimap<uint64_t, std::function<void()>> plan;
static void at(uint64_t ms, std::function<void()> f) { plan.emplace(now + ms, f); }

extern "C" int simlog(const char *format, ...)
{
    char line[2048];
    va_list a;
    va_start(a, format);
    const int n = vsnprintf(line, sizeof line, format, a);
    va_end(a);
    if (getenv("SHOW")) std::printf("%8.3f %s", now / 1000., line);
    return n;
}
void simCounter(uint64_t &ticks, uint64_t &hz) { ticks = now * 1000, hz = 1000000; }

// ---- threads: one runs at a time, and only when the tablet lets it ----
struct SimThread { std::thread host; bool runs = false, over = false, waits = false; uint64_t from = 0; event_t event = nullptr; };
static std::vector<SimThread *> threads;
static thread_local SimThread *me;
static std::mutex lock;
static std::condition_variable turn;
static unsigned lag;                                // ms from the moment a thread may run until it does
static void handBack() { std::unique_lock<std::mutex> l(lock); me->runs = false; turn.notify_all(); turn.wait(l, [] { return me->runs; }); }
static void let(SimThread *t) { std::unique_lock<std::mutex> l(lock); t->runs = true; turn.notify_all(); turn.wait(l, [&] { return !t->runs; }); }
kern_return_t kernel_thread_start(void (*f)(void *, wait_result_t), void *x, thread_t *out)
{
    SimThread *t = *out = new SimThread;
    threads.push_back(t);
    t->host = std::thread([=] { me = t; { std::unique_lock<std::mutex> l(lock); turn.wait(l, [] { return me->runs; }); } f(x, 0); });
    t->host.detach();
    return KERN_SUCCESS;
}
void thread_terminate(thread_t) { me->over = true; handBack(); }
thread_t current_thread() { return me; }
void thread_set_thread_name(thread_t, const char *) {}
void IOSleep(unsigned ms) { me->from = now + (ms ? ms : 1); handBack(); }
void IODelay(unsigned) {}
void assert_wait(event_t e, int) { me->event = e, me->waits = true, me->from = ~0ull; }
void assert_wait_deadline(event_t e, int, uint64_t until) { me->event = e, me->waits = true, me->from = until; }
void clear_wait(thread_t t, int) { t->waits = false, t->from = now; }
static unsigned rounds;                              // how often a thread lay down
void thread_block(void *) { ++rounds; handBack(); me->waits = false; }
void thread_wakeup(event_t e) { for (SimThread *t : threads) if (t->waits && t->event == e) t->waits = false, t->from = now + lag; }
uint64_t mach_absolute_time() { return now; }
void absolutetime_to_nanoseconds(uint64_t t, uint64_t *ns) { *ns = t * 1000000; }
void clock_interval_to_deadline(uint32_t n, uint32_t scale, uint64_t *deadline) { *deadline = now + uint64_t(n) * scale / 1000000; }
void clock_get_calendar_nanotime(clock_sec_t *s, clock_nsec_t *ns) { *s = 1798652000 + clock_sec_t(now / 1000), *ns = 0; }
bool PE_parse_boot_argn(const char *, void *, size_t) { return false; }
IOSimpleLock *IOSimpleLockAlloc() { return new IOSimpleLock{}; }
void IOSimpleLockLock(IOSimpleLock *l) { CHECK(!l->held); l->held = 1; }
void IOSimpleLockUnlock(IOSimpleLock *l) { CHECK(l->held); l->held = 0; }
int (*PE_halt_restart)(unsigned) = nullptr;
uint32_t tb321fu_wdt_ending;
extern "C" boolean_t ml_get_interrupts_enabled(void) { return !masked; }
int SecureDTLookupEntry(void *, const char *, DTEntry *) { return -1; }
int SecureDTGetProperty(DTEntry, const char *, const void **, unsigned *) { return -1; }

// ---- the power chip and its bus ----
constexpr uint32_t kApids = 40, kPon = 5, kGpio = 6, kClock = 7, kAlarm = 8, kStranger = 9;
static std::map<uint64_t, std::pair<uint32_t *, uint64_t>> windows;
static struct { uint32_t level, record, bus; } part[kApids];
static uint64_t lineFrom;                           // the interrupt controller shows the line from then on
static bool deafBus, lostWord;                      // the bus refuses reads of the key; the chip's word to the bus controller got lost
static bool rawLine() { for (auto &p : part) if (p.bus) return true; return false; }
static bool line() { return rawLine() && now >= lineFrom; }
static void edge(uint32_t apid, uint32_t bit, bool on)
{
    part[apid].level = on ? part[apid].level | bit : part[apid].level & ~bit;
    if (part[apid].record & bit) return;            // the chip says a thing once, until its record is cleared
    part[apid].record |= bit;
    if (!lostWord) part[apid].bus |= bit;
}
static void power(bool on) { edge(kPon, 0x80, on); }
static void press(uint64_t in, unsigned length) { at(in, [] { power(true); }), at(in + length, [] { power(false); }); }
IODeviceMemory *IODeviceMemory::withRange(uint64_t b, uint64_t s) { return new IODeviceMemory{b, s}; }
IOMemoryMap *IODeviceMemory::map(int) { auto &w = windows[base]; if (!w.first) w = {static_cast<uint32_t *>(calloc(1, size)), size}; return new IOMemoryMap{w.first}; }
static uint64_t where(const void *reg)
{
    for (auto &w : windows) if (reg >= w.second.first && static_cast<const char *>(reg) < reinterpret_cast<char *>(w.second.first) + w.second.second) return w.first + uint64_t(static_cast<const char *>(reg) - reinterpret_cast<char *>(w.second.first));
    abort();
}
uint32_t hwRead(const void *reg)
{
    const uint64_t a = where(reg);
    if (a == 0x0c400000) return 0x70010000;
    if (a == 0x0c400004) return kApids;
    if (a >= 0x0c402000 && a < 0x0c402000 + 4 * kApids) {
        const uint32_t n = uint32_t(a - 0x0c402000) / 4, ppid = n == kPon ? 0x013 : n == kGpio ? 0x18d : n == kClock ? 0x061 : n == kAlarm ? 0x062 : 0x700 + n;
        return ppid << 8 | 1u << 24;
    }
    if (a >= 0x0c4c0000 && a < 0x0c4c1000) { uint32_t v = 0; for (uint32_t n = 0; n < 32; ++n) if (const uint32_t p = uint32_t(a - 0x0c4c0000) / 4 * 32 + n; p < kApids && part[p].bus) v |= 1u << n; return v; }
    if (a >= 0x0c500000 && a < 0x0c500000 + 0x1000 * kApids) {
        const uint32_t p = uint32_t(a - 0x0c500000) / 0x1000, r = a & 0xfff;
        if (r == 0x104) return part[p].bus;
        if (r == 0x08) return 1;
    }
    if (a == 0x0b221000) return 0x30200;
    return *static_cast<const uint32_t *>(reg);
}
void hwWrite(void *reg, uint32_t value)
{
    const uint64_t a = where(reg);
    uint32_t *plain = static_cast<uint32_t *>(reg);
    *plain = value;
    if (a >= 0x0c440000 && a < 0x0c440000 + 0x20 * kApids && !(a & 0x1f)) {       // a read
        const uint32_t p = uint32_t(a - 0x0c440000) / 0x20, r = value >> 4 & 0xff;
        plain[2] = deafBus && p == kPon ? 3 : 1;
        plain[6] = r == 0x10 ? part[p].level : r == 0x18 ? part[p].record : 0;
    }
    if (a >= 0x0c500000 && a < 0x0c500000 + 0x1000 * kApids) {
        const uint32_t p = uint32_t(a - 0x0c500000) / 0x1000, r = a & 0xfff;
        if (r == 0x108) part[p].bus &= ~value;
        if (r == 0x00 && (value >> 4 & 0xff) == 0x14) part[p].record &= ~plain[4];
    }
}
static void (*irq)(void *);
extern "C" int armcpu_spi_attach(uint32_t, bool, void (*f)(void *), void *, uint32_t *, uint64_t *) { irq = f; return 0; }

// ---- time ----
static bool lit = true;
static void step()
{
    ++now;
    while (!plan.empty() && plan.begin()->first <= now) { auto f = plan.begin()->second; plan.erase(plan.begin()); f(); }
    if (masked) return;
    for (unsigned n = 0; irq && line(); ++n) { CHECK(n < 100); if (n >= 100) break; irq(nullptr); }
    for (size_t i = 0; i < threads.size(); ++i) for (unsigned n = 0; !threads[i]->over && threads[i]->from <= now && n < 5; ++n) let(threads[i]);
}
static void run(uint64_t ms) { for (const uint64_t end = now + ms; now < end;) step(); }

// ---- ArmCpu ----
struct armcpu_sleep_board { void (*prepare)(void); int (*should_wake)(uint32_t); void (*restore)(void); const uint32_t *wake_spis; uint32_t wake_spi_count; void (*tick)(void); uint32_t tick_s; };
struct armcpu_sleep_stats { uint32_t phase, entries, spurious, last_intid, last_reason, cpu_off_failures; uint64_t asleep_ticks; uint32_t masked, ticks, unarmed; };
static const armcpu_sleep_board *board;
static uint32_t wakeAfter;
static int (*tickSuspend)();
static void (*tickResume)();
static uint64_t strangerAt = ~0ull;                 // something nobody knows ends a deep sleep then
static bool deep = true;
static unsigned slept, cutShort;
static uint64_t sceneEnd;
struct StillAsleep {};                              // the scene is over and nothing ended the sleep
extern "C" {
volatile armcpu_sleep_stats armcpu_sleep_stats;
volatile int32_t armcpu_sleep_last_cpu_off_rc;
volatile uint32_t armcpu_sleep_whole, armcpu_sleep_deep[8];
const char *(*arm64_platform_user_wake)(void);
int armcpu_sleep_register(const struct armcpu_sleep_board *b) { board = b; return 0; }
void armcpu_sleep_wake_after(uint32_t s) { wakeAfter = s; }
int armcpu_sleep_register_deep(int (*s)(void), void (*r)(void)) { tickSuspend = s, tickResume = r; return 0; }
int armcpu_sleep_psci_control(int, uint32_t) { return 0; }
void armdt_platform_clock_register(int (*)(uint64_t *), void (*)(uint64_t)) {}
void tb321fu_wdt_sleep_ping(void) {}
int tb321fu_wdt_sleep_switch(int) { return 0; }
int native_ufs_slots_quiet(void) { return 0; }
bool tb321fu_camera_sleep(bool) { return true; }
}
int simDown, simUp;
uint32_t simGic(uint32_t a) { return a == 4 ? 31 : a == 0x200 + 4 * (513 / 32) && line() ? 1u << 513 % 32 : 0; }
static void bootCoreWait()
{
    masked = true;
    ++slept;
    auto &st = armcpu_sleep_stats;
    const uint64_t start = now, wakeAt = wakeAfter ? now + wakeAfter * 1000 : ~0ull;
    const bool suspended = deep && tickSuspend() == 0;
    board->prepare();
    uint32_t intid = 1023, reason = 0;
    if (suspended) {
        while (!rawLine() && now < strangerAt) { step(); if (now >= sceneEnd) throw StillAsleep(); }
        if (now >= strangerAt) strangerAt = ~0ull;
        for (int n = 0; n < 5; ++n) step();         // the chip comes back
        intid = line() ? 513 : 1023;
        reason = intid != 1023 && board->should_wake(intid) ? 1 : now >= wakeAt ? 2 : 4;
    } else while (!reason) {
        step();
        if (line() && board->should_wake(513)) intid = 513, reason = 1;
        else if (now >= wakeAt) reason = 2, intid = 27;
        else if (now >= sceneEnd) throw StillAsleep();
    }
    board->restore();
    if (now - start <= 1100) ++cutShort;
    st.last_intid = intid, st.last_reason = reason, st.asleep_ticks = (now - start) * 1000, st.entries = st.entries + 1;
    if (suspended) tickResume();
    masked = false;
}

// ---- macOS ----
static SleepHandler heard, heardLast;
static enum { Awake, Dark, Falling, Asleep } system_ = Awake;
static unsigned requests, unheard, darkWakes, fullWakes, posts, deafFor;
static bool sleepWanted, fullWanted, wantLight;
static std::string claimed;
static IOPMrootDomain domain;
IOPMrootDomain *IOService::getPMRootDomain() { return &domain; }
IONotifier *registerSleepWakeInterest(SleepHandler h, void *, void *) { static IONotifier n; heard = h; return &n; }
IONotifier *registerPrioritySleepWakeInterest(SleepHandler h, void *, void *) { static IONotifier n; heardLast = h; return &n; }
void IOPMrootDomain::requestUserActive(IOPMrootDomain *, const char *)
{
    ++requests;
    if (system_ == Falling || deafFor) { ++unheard; if (deafFor) --deafFor; return; }
    if (system_ == Dark) at(150, [] { if (system_ == Dark) fullWanted = true; });
    if (system_ == Awake) at(150, [] { if (system_ == Awake) lit = true; });
}
IOReturn IOPMrootDomain::sleepSystem() { sleepWanted = true; return 0; }
void IOPMrootDomain::claimSystemWakeEvent(IOPMrootDomain *, IOOptionBits, const char *why) { claimed = why; }
bool tb321fu_bl_screen_off(void) { return !lit; }
bool native_buttons_post(uint32_t mask)             // loginwindow: the power button sleeps the tablet
{
    static uint64_t down;
    if (mask & TB_BUTTON_POWER) ++posts, down = now;
    else if (down) { if (now - down >= 350 && now - down < 1500 && system_ == Awake) at(20, [] { sleepWanted = true; }); down = 0; }
    return true;
}
static void fall(bool fromFull)
{
    system_ = Falling;
    sleepWanted = false;
    if (fromFull) { heard(nullptr, nullptr, kIOMessageSystemWillSleep, nullptr, nullptr, 0); run(100); lit = false; }
    run(1500);
    IOPMSystemCapabilityChangeParameters p = {kIOPMSystemCapabilityWillChange, kIOPMSystemCapabilityCPU, 0, 0};
    heardLast(nullptr, nullptr, kIOMessageSystemCapabilityChange, nullptr, &p, 0);
    run(300);
    system_ = Asleep;
    bootCoreWait();
    run(30);                                        // interrupts and threads run before the kernel asks
    const char *who = arm64_platform_user_wake();
    if (!who) { ++darkWakes, system_ = Dark; return; }
    fullWanted = true;
    system_ = Dark;
}
static void wakeUp()
{
    fullWanted = false;
    ++fullWakes;
    heard(nullptr, nullptr, kIOMessageSystemWillPowerOn, nullptr, nullptr, 0);
    run(400);
    lit = true;
    run(300);
    system_ = Awake;
    heard(nullptr, nullptr, kIOMessageSystemHasPoweredOn, nullptr, nullptr, 0);
}
// So many ms of a tablet's life. A dark wake lasts ten seconds.
static void live(uint64_t ms)
{
    static uint64_t darkSince;
    CHECK(system_ != Asleep);
    sceneEnd = now + ms;
    try {
    while (now < sceneEnd) {
        if (system_ == Dark && fullWanted) { wakeUp(); continue; }
        if ((system_ == Awake && sleepWanted) || (system_ == Dark && now - darkSince > 10000)) { fall(system_ == Awake); darkSince = now; continue; }
        step();
    }
    } catch (StillAsleep) {}
}

// ---- the rest of the drivers ----
extern "C" {
int tb321fu_cover_sleep_check(void) { return 0; }
void tb321fu_cover_sleep_begin(void) {}
void tb321fu_cover_going(bool, uint32_t) {}
bool tb321fu_cover_late(void) { return false; }
void tb321fu_night_start(void) {}
void tb321fu_bluetooth_sleep(bool) {}
void tb321fu_ipi_auto_power(bool) {}
void tb321fu_night_going(bool) {}
void tb321fu_night_last(void) {}
void tb321fu_night_down(void) { ++simDown; }
void tb321fu_night_up(void) { ++simUp; }
void tb321fu_night_tick(void) {}
int tb321fu_screen_set(uint32_t) { return 0; }
int tb321fu_gpu_rest_set(uint32_t) { return 0; }
uint32_t tb321fu_screen_trail_now(void) { return 0; }
void tb321fu_screen_trail(uint32_t) {}
}
int sysctl__kern_children;
static struct sysctl_oid *published;
void sysctl_register_oid(struct sysctl_oid *o) { published = o; }
int simOut(struct sysctl_req *r, const void *p, size_t n) { CHECK(r->used + n < sizeof r->text); memcpy(r->text + r->used, p, n), r->used += n; return 0; }
static std::string wakes()
{
    static struct sysctl_req r;
    r = {};
    if (!published) return "";
    published->oid_handler(published, nullptr, 0, &r);
    CHECK(r.used && !r.text[r.used - 1] && strlen(r.text) == r.used - 1);
    return r.text;
}
static bool says(const char *what) { return !published || wakes().find(what) != std::string::npos; }      // the version before had no such list

// ---- the scenes ----
static void toSleep() { sleepWanted = true; live(5000); CHECK(system_ != Awake); }
static const std::map<std::string, void (*)()> scenes = {
    {"plain", [] { toSleep(); }},
    // what always worked
    {"long-press-wakes", [] { press(60000, 300); sleepWanted = true; live(70000); CHECK(lit && fullWakes == 1 && !darkWakes && claimed == "tb321fu power button"); CHECK(says("tb321fu power button, screen")); }},
    {"wfi-press-wakes", [] { deep = false; press(60000, 60); sleepWanted = true; live(70000); CHECK(lit && fullWakes == 1 && !darkWakes); }},
    {"press-sleeps", [] { press(1000, 200); live(30000); CHECK(!lit && slept == 1 && posts == 1 && system_ == Asleep); }},
    {"display-sleep-press", [] { lit = false; press(1000, 60); live(5000); CHECK(lit && posts == 0 && !slept); }},
    // the fault of 2026-12-30: the line was not there yet as the core came back, and the finger was gone before a thread ran
    {"late-line-short", [] { sleepWanted = true; at(60000, [] { lineFrom = now + 20; }); press(60000, 15); live(75000); CHECK(lit && !darkWakes && posts == 0); CHECK(says("tb321fu power button, screen") && says("intid 1023")); }},
    {"late-line-long", [] { sleepWanted = true; at(60000, [] { lineFrom = now + 200; }); press(60000, 100); live(75000); CHECK(lit && !darkWakes); }},
    {"word-lost", [] { sleepWanted = true; strangerAt = now + 60000; lostWord = false; at(59900, [] { lostWord = true; power(true); lostWord = false; }); at(60200, [] { power(false); }); live(75000); CHECK(lit); press(1000, 200); live(20000); CHECK(!lit); }},   // and the button is not dead afterwards
    {"stranger-and-press", [] { sleepWanted = true; strangerAt = now + 60000; press(60001, 20); at(60000, [] { lineFrom = now + 30; }); live(75000); CHECK(lit); }},
    {"volume-and-press", [] { sleepWanted = true; at(60000, [] { edge(kPon, 0x40, true); }); press(60010, 20); at(60300, [] { edge(kPon, 0x40, false); }); live(75000); CHECK(lit); }},
    {"after-restore", [] { sleepWanted = true; strangerAt = now + 60000; press(60020, 5); live(75000); CHECK(lit && !darkWakes); }},   // between the core's return and the kernel's question
    // in a dark wake
    {"dark-press", [] { sleepWanted = true; strangerAt = now + 60000; press(65000, 200); live(75000); CHECK(lit && darkWakes == 1); CHECK(says("nothing known, screen after")); }},
    {"dark-press-busy", [] { lag = 150; sleepWanted = true; strangerAt = now + 60000; press(65000, 60); live(75000); CHECK(lit && darkWakes == 1 && claimed == "tb321fu power button"); }},
    {"dark-press-unheard", [] { sleepWanted = true; strangerAt = now + 60000; press(65000, 200); at(64000, [] { deafFor = 2; }); live(75000); CHECK(lit); }},
    {"dark-press-as-it-ends", [] { sleepWanted = true; strangerAt = now + 60000; press(70500, 60); live(90000); CHECK(lit && fullWakes == 1); CHECK(simDown == simUp); }},   // on the way back to sleep: no word of that sleep reaches the driver but the last
    // on the way to sleep
    {"going-press", [] { sleepWanted = true; press(700, 60); live(10000); CHECK(lit && slept <= 1 && fullWakes <= 1); CHECK(says("cut short")); CHECK(simDown == simUp); }},
    {"going-press-early", [] { sleepWanted = true; press(30, 60); live(10000); CHECK(lit); }},
    {"going-press-late", [] { sleepWanted = true; press(1800, 60); live(10000); CHECK(lit); }},
    {"going-press-wfi", [] { deep = false; sleepWanted = true; press(700, 60); live(10000); CHECK(lit); }},
    {"asleep-at-once", [] { sleepWanted = true; press(1903, 20); live(10000); CHECK(lit); }},                                       // the first moments of the wait
    {"off-then-on", [] { press(1000, 200); press(3000, 100); live(15000); CHECK(lit && posts == 1); }},
    // the bus refuses to say how the key is
    {"unreadable", [] { sleepWanted = true; strangerAt = now + 60000; at(50000, [] { deafBus = true; }); press(65000, 200); live(75000); CHECK(lit); }},
    // nobody there: it stays dark, is not kept up, and a wish that is over does not disturb the next sleep
    {"stranger", [] { sleepWanted = true; strangerAt = now + 60000; live(200000); CHECK(!lit && darkWakes == 1 && slept == 2 && !requests && system_ == Asleep && !cutShort); CHECK(says("nothing known, DARK") && says("intid 1023")); }},
    {"volume", [] { sleepWanted = true; at(60000, [] { edge(kPon, 0x40, true); }); at(60100, [] { edge(kPon, 0x40, false); }); live(200000); CHECK(!lit && darkWakes == 1 && slept == 2 && !requests); CHECK(says("volume button, DARK")); }},
    {"other-part", [] { sleepWanted = true; at(60000, [] { edge(kStranger, 1, true); }); live(200000); CHECK(!lit && darkWakes == 1 && !requests); CHECK(says("other 9")); }},
    {"hold-to-sleep", [] { press(1000, 900); live(60000); CHECK(!lit && slept == 1 && !darkWakes && !cutShort); }},                  // let go with the screen already off
    {"wake-then-menu-sleep", [] { sleepWanted = true; press(60000, 100); at(64000, [] { sleepWanted = true; }); live(200000); CHECK(!lit && fullWakes == 1 && slept == 2 && !cutShort); }},
    {"wake-then-press-sleep", [] { sleepWanted = true; press(60000, 100); press(64000, 200); live(200000); CHECK(!lit && fullWakes == 1 && slept == 2 && !cutShort && posts == 1); }},
    {"never-lights", [] { lit = false; deafFor = 1000; press(1000, 60); live(40000); CHECK(requests < 20); at(1, [] { sleepWanted = true; }); live(60000); CHECK(!cutShort && system_ == Asleep); }},
    // the thread rests: nothing goes round for minutes after a press, and a wish that is not fulfilled asks at a calm pace
    {"rests-after-a-press", [] { sleepWanted = true; press(1800000, 60); live(1815000); CHECK(lit); rounds = 0; live(600000); CHECK(rounds < 10); }},
    {"rests-while-held", [] { sleepWanted = true; at(60000, [] { power(true); }); live(75000); CHECK(lit); rounds = 0; live(300000); CHECK(rounds < 10); at(1, [] { power(false); }); live(1000); CHECK(lit); }},
    {"calm-while-dark", [] { lit = false; deafFor = 1000; press(1000, 60); live(1000); rounds = 0; live(19000); CHECK(rounds < 250); live(2000); rounds = 0; live(300000); CHECK(rounds < 10); }},
    {"many", [] { for (int n = 0; n < 12; ++n) { sleepWanted = true; press(30000 + 7 * n, 5 + 9 * n); live(40000); CHECK(lit); } CHECK(fullWakes == 12 && !darkWakes && slept == 12); if (published) { const std::string s = wakes(); CHECK(std::count(s.begin(), s.end(), '\n') == 9 + (s.find("this minute") != s.npos)); } }},
};

int main(int argc, char **argv)
{
    if (argc < 2) { for (auto &s : scenes) std::printf("%s\n", s.first.c_str()); return 0; }
    scene = argv[1];
    tb321fu_buttons_start();
    tb321fu_sleep_start();
    run(3000);
    CHECK(irq && heard && heardLast && board && tb321fu_buttons_ready());
    scenes.at(scene)();
    if (system_ == Awake) CHECK(simDown == simUp);
    if (getenv("SHOW") || (bad && published)) std::printf("%s", wakes().c_str());
    std::printf("%-24s %s\n", scene.c_str(), bad ? "WRONG" : "right");
    fflush(stdout);
    _Exit(bad != 0);
}
