// SPDX-License-Identifier: BSD-2-Clause-Patent
// The charge limit and passthrough on a computer: the rules, the one switch against a made-up charger firmware that loses and refuses, the gate
// every message passes, and the SMC key of System Settings. From the root of the repository:
//   clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -o /tmp/charge tests/extras/charge-test.cpp && /tmp/charge
#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include "../../package/power/Tb321fuBatteryGet.h"
#include "../../package/power/Tb321fuChargeLimit.h"
#include "../../package/power/Tb321fuSmcKeys.h"
using namespace tb321fu_charge;
static int bad, checks;
#define CHECK(x) do { ++checks; if (!(x)) { if (++bad < 40) std::printf("line %d: %s\n", __LINE__, #x); } } while (0)

static Seen at(int percent, bool online = true) { return {true, online, percent}; }

static void rules() {
    for (uint32_t p = 0; p < 300; ++p) {
        CHECK(validOwn(p) == (p == 0 || (p >= 50 && p <= 95)));
        CHECK(validMacos(p) == (p == 0 || (p >= 50 && p <= 100)));
    }
    CHECK(inForce({0, 0, false, false}) == 0 && inForce({0, 100, false, false}) == 0);
    CHECK(inForce({80, 0, false, false}) == 80 && inForce({0, 80, false, false}) == 80 && inForce({80, 90, false, false}) == 80 && inForce({95, 85, false, false}) == 85);
    {   // off: never a pause
        Rules r;
        for (int p = 0; p <= 100; ++p) CHECK(r.decide({}, at(p), kStays) == kCharge);
    }
    for (uint32_t limit = kLimitLeast; limit <= kLimitMost; ++limit) {   // up to the limit, a rest, down five, and again
        Rules r;
        const Wishes w = {limit, 0, false, false};
        const int l = int(limit);
        for (int p = 1; p < l; ++p) CHECK(r.decide(w, at(p), kStays) == kCharge);
        for (int p = l; p > l - 5; --p) CHECK(r.decide(w, at(p), kStays) == kLimit);
        for (int p = l - 5; p < l; ++p) CHECK(r.decide(w, at(p), kStays) == kCharge);
        CHECK(r.decide(w, at(l), kStays) == kLimit);
        CHECK(r.decide(w, at(100), kStays) == kLimit);
    }
    {   // a limit that goes up charges at once, one that goes down holds; taken away it charges
        Rules r;
        CHECK(r.decide({80, 0, false, false}, at(80), kStays) == kLimit);
        CHECK(r.decide({90, 0, false, false}, at(80), kStays) == kCharge);
        CHECK(r.decide({90, 0, false, false}, at(88), kStays) == kCharge);
        CHECK(r.decide({90, 0, false, false}, at(90), kStays) == kLimit);
        CHECK(r.decide({93, 0, false, false}, at(90), kStays) == kCharge);         // also by less than the gap
        CHECK(r.decide({70, 0, false, false}, at(88), kStays) == kLimit);
        CHECK(r.decide({0, 0, false, false}, at(88), kStays) == kCharge);
        CHECK(r.decide({0, 80, false, false}, at(80), kStays) == kLimit);
        CHECK(r.decide({0, 100, false, false}, at(80), kStays) == kCharge);
    }
    {   // passthrough: above 20 only, down to 15
        Rules r;
        const Wishes w = {0, 0, true, false};
        for (int p = 1; p <= 20; ++p) CHECK(r.decide(w, at(p), kStays) == kCharge);
        for (int p = 21; p > 15; --p) CHECK(r.decide(w, at(p), kStays) == kBypass);
        for (int p = 15; p <= 20; ++p) CHECK(r.decide(w, at(p), kStays) == kCharge);
        CHECK(r.decide(w, at(21), kStays) == kBypass);
        CHECK(r.decide({0, 0, false, false}, at(21), kStays) == kCharge);
        CHECK(r.decide({80, 0, true, false}, at(85), kStays) == kLimit);           // both: macOS hears of the limit
        CHECK(r.decide({80, 0, true, false}, at(60), kStays) == kBypass);
    }
    for (int both = 0; both < 2; ++both) {   // what always charges: no cable, no reading twice, a sleep if so chosen, the end
        const Wishes w = {both ? 80u : 0u, 0, !both, false};
        auto held = [&] { Rules r; CHECK(r.decide(w, at(85), kStays) != kCharge); return r; };
        Rules r = held(); CHECK(r.decide(w, at(85, false), kStays) == kCharge);
        r = held(); Seen s = at(85); s.good = false;                              // one lost round is nothing, the second one charges
        CHECK(r.decide(w, s, kStays) != kCharge); CHECK(r.decide(w, at(85), kStays) != kCharge);
        CHECK(r.decide(w, s, kStays) != kCharge); CHECK(r.decide(w, s, kStays) == kCharge); CHECK(r.decide(w, s, kStays) == kCharge);
        CHECK(r.decide(w, at(85), kStays) != kCharge);
        r = held(); s.good = false; CHECK(r.decide({}, s, kStays) == kCharge);     // switched off counts at once, reading or not
        r = held(); CHECK(r.decide(w, {}, kSleeps) == kCharge); CHECK(r.decide(w, at(85), kSleeps) == kCharge); CHECK(r.decide(w, at(85), kStays) != kCharge);
        Wishes k = w; k.keepAsleep = true;
        r = held(); CHECK(r.decide(k, {}, kSleeps) != kCharge);
        CHECK(r.decide(k, {}, kEnds) == kCharge);                                  // the end is the end
        Rules fresh; CHECK(fresh.decide(k, at(85), kSleeps) == kCharge);           // nothing new begins on the way into a sleep
        // Asleep and awake again: what is read then counts, at once.
        r = held(); CHECK(r.decide(k, {}, kSleeps) != kCharge); CHECK(r.decide(k, at(85, false), kStays) == kCharge);
        r = held(); CHECK(r.decide(k, {}, kSleeps) != kCharge); CHECK(r.decide(k, at(14), kStays) == kCharge);
        r = held(); CHECK(r.decide(k, {}, kSleeps) != kCharge); CHECK(r.decide({}, at(85), kStays) == kCharge);
        r = held(); s.good = false;                                                // no reading right before the sleep: the last one counts
        CHECK(r.decide(k, s, kStays) != kCharge); CHECK(r.decide(k, {}, kSleeps) != kCharge);
        CHECK(r.decide(k, s, kStays) == kCharge); CHECK(r.decide(k, {}, kSleeps) == kCharge);
    }
    for (int p = 16; p <= 30; ++p) {   // into a sleep only from 20 % up; awake passthrough goes on down to 15
        Rules r;
        const Wishes w = {0, 0, true, true};
        CHECK(r.decide(w, at(31), kStays) == kBypass); CHECK(r.decide(w, at(p), kStays) == kBypass);
        CHECK(r.decide(w, {}, kSleeps) == (p < 20 ? kCharge : kBypass));
        CHECK(r.decide(w, at(p), kStays) == (p < 20 ? kCharge : kBypass));         // after the wake: ended is ended, up to 21 again
    }
}

// The charger's firmware: takes a request in, or not, looks at its flag every two seconds, and only with a charger.
struct Firmware {
    bool flag = false, does = false, online = true;      // paused as asked, paused as done
    double lose = 0, mute = 0, refuse = 0;
    std::mt19937 &dice;
    explicit Firmware(std::mt19937 &d) : dice(d) {}
    bool roll(double p) { return std::uniform_real_distribution<>(0, 1)(dice) < p; }
    int set(int value) {
        if (roll(lose)) return 0;
        if (roll(refuse)) return -1;
        flag = value == 0;
        return roll(mute) ? 0 : 1;
    }
    void tick() { does = online && flag; }
};

static void plain() {
    std::mt19937 dice(1);
    Switch s;
    CHECK(s.due(0) == 1);                                                          // the start: one "resume", then silence
    s.sending(1); CHECK(s.answered(1, 1, 0) == Switch::kSayCharging);
    for (uint64_t t = 0; t < 1000000; t += 1000) CHECK(s.due(t) == -1);
    CHECK(!s.curious());
    s.want(true); CHECK(s.due(5) == 0);
    s.sending(0); CHECK(s.answered(0, 1, 5) == Switch::kSayPaused); CHECK(s.due(6) == -1 && s.right() && s.curious());
    s.want(false); CHECK(s.due(7) == 1); s.sending(1); s.answered(1, 1, 7); CHECK(s.curious());
    s.applied(0, true, 8); CHECK(s.curious()); s.applied(1, true, 9); CHECK(!s.curious());
    {   // refused: five times two seconds apart, one word, then nothing until something is new
        Switch r; r.sending(1); r.answered(1, 1, 0); r.want(true);
        int sent = 0, said = 0;
        for (uint64_t t = 0; t < 3600000; t += 500) if (r.due(t) == 0) { r.sending(0); ++sent; said += r.answered(0, -1, t) == Switch::kSayGaveUp; }
        CHECK(sent == 5 && said == 1 && r.gaveUp);
        r.news(); CHECK(r.due(3600000) == 0);
        for (uint64_t t = 3600000; t < 7200000; t += 500) if (r.due(t) == 0) { r.sending(0); ++sent; said += r.answered(0, -1, t) == Switch::kSayGaveUp; }
        CHECK(sent == 10 && said == 1);
        // the pauses never got through, yet one might have: the resume goes on, rarely
        r.want(false); sent = 0;
        r.have = Switch::kUnknown;
        for (uint64_t t = 7200000; t < 10800000; t += 500) if (r.due(t) == 1) { r.sending(1); ++sent; r.answered(1, 0, t); }
        CHECK(sent >= 60 && sent <= 70);
        CHECK(r.due(20000000) == 1); r.sending(1); CHECK(r.answered(1, 1, 20000000) == Switch::kSayCharging);
    }
    {   // a firmware without this switch and nobody who wants it: five questions and no more
        Switch r; int sent = 0;
        for (uint64_t t = 0; t < 86400000; t += 1000) if (r.due(t) >= 0) { r.sending(1); ++sent; r.answered(1, -1, t); }
        CHECK(sent == 5);
    }
    {   // it says yes and does not do it (Lenovo's own battery protection decides, say)
        Switch r; int sent = 0, said = 0; r.want(true);
        for (uint64_t t = 0; t < 3600000; t += 10000) {
            if (r.due(t) == 0) { r.sending(0); ++sent; r.answered(0, 1, t); }
            else if (r.curious()) said += r.applied(1, true, t) == Switch::kSayGaveUp;
        }
        CHECK(said == 1 && sent >= 3 && sent <= 5);
    }
    {   // a late answer to an old request is taken for the new one's: what the firmware does tells
        Switch r; r.want(true); r.sending(0); r.answered(0, 1, 0);
        r.want(false); r.sending(1); r.answered(1, 1, 10);                         // in truth lost
        for (uint64_t t = 1000; t < 15000; t += 1000) { r.applied(0, true, t); CHECK(r.due(t) == -1); }   // it may need its two seconds
        r.applied(0, true, 15010);
        CHECK(r.due(15010) == 1);
    }
}

static void chance() {
    unsigned long steps = 0, requests = 0, pauses = 0;
    for (unsigned seed = 0; seed < 4000; ++seed) {
        std::mt19937 dice(seed);
        auto roll = [&](double p) { return std::uniform_real_distribution<>(0, 1)(dice) < p; };
        auto pick = [&](int a, int b) { return std::uniform_int_distribution<>(a, b)(dice); };
        Firmware f(dice);
        Rules rules; Switch s;
        Wishes w = {0, 0, false, true};
        f.lose = pick(0, 4) * 0.1; f.mute = pick(0, 4) * 0.1; f.refuse = pick(0, 4) * 0.1;
        int percent10 = pick(0, 1000), blind = 0;
        Going going = kStays;
        uint64_t now = 1;
        for (int step = 0; step < 700; ++step, ++steps) {
            const bool calm = step >= 600;                                         // at the end nothing happens any more: everything must be right
            if (calm) { f.lose = f.mute = f.refuse = 0; going = kStays; }
            else {
                if (roll(0.02)) { const int l = pick(44, 95); w.own = l < 50 ? 0 : uint32_t(l); s.news(); }
                if (roll(0.02)) { const int l = pick(44, 100); w.macos = l < 50 ? 0 : uint32_t(l); s.news(); }
                if (roll(0.02)) { w.bypass = !w.bypass; s.news(); }
                if (roll(0.01)) w.keepAsleep = !w.keepAsleep;
                if (roll(0.03)) { f.online = !f.online; s.news(); }
                if (roll(0.02)) going = going == kStays ? kSleeps : kStays;
                if (going == kStays && roll(0.01)) s.forget();                     // a wake, or the link
                if (roll(0.003)) { f.flag = f.does = false; s.forget(); }          // the firmware starts again
            }
            now += 2000 + 1000 * uint64_t(pick(0, 8));
            f.tick();
            percent10 += !f.online ? -pick(0, 12) : f.does ? pick(-1, 0) : pick(0, 10);
            percent10 = percent10 < 0 ? 0 : percent10 > 1000 ? 1000 : percent10;
            Seen seen = at((percent10 + 5) / 10, f.online);
            if (!calm && roll(0.05)) seen.good = false;
            blind = seen.good ? 0 : blind + 1;
            const Hold before = rules.hold();
            const Hold hold = rules.decide(w, seen, going);
            if (going == kStays && blind == 1 && inForce(w) && before == kLimit) CHECK(hold == kLimit);
            if (seen.good && going == kStays) {
                if (!seen.online || (!inForce(w) && !w.bypass)) CHECK(hold == kCharge);
                if (hold == kLimit) CHECK(inForce(w) && seen.percent > int(inForce(w)) - kLimitGap);
                if (hold == kBypass) CHECK(w.bypass && seen.percent > kBypassUntil);
                if (inForce(w) && seen.online && seen.percent >= int(inForce(w))) CHECK(hold == kLimit);
            }
            if (going == kSleeps) CHECK(hold == (w.keepAsleep && rules.last >= 20 ? rules.hold() : kCharge));
            if (going == kSleeps && (!w.keepAsleep || rules.last < 20)) CHECK(hold == kCharge);
            s.want(hold != kCharge);
            const int value = s.due(now);
            if (value >= 0) {
                ++requests; pauses += value == 0;
                CHECK(value == (hold == kCharge ? 1 : 0));
                uint8_t frame[TbMessage];
                CHECK(tb321fu_battery_ask(frame, TbChargeSwitch, uint32_t(value)) == TbMessage && tb321fu_battery_may_send(frame, TbMessage));
                s.sending(value);
                const int result = f.set(value);
                s.answered(value, result, now);
                CHECK((s.have == Switch::kPaused) <= (value == 0) || result < 0);
                if (f.flag) CHECK(s.mayPause);                                     // a pause that may be in force is never forgotten
            } else if (s.curious()) s.applied(roll(calm ? 0 : 0.1) ? -1 : f.does ? 0 : 1, f.online, now);
            if (f.flag && f.online) CHECK(s.mayPause || s.have != Switch::kCharging);
        }
        f.tick();
        const bool paused = rules.hold() != kCharge;
        CHECK(f.flag == paused || (paused && s.gaveUp));
        CHECK(paused || !f.flag);                                                  // wanted on: it is on, whatever went wrong before
    }
    std::printf("chance: %lu steps, %lu requests, %lu of them pauses\n", steps, requests, pauses);
}

static void gate() {
    uint8_t f[TbMessage];
    auto put = [&](unsigned i, uint32_t v) { for (int k = 0; k < 4; ++k) f[4 * i + k] = uint8_t(v >> 8 * k); };
    unsigned open = 0;
    for (uint32_t kind = 0; kind < 0x140; ++kind) for (uint32_t property = 0; property < 0x140; ++property) for (uint32_t value : {0u, 1u, 2u, 3u, 80u, 0x80000000u, 0xffffffffu}) {
        put(0, TbBatteryOwner); put(1, 1); put(2, kind); put(3, 0); put(4, property); put(5, value);
        const bool question = (kind == 0x30 || kind == 0x32) && value == 0, state = kind == 0x60 && property == 0x1c && value == 0;
        const bool the = kind == 0x61 && property == 0x1c && value <= 1;
        const bool may = tb321fu_battery_may_send(f, TbMessage);
        CHECK(may == (question || state || the));
        if (may && !question) ++open;
        if (may) { put(0, UINT32_C(32779)); CHECK(!tb321fu_battery_may_send(f, TbMessage)); put(0, TbBatteryOwner); put(3, 1); CHECK(!tb321fu_battery_may_send(f, TbMessage)); CHECK(!tb321fu_battery_may_send(f, 20)); }
    }
    CHECK(open == 3);
    for (unsigned i = 0; i < 64; ++i) for (uint32_t value = 0; value < 4; ++value) {
        const unsigned n = tb321fu_battery_ask(f, i, value);
        CHECK((n == TbMessage) == ((i < TbFields && !value) || (i == TbChargeState && !value) || (i == TbChargeSwitch && value <= 1)));
    }
    CHECK(tb321fu_battery_ask(f, TbChargeSwitch, 0) && f[8] == 0x61 && f[16] == 0x1c && f[20] == 0);
    for (unsigned i = 0; i < 20; ++i) CHECK((tb321fu_battery_get(f, i) == TbMessage) == (i < TbFields));
    // answers: {owner, 1, kind, property, value, status}
    int32_t v = -7;
    put(0, TbBatteryOwner); put(1, 1); put(2, 0x61); put(3, 0x1c); put(4, 1); put(5, 0);
    CHECK(tb321fu_battery_answer(&v, TbChargeSwitch, f, 24) == 1 && v == 1);
    CHECK(tb321fu_battery_answer(&v, TbChargeState, f, 24) == 0 && tb321fu_battery_answer(&v, TbFields, f, 24) == 0 && tb321fu_battery_answer(&v, 99, f, 24) == 0);
    for (unsigned i = 0; i < TbFields; ++i) CHECK(tb321fu_battery_answer(&v, i, f, 24) == 0);
    put(5, 5); CHECK(tb321fu_battery_answer(&v, TbChargeSwitch, f, 24) == -1 && tb321fu_battery_answer(&v, TbChargeSwitch, f, 23) == 0);
    Tb321fuBatteryReading r = {};
    put(2, 0x30); put(3, 4); put(4, 8765); put(5, 0);
    CHECK(tb321fu_battery_receive(&r, TbCapacity, f, 24) == 1 && r.values[TbCapacity] == 8765 && r.valid == 1u << TbCapacity);
    CHECK(tb321fu_battery_receive(&r, TbChargeState, f, 24) == 0 && tb321fu_battery_receive(&r, TbVoltage, f, 24) == 0);
}

static void smc() {
    using namespace tb321fu_smc;
    CHECK(mayOpen(1, false, false) && mayOpen(0, true, false) && mayOpen(0, false, true) && !mayOpen(0, false, false) && !mayOpen(2, true, true));
    uint8_t in[168] = {}, out[168];
    uint32_t limit = 0;
    auto ask = [&](uint32_t key, uint8_t command, uint32_t size, uint8_t a, uint8_t b, bool may, size_t bytes = 80) {
        std::memset(in, 0, sizeof in); std::memset(out, 0xee, sizeof out);
        put(in + kAtKey, key); put(in + kAtSize, size); in[kAtCommand] = command; in[kAtData] = a; in[kAtData + 1] = b;
        return call(in, bytes, out, bytes, limit, may);
    };
    CHECK(ask(kChargeLimit, kDescribe, 0, 0, 0, false) == kAnswered && out[kAtResult] == kOk && word(out + kAtSize) == 2);
    CHECK(ask(kChargeLimit, kWrite, 2, 80, 6, false) == kAnswered && out[kAtResult] == kNotWritable && limit == 0);
    CHECK(ask(kChargeLimit, kWrite, 2, 80, 6, true) == kWritten && out[kAtResult] == kOk && limit == (80u | 6u << 8));
    CHECK(ask(kChargeLimit, kWrite, 1, 90, 0, true) == kAnswered && out[kAtResult] == kWrongSize && limit == (80u | 6u << 8));
    for (unsigned p = 0; p < 256; ++p) {
        limit = 77;
        const bool good = p == 0 || (p >= 50 && p <= 100);
        CHECK(ask(kChargeLimit, kWrite, 2, uint8_t(p), 0, true) == (good ? kWritten : kAnswered) && limit == (good ? p : 77));
        CHECK(out[kAtResult] == (good ? kOk : kBadValue));
    }
    limit = 85 | 2 << 8;
    CHECK(ask(kChargeLimit, kRead, 2, 0, 0, false, 168) == kAnswered && out[kAtData] == 85 && out[kAtData + 1] == 2 && out[kAtData + 2] == 0);
    CHECK(ask(code("MSHP"), kRead, 1, 0, 0, true) == kAnswered && out[kAtResult] == kNoKey && out[kAtData] == 0);
    CHECK(ask(code("MSHP"), kWrite, 1, 1, 0, true) == kAnswered && out[kAtResult] == kNoKey && limit == (85u | 2u << 8));
    CHECK(ask(0, kKeyAt, 0, 0, 0, true) == kAnswered && out[kAtResult] == kNoIndex);
    CHECK(ask(kChargeLimit, 77, 2, 60, 0, true) == kAnswered && out[kAtResult] == kBadCommand && limit == (85u | 2u << 8));
    CHECK(call(nullptr, 80, out, 80, limit, true) == kNotACall && call(in, 49, out, 80, limit, true) == kNotACall && call(in, 80, out, 49, limit, true) == kNotACall && call(in, 80, out, 0x201, limit, true) == kNotACall);
    std::mt19937 dice(3);
    for (int n = 0; n < 200000; ++n) {                                             // anything at all: only a whole, allowed write changes the limit
        const uint32_t was = limit;
        for (auto &b : in) b = uint8_t(dice());
        if (n & 1) { put(in, kChargeLimit); in[kAtCommand] = uint8_t(dice() % 12); put(in + kAtSize, dice() % 4); }
        const bool may = dice() & 1;
        const size_t a = dice() % 169, b = dice() % 169;
        const Done done = call(in, a, n & 2 ? in : out, n & 2 ? a : b, limit, may);
        if (done != kWritten) CHECK(limit == was); else CHECK(may && validMacos(limit & 0xff));
    }
}

int main() {
    rules(); plain(); chance(); gate(); smc();
    std::printf("%s: %d checks, %d wrong\n", bad ? "FAILED" : "PASS", checks, bad);
    return bad != 0;
}
