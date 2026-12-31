// SPDX-License-Identifier: BSD-2-Clause-Patent
// FingerBeat.h on the Mac: clang++ -std=c++20 -O1 -fsanitize=address,undefined tests/extras/fingerbeat-test.cpp && ./a.out
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../../package/input/FingerBeat.h"
using namespace fingerbeat;
static int bad;
#define CHECK(what, ...) do { if (!(what)) { ++bad; printf("WRONG line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

struct Result { double worst = 0, before = 0; unsigned empty = 0, doubled = 0, emptyBefore = 0, posts = 0; };
// A finger at even speed, a chip at `chip` reports a second beginning at `phase` with its looks 1 ms apart, a panel at 120: how even are the steps from one picture to the next?
static Result run(double chip, double phase, double jitter, double speed)
{
    Beat b; Result r; Sample out[2]; Sample one;
    double next = phase, last = -1, lastRaw = -1, raw = 0; const double panel = 1e6 / 120;
    double seen = 0;
    for (int k = 1; k < 2400; ++k) {
        const double t = 100000 + k * panel; int rawNew = 0;
        while (100000 + next < t) {
            const double real = 100000 + next, at = std::ceil((real + jitter * (rand() % 1000) / 1000) / 1000) * 1000;
            if (at >= t) break;
            Sample s = {uint64_t(at), 1, {{1, int(1000 + (real - 100000) * speed), 500}}};
            const unsigned n = b.report(s, out);
            for (unsigned i = 0; i < n; ++i) seen = out[i].at[0].x;
            raw = s.at[0].x; ++rawNew; next += 1e6 / chip;
        }
        int here = 0;
        if (b.tick(uint64_t(t), one)) { ++here; ++r.posts; seen = one.at[0].x; }
        if (k > 20) {
            r.empty += !here; r.emptyBefore += !rawNew; r.doubled += here > 1;
            r.worst = std::fmax(r.worst, std::fabs(seen - last - panel * speed)); r.before = std::fmax(r.before, std::fabs(raw - lastRaw - panel * speed));
        }
        last = seen, lastRaw = raw;
    }
    return r;
}

int main()
{
    const double speed = 0.01, step = 1e6 / 120 * speed;                 // 83 units a picture
    for (double chip : {118.0, 119.5, 120.0, 120.4, 121.0, 122.5}) for (double phase : {0.0, 2100.0, 4200.0, 8000.0}) {
        const Result r = run(chip, phase, 0, speed);
        CHECK(!r.empty && !r.doubled, "chip %.1f phase %.0f: %u pictures without a place", chip, phase, r.empty);
        CHECK(r.worst < 0.25 * step, "chip %.1f phase %.0f: a step off by %.1f of %.1f", chip, phase, r.worst, step);
        if (!phase) printf("chip %.1f a second: steps off by at most %.0f %% of a picture's way (as they come: %.0f %%, pictures without a new place %u of 2379, now %u)\n", chip, 100 * r.worst / step, 100 * r.before / step, r.emptyBefore, r.empty);
    }
    // the first touch, a second finger, and the end go on at once; the end from the true last place
    Beat b; Sample out[2], one;
    auto at = [](uint64_t us, unsigned n, int x) { Sample s = {us, n, {}}; for (unsigned i = 0; i < n; ++i) s.at[i] = {int(i) + 1, x + int(i) * 100, 7}; return s; };
    CHECK(!b.tick(1000, one), "nothing before a finger");
    CHECK(b.report(at(2000, 1, 10), out) == 1 && out[0].at[0].x == 10, "down at once");
    CHECK(!b.report(at(10000, 1, 90), out), "a move waits");
    CHECK(b.tick(11000, one) && one.at[0].x >= 10 && one.at[0].x <= 90, "between the two: %d", one.at[0].x);
    CHECK(b.report(at(12000, 0, 0), out) == 2 && out[0].at[0].x == 90 && !out[1].count, "up from the true place");
    CHECK(!b.tick(19000, one) && !b.waits(), "quiet after the end");
    CHECK(b.report(at(30000, 1, 5), out) == 1, "again"); b.tick(31000, one); b.report(at(38000, 1, 6), out);
    CHECK(b.report(at(39000, 2, 7), out) == 2 && out[1].count == 2, "a second finger at once");
    // a finger that rests stays where it is; one that stops never runs away more than half a report's way
    Beat c; c.tick(1000, one); int x = 0, most = 0;
    for (int k = 0; k < 40; ++k) { x = k < 20 ? k * 80 : 19 * 80; c.report(at(2000 + k * 8333, 1, x), out); if (c.tick(2500 + k * 8333, one)) most = one.at[0].x > most ? one.at[0].x : most; }
    CHECK(most <= 19 * 80 + 40, "ran on to %d", most); CHECK(one.at[0].x == 19 * 80, "rests at %d", one.at[0].x);
    // the panel stands still (no ticks): as they come
    CHECK(c.report(at(2000 + 40 * 8333 + 30000, 1, 5), out) >= 1, "no tick, no holding");
    // anything at random: never more than two, never an unknown finger, never out of the places seen by more than half a step
    srand(7); Beat d; uint64_t us = 1000; int low = 1 << 30, high = 0;
    for (int k = 0; k < 400000; ++k) {
        us += rand() % 9000;
        if (rand() % 2) { if (d.tick(us, one)) { CHECK(one.count <= kMost, "count"); for (unsigned i = 0; i < one.count; ++i) CHECK(one.at[i].x >= low - 16384 && one.at[i].x <= high + 16384, "place %d", one.at[i].x); } }
        else { Sample s = at(us, unsigned(rand() % 4), rand() % 32768); for (unsigned i = 0; i < s.count; ++i) low = s.at[i].x < low ? s.at[i].x : low, high = s.at[i].x > high ? s.at[i].x : high; const unsigned n = d.report(s, out); CHECK(n <= 2, "n"); if (n) CHECK(out[n - 1].count == s.count, "the newest last"); }
        if (bad > 5) break;
    }
    puts(bad ? "NOT all right" : "fingerbeat: all right"); return bad != 0;
}
