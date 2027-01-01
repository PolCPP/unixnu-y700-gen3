// SPDX-License-Identifier: BSD-2-Clause-Patent
// The charge limit in a sleep on a computer: the battery driver's own lines (from its text) in a made-up tablet that sleeps, wakes by its timer, has its
// charger pulled and put in, loses messages and has clocks that go wrong. From ws/device:
//   sed -n '/^volatile uint32_t gOwnLimit/,/^volatile uint32_t gWoken/p' package/power/Tb321fuBattery.cpp | sed '$d' > /tmp/glue.inc
//   sed -n '/^        if (__atomic_exchange_n(&gWoken/,/^        if (mode==2) chargeGoing/p' package/power/Tb321fuBattery.cpp > /tmp/step.inc
//   clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I/tmp -Ipackage/power -o /tmp/chargewatch tests/chargewatch.cpp && /tmp/chargewatch
#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>
#include "Tb321fuBatteryGet.h"
#include "Tb321fuChargeLimit.h"
#ifndef BEFORE                                               // the driver as it was, for the comparison
#include "Tb321fuChargeWatch.h"
#define WATCH 1
#endif
static int bad, checks;
#define CHECK(x) do { ++checks; if (!(x)) { if (++bad < 25) std::printf("line %d (%s): %s   [%s]\n", __LINE__, scene.c_str(), #x, tell().c_str()); } } while (0)
static std::string scene;
static std::string tell();

// ---- the made-up tablet
struct World {
    double t = 0, charge = 3000000, full = 6300000;          // s, uAh
    double amps = 3, uses = 1, drain = 1.3;                  // the charger into a sleeping battery; what the tablet takes awake; % an hour asleep
    bool plug = true, flag = false, asleep = false, taper = false;
    double lose = 0, clock = 1, clockFrom = 0, timer = 1, firstRead = 0.3, dark = 12; double jump = 0; bool dead = false, atOnce = false;
    uint32_t sleeps = 0, look = 0, ended = 0; bool word = false;
    double most = 0, darkFor = 0; unsigned looks = 0, words = 0;
    std::vector<std::pair<double, std::function<void(World &)>>> events;   // in order of time
    std::string sent;
    std::mt19937 dice{7};
    double level() const { return charge / full * 100; }
    double into() const {
        if (!plug) return asleep ? -drain / 100 * full / 1e6 : -uses;
        if (flag || charge >= full) return 0;
        return (asleep ? amps : amps - uses) * (taper && level() > 80 ? std::max(0.1, (100 - level()) / 20) : 1);
    }
    void run(double seconds) { while (seconds > 0) { const double d = std::min(seconds, 5.0); charge = std::max(0.0, std::min(full, charge + into() * 1e6 * d / 3600)); t += d; seconds -= d; most = std::max(most, level()); } }
    bool due() const { return !events.empty() && events.front().first <= t; }
    void happen() { while (due()) { auto f = events.front().second; events.erase(events.begin()); f(*this); } }
    bool lost() { return dead || std::uniform_real_distribution<>(0, 1)(dice) < lose; }
};
static World *w;

// ---- what the driver's lines ask of the kernel
using event_t = void *;
static int guardWord, *guard = &guardWord;
static struct { int percent; Tb321fuBatteryReading last; } counts;
static unsigned mode = 2;
static volatile uint32_t gWoken;
static bool inThread;
static void worker();
enum { THREAD_UNINT, THREAD_AWAKENED };
#define THREAD_CONTINUE_NULL nullptr
#define NSEC_PER_MSEC 1000000ULL
static void thread_wakeup(event_t) {}
static void assert_wait_timeout(event_t, int, unsigned, uint64_t) {}
static int current_thread() { return 0; }
static void clear_wait(int, int) {}
static void thread_block(void *) {}
static void IOSimpleLockLock(int *) {}
static void IOSimpleLockUnlock(int *) {}
static uint64_t mach_absolute_time() { return uint64_t(w->t * 1e9); }
static void absolutetime_to_nanoseconds(uint64_t a, uint64_t *ns) { *ns = a; }
static uint64_t continuousMs() { const double t = w->t < w->clockFrom ? w->t : w->clockFrom + (w->t - w->clockFrom) * w->clock + w->jump; return uint64_t(std::max(0.0, t) * 1000) + 1000; }
static void IOSleep(unsigned ms) { w->run(ms / 1000.0); if (!inThread) worker(); }
enum { Gone = -2, Refused = -1, Silent = 0, Answered = 1 };
static int exchange(const uint8_t (&frame)[TbMessage], unsigned, unsigned index, int32_t *value) {
    if (!tb321fu_battery_may_send(frame, sizeof frame)) return Gone;
    if (w->lost()) { w->run(1); return Silent; }
    w->run(0.005);
    if (index == TbChargeSwitch) {
        const bool pause = !tb321fu_battery_word(frame + 20);
        w->flag = pause;
        char line[40]; std::snprintf(line, sizeof line, "%.0f:%c ", w->t, pause ? 'P' : 'C'); w->sent += line;
    }
    if (index == TbChargeState) *value = !w->flag;
    return Answered;
}
[[maybe_unused]] static uint32_t tb321fu_sleep_count() { return w->sleeps; }
[[maybe_unused]] static void tb321fu_sleep_look(uint32_t s, bool word) { w->look = s; w->word = word; }
[[maybe_unused]] static uint32_t tb321fu_sleep_looked() { return w->ended; }
[[maybe_unused]] static bool tb321fu_battery_cable() { return w->plug; }
static int quiet(const char *, ...) { return 0; }
namespace driver {
#define printf quiet
#include "glue.inc"
#undef printf
static unsigned epoch = 1;
static void start() {
    gOwnLimit = gMacLimit = gBypass = 0; gKeepAsleep = 1; gNews = gGoing = gGoingDone = 0; gGoingSince = 0; gOwed = 0; gNotices = true; gRules = {}; gSwitch = {}; gShown = {}; gWoken = 0; counts = {};
#ifdef WATCH
    gWatching = gScreen = 0; gWatch = {}; gLevel = {}; gPlanned = {};
#endif
}
static bool top() {                                          // the thread's loop up to the readings
#ifdef WATCH
#define printf quiet
#include "step.inc"
#undef printf
#else
    if (__atomic_exchange_n(&gWoken, 0u, __ATOMIC_SEQ_CST) && gSwitch.curious()) gSwitch.forget();
    if (mode == 2) chargeGoing(epoch);
#endif
    return true;
}
static void round() {
    Tb321fuBatteryReading r = {};
    if (!w->dead) {
        w->run(0.1);
        r.valid = (1u << TbFields) - 1;
        r.values[TbStatus] = w->plug ? w->flag ? 3 : 1 : 2; r.values[TbPresent] = 1; r.values[TbCapacity] = int(w->level() * 100); r.values[TbVoltage] = 3900000; r.values[TbOnline] = w->plug;
        r.values[TbChargeCounter] = int(w->charge); r.values[TbFullCap] = int(w->full); r.values[TbCurrent] = int(-w->into() * 1e6);
    }
    const int percent = tb321fu_battery_percent(&r);
    counts.last = r; counts.percent = percent;
    (void)chargeRound(r, percent, epoch);
}
}  // namespace driver
static void worker() { inThread = true; driver::top(); inThread = false; }
static std::string tell() { char s[300]; std::snprintf(s, sizeof s, "%.0f s, %.2f %%, most %.2f, cable %d, flag %d, looks %u, words %u, look %u, word %d, dark %.0f s", w->t, w->level(), w->most, w->plug, w->flag, w->looks, w->words, w->look, w->word, w->darkFor); return s; }

// Awake for so long, a round every nine seconds.
static void awake(double seconds, bool full = true) {
    inThread = true;
    const double end = w->t + seconds;
    double next = w->t + (full ? 0.2 : w->firstRead);
    while (w->t < end) {
        w->run(std::max(0.05, std::min({end - w->t, 1.0, std::max(0.0, next - w->t)})));
        w->happen();
        if (w->t >= next || (driver::gNews && w->t < end)) { driver::top(); driver::round(); next = w->t + 9; }
    }
    inThread = false;
}
// Into a sleep and through it, with looks, until so many seconds are over; then the button. press: also in the middle of the look so numbered.
static void sleep(double seconds, unsigned press = 0) {
    const double end = w->t + seconds;
    for (bool dark = false;; dark = true) {
        w->look = 12345;                                     // left as it was: seen below
        driver::chargeTell(tb321fu_charge::kSleeps, 3500);
#ifdef WATCH
        CHECK(!driver::chargeWatched() || driver::gGoingDone || w->lose || w->dead);   // the thread was waited for
#endif
        worker();
#ifndef WATCH
        w->look = 0;
#endif
        CHECK(w->look != 12345);
        w->run(1.5);                                         // the last way down
        w->asleep = true;
        ++w->sleeps;
        const double timer = w->look ? w->t + (w->atOnce ? 0 : w->look * w->timer) : 1e18;
        w->ended = 0;
        while (w->t < end && w->t < timer && !w->ended) {
            const double next = std::min({end, timer, w->events.empty() ? 1e18 : w->events.front().first});
            w->run(std::max(0.001, next - w->t));
            const bool before = w->plug;
            const size_t count = w->events.size();
            w->happen();
            if (w->word && (w->plug != before || (w->events.size() != count && w->plug == before))) { w->ended = 2; ++w->words; }   // any event is a word
        }
        if (!w->ended && w->t >= timer) { w->ended = 1; ++w->looks; }
        w->asleep = false;
        const bool full = !w->ended || w->t >= end;
        __atomic_store_n(&gWoken, 1u, __ATOMIC_SEQ_CST);
        driver::chargeTell(tb321fu_charge::kStays, 0);
#ifdef WATCH
        if (full) driver::gScreen = 1;
#endif
        if (full) return;
        const double from = w->t;
        if (press && w->looks == press) {
            awake(3, false);
#ifdef WATCH
            driver::gScreen = 1;
#endif
            return;
        }
        awake(w->dark, false);
        w->darkFor += w->t - from;
        (void)dark;
    }
}
struct Set { uint32_t limit = 80, way = 1; uint32_t mac = 0; bool bypass = false, keep = true; };
static World make(double level, double amps, bool plug = true) { World x; x.charge = x.full * level / 100; x.most = level; x.amps = amps; x.plug = plug; return x; }
static void begin(World &x, const Set &s, const char *name) {
    scene = name; w = &x; driver::start();
    driver::gOwnLimit = s.limit; driver::gMacLimit = s.mac; driver::gBypass = s.bypass; driver::gKeepAsleep = s.keep;
#ifdef WATCH
    driver::gWatching = s.way;
#endif
}
static void at(World &x, double t, std::function<void(World &)> f) { x.events.push_back({t, f}); }

#ifndef TRACE
using namespace tb321fu_charge;
constexpr double kH = 3600;
static void below() {
    for (double amps : {0.4, 0.8, 1.5, 3.0, 4.9}) for (double from : {15.0, 30.0, 52.0, 70.0, 77.0, 78.4, 79.2}) for (uint32_t limit : {80u, 95u}) for (bool taper : {false, true}) {
        World x = make(from, amps); x.taper = taper; begin(x, {limit}, "below the limit"); awake(30); sleep(20 * kH);
        CHECK(x.most <= limit + 0.6);
        if (amps * 18 / 6.3 * 100 / (taper ? 8 : 1) > limit) CHECK(x.level() > limit - 2.2 && x.flag);
        CHECK(x.looks <= 24); CHECK(x.darkFor <= 24 * 13);
        if (amps >= 1.5) CHECK(x.looks <= 14);
    }
}
static void aboveAndAt() {
    for (double from : {80.0, 81.0, 90.0}) for (bool plug : {true, false}) {
        World x = make(from, 3, plug); begin(x, {}, "at or above the limit"); awake(30); sleep(10 * kH);
        CHECK(x.most <= from + 0.1); CHECK(x.looks <= (plug ? 3u : 5u)); if (plug) CHECK(x.flag);
    }
    World x = make(100, 3); begin(x, {0}, "no limit"); awake(30); sleep(10 * kH); CHECK(x.looks == 0 && !x.flag);
}
static void plugs() {
    for (double amps : {1.5, 4.9}) for (double when : {30.0, 700.0, 2 * kH, 6 * kH}) {
        {   // well below: the word ends it, looks alone do so too, nothing is as before
            World x = make(50, amps, false); begin(x, {80, 2}, "plugged in asleep, word"); at(x, when, [](World &y) { y.plug = true; }); awake(20); sleep(16 * kH);
            CHECK(x.most <= 80.6 && x.level() > 78 && x.words <= 2);
            World v = make(50, amps, false); begin(v, {80, 1}, "plugged in asleep, looks only"); at(v, when, [](World &y) { y.plug = true; }); awake(20); sleep(9 * kH);
            CHECK(v.looks == 0 && !v.flag && v.level() > 60);
        }
        {   // so near that it need not charge: it does not, whatever is watched
            World x = make(78, amps, false); begin(x, {80, 2}, "plugged in asleep just below"); at(x, when, [](World &y) { y.plug = true; }); awake(20); sleep(9 * kH);
            CHECK(x.most <= 80.6 && x.level() > 68);
            World z = make(78, amps, false); begin(z, {80, 1}, "the same, looks only"); at(z, std::min(when, 3000.0), [](World &y) { y.plug = true; }); awake(20); sleep(9 * kH);
            CHECK(z.most <= 80.6 && z.level() > 76.5 && z.looks <= 6);
        }
        {   // pulled, and put in again after the battery went down: it charges by then, or soon
            World x = make(80, amps); begin(x, {80, 1}, "pulled and put in again"); at(x, 100, [](World &y) { y.plug = false; }); at(x, 100 + 20 * kH, [](World &y) { y.plug = true; });
            awake(30); sleep(19 * kH); CHECK(x.level() < 60); awake(1); sleep(6 * kH); CHECK(x.level() > 60);
        }
    }
    for (double drain : {1.3, 7.6}) {   // a pause that holds, a night and more without the charger: flat, and then it must charge without anybody
        World x = make(82, 3); x.drain = drain; begin(x, {80, 1}, "flat battery");
        const double flat = (82 - 12) / drain * kH; at(x, 60, [](World &y) { y.plug = false; }); at(x, flat, [](World &y) { y.plug = true; });
        awake(30); sleep(flat + 1 * kH); CHECK(x.level() > 20); CHECK(x.looks <= 12);
    }
    {   // on battery the usual price: nothing far below, few close to the limit
        for (double from : {30.0, 60.0, 74.0, 76.0, 80.0, 95.0}) { World x = make(from, 3, false); begin(x, {80, 2}, "a night on battery"); awake(20); sleep(9 * kH); CHECK(x.looks <= (from > 76 ? 4u : 1u)); }
    }
    {   // words without a cause: three and no more until the screen was on
        World x = make(40, 3, false); begin(x, {80, 2}, "stray words"); for (int n = 1; n < 400; ++n) at(x, 60 + n * 60, [](World &) {});
        awake(20); sleep(8 * kH); CHECK(x.words == 3); awake(30); sleep(kH); CHECK(x.words <= 6);
    }
}
static void faults() {
    struct { const char *name; std::function<void(World &)> set; double over; unsigned looks; } all[] = {
        {"clock stands", [](World &x) { x.clock = 0; x.clockFrom = 40; }, 0.8, 40}, {"clock twice as fast", [](World &x) { x.clock = 2; }, 3.5, 30},
        {"clock slow", [](World &x) { x.clock = 0.5; }, 0.8, 30}, {"clock a day ahead", [](World &x) { x.clockFrom = 500; x.jump = 86400; }, 1.5, 30},
        {"clock back", [](World &x) { x.clockFrom = 500; x.jump = -450; }, 1.5, 30}, {"timer a quarter late", [](World &x) { x.timer = 1.25; }, 5.5, 30},
        {"timer early", [](World &x) { x.timer = 0.3; }, 0.8, 60}, {"every timer at once", [](World &x) { x.atOnce = true; }, 100, 13},
        {"a third lost", [](World &x) { x.lose = 0.33; }, 1.5, 40}, {"macOS sleeps before the reading", [](World &x) { x.firstRead = 30; }, 100, 40},
        {"readings late", [](World &x) { x.firstRead = 6.5; x.dark = 10; }, 1.0, 30}};
    for (auto &f : all) for (double amps : {1.0, 4.9}) {
        World x = make(45, amps); f.set(x); begin(x, {}, f.name); awake(45); sleep(f.over == 100 ? kH : 12 * kH);
        CHECK(x.most <= 80 + f.over); CHECK(x.looks <= f.looks); if (f.over < 100) CHECK(x.level() > 70);
        x.lose = 0; x.dead = false; x.clock = 1; x.clockFrom = x.jump = 0; awake(60); CHECK(x.flag ? x.level() > 75.4 : x.level() < 80.6);   // awake all is as ever
    }
    {   // the link is dead from the start of the sleep: rare looks, no harm; back again it goes on
        World x = make(45, 3); begin(x, {}, "dead link"); awake(30); x.dead = true; sleep(10 * kH); CHECK(x.looks >= 5 && x.looks <= 28);
        x.dead = false; awake(80); CHECK(x.flag == (x.level() >= 79.5));
        World z = make(79, 3); begin(z, {}, "a pause that is not confirmed"); awake(20); z.dead = true; sleep(20); CHECK(z.look == 60);
        World y = make(80, 3); begin(y, {}, "dead link, resting"); awake(30); CHECK(y.flag); y.dead = true; sleep(10 * kH); CHECK(y.looks <= 28);
    }
}
static void people() {
    for (unsigned n : {1u, 2u}) {   // the button in the middle of a look
        World x = make(60, 3); begin(x, {}, "button in a look"); awake(30); sleep(9 * kH, n); CHECK(x.looks == n && !x.flag && x.t < 2 * kH); awake(40); CHECK(!x.flag || x.level() > 78.4);
        CHECK(driver::gWatch.looks == 0); sleep(9 * kH); CHECK(x.most <= 80.6 && x.level() > 78);
    }
    auto change = [](const char *name, double from, Set s, double when, std::function<void()> f, double least, double most) {
        World x = make(from, 3); begin(x, s, name); at(x, when, [f](World &) { f(); driver::chargeNews(); }); awake(30); awake(when > 30 ? when - 25 : 1); sleep(9 * kH); CHECK(x.most <= most && x.level() >= least);
    };
    change("limit down", 60, {80}, 40, [] { driver::gOwnLimit = 65; }, 63.8, 65.6);
    change("limit up", 70, {70}, 40, [] { driver::gOwnLimit = 90; }, 88.3, 90.6);
    change("limit off", 70, {70}, 40, [] { driver::gOwnLimit = 0; }, 99, 100);
    change("macOS's limit is lower", 60, {90, 1, 80}, 40, [] {}, 78.4, 80.6);
    change("own limit is lower", 60, {70, 1, 80}, 40, [] {}, 68.4, 70.6);
    {   // changed in the middle of the first look
        World x = make(60, 3); begin(x, {}, "limit changed in a look"); awake(30); sleep(9 * kH, 1); driver::gOwnLimit = 90; driver::chargeNews(); awake(5, false); sleep(9 * kH); CHECK(x.level() > 88.3 && x.most <= 90.6);
    }
    {   // keep asleep off, passthrough
        World x = make(60, 3); begin(x, {80, 2, 0, false, false}, "charge on in a sleep"); awake(30); sleep(5 * kH); CHECK(x.looks == 0 && x.level() > 99);
        World y = make(60, 3); begin(y, {0, 1, 0, true}, "passthrough"); awake(30); CHECK(y.flag); sleep(9 * kH); CHECK(y.flag && y.looks <= 3 && y.most < 60.2);
        World z = make(60, 3); begin(z, {80, 1, 0, true}, "passthrough and a limit"); awake(30); CHECK(z.flag); sleep(9 * kH); CHECK(z.flag && z.looks <= 3 && z.most < 60.2);
        World v = make(40, 3); begin(v, {0, 1, 0, true}, "passthrough, pulled, flat"); at(v, 50, [](World &q) { q.plug = false; }); at(v, 24 * kH, [](World &q) { q.plug = true; }); awake(30); sleep(26 * kH); CHECK(v.level() > 20);
    }
    {   // the end: charging on, the timer off
        World x = make(80, 3); begin(x, {}, "restart"); awake(30); CHECK(x.flag); driver::chargeTell(kEnds, 8000); worker(); CHECK(!x.flag && x.look == 0 && !x.word);
    }
    for (int v = -2; v < 20; ++v) CHECK(validWay(uint32_t(v)) == (v >= 0 && v <= 2));
}
static void anything() {   // nights by the dice: never past the limit by more than a look's fault, never left without charging
    std::mt19937 dice(3);
    auto pick = [&](double a, double b) { return std::uniform_real_distribution<>(a, b)(dice); };
    unsigned most = 0;
    for (int n = 0; n < 1500; ++n) {
        const uint32_t limit = uint32_t(pick(50, 95.99));
        World x = make(pick(5, 100), pick(0.3, 4.9), n % 3 != 0); const double from = x.level(); x.taper = n & 1; x.drain = pick(0.8, 8); x.firstRead = pick(0.1, 7); x.lose = n % 5 ? 0 : 0.1;
        begin(x, {limit, 2}, "by the dice");
        double t = 40;
        for (int k = int(pick(0, 6)); k-- > 0;) { t += pick(20, 5 * kH); at(x, t, [](World &y) { y.plug = !y.plug; }); }
        awake(30);
        const double level = std::max(from, x.level());
        sleep(pick(1, 20) * kH);
        CHECK(x.most <= std::max(level, double(limit)) + 1.2);
        most = std::max(most, x.looks);
        const bool low = x.level() < limit - 8;             // with the charger in, low, and nobody there: it charges before long
        if (low && !x.events.empty()) x.events.clear();
        if (low) { x.plug = true; awake(1); const double was = x.level(); sleep(5 * kH); CHECK(x.level() > was + 1); }
    }
    std::printf("by the dice: at most %u looks in a night\n", most);
}
static void prices() {
    std::printf("%-52s %6s %8s %9s\n", "a night of 9 hours, limit 80", "looks", "awake s", "most %");
    for (auto &c : {std::make_tuple("charger 3 A, from 40 %", 40.0, 3.0, true, 1u), {"computer's port 1.5 A, from 40 %", 40.0, 1.5, true, 1u}, {"charger 4.9 A, from 20 %", 20.0, 4.9, true, 1u}, {"charger, rests at 80 %", 80.0, 3.0, true, 1u},
                    {"battery from 60 %", 60.0, 3.0, false, 2u}, {"battery from 80 %", 80.0, 3.0, false, 2u}}) {
        World x = make(std::get<1>(c), std::get<2>(c), std::get<3>(c)); begin(x, {80, std::get<4>(c)}, std::get<0>(c)); awake(30); sleep(9 * kH);
        std::printf("%-52s %6u %8.0f %9.2f\n", std::get<0>(c), x.looks, x.darkFor, x.most);
    }
}
int main() {
    below(); aboveAndAt(); plugs(); faults(); people(); anything(); prices();
    std::printf("%d checks, %d bad\n", checks, bad);
    return bad != 0;
}
#else   // what is sent and when, over many nights, with nothing watched: the same text from the driver before and after
int main() {
    std::mt19937 dice(11);
    auto pick = [&](double a, double b) { return std::uniform_real_distribution<>(a, b)(dice); };
    for (int n = 0; n < 400; ++n) {
        World x = make(pick(5, 100), pick(0.3, 4.9), n % 3 != 0); x.lose = n % 4 ? 0 : 0.2;
        begin(x, {n % 5 ? uint32_t(pick(50, 95.99)) : 0u, 0, n % 7 ? 0u : 80u, n % 4 == 1, n % 6 != 0}, "as before");
        double t = 30;
        for (int k = 0; k < 6; ++k) { t += pick(10, 4000); at(x, t, [](World &y) { y.plug = !y.plug; }); }
        for (int k = 0; k < 4; ++k) { awake(pick(5, 200)); sleep(pick(20, 7200)); }
        if (n & 1) { driver::chargeTell(tb321fu_charge::kEnds, 8000); worker(); }
        std::printf("%d %s%.4f %d %d\n", n, x.sent.c_str(), x.level(), x.flag, x.look != 0 || x.word);
    }
}
#endif
