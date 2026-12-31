// SPDX-License-Identifier: BSD-2-Clause-Patent
// GpuCurve.h against pretended graphics: clang++ -std=c++17 -Wall -Wextra -o /tmp/gpucurve tests/extras/gpucurve-test.cpp && /tmp/gpucurve
// The same load runs once at 903 MHz all the time and once with the curve; what counts is how much later the pictures get ready. The times a wake-up and a
// change take are ASSUMED here (kWake, kAnswer, kStill): the tablet's own come from debug.tb321fu_curve_test.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
#include "../../package/gpu/GpuCurve.h"
using namespace gpu_curve;
static double kWake = 100, kAnswer = 300, kStill = 50;          // us: event to thread, vote to new clock, standstill at a change
struct Job { double at, us; bool picture; double due = 0; };    // us: work at 903 MHz; due: from when on a picture is late
struct Result {
    std::vector<double> ready;                                  // each job's time from handing over to the end
    double share[kRows] = {}, total = 0;
    unsigned ups = 0, downs = 0, looks = 0, late = 0, downBusy = 0, belowMoving = 0;
    std::vector<std::pair<double, uint32_t>> steps;
};
struct Setup { uint32_t mode = kGentle, low = 5, cap = 12; bool lit = true; std::vector<double> fingers; std::function<bool(double)> full; std::function<uint32_t(double)> heat; };

static Result run(const std::vector<Job> &jobs, const Setup &s, double end)
{
    Result r;
    Policy policy;
    r.ready.assign(jobs.size(), 0);
    double left = 0, still = 0, busy = 0, vote = -1, wake = -1, again = -1, input = 0, lastJob = 0;
    uint32_t row = s.mode < kGentle ? kTop : kTop, asked = row, count = 0, pictures = 0;
    size_t next = 0, now = 0, finger = 0;
    bool armed = false, fullWas = false;
    const double dt = 10;
    if (s.mode >= kGentle) wake = 0;
    for (double t = 0; t < end; t += dt) {
        bool event = false;
        while (next < jobs.size() && jobs[next].at <= t) { ++next, ++count; lastJob = t; event = true; }
        while (finger < s.fingers.size() && s.fingers[finger] <= t) { ++finger; input = t ? t : 1; event = true; }
        const bool full = s.full && s.full(t);
        if (full != fullWas) fullWas = full, event = true;
        const uint32_t cap = s.heat ? s.heat(t) : s.cap;
        if (cap < row) event = true;
        if (event && s.mode >= kGentle && (armed || cap < row || full) && wake < 0 && vote < 0) wake = t + kWake;
        if (again >= 0 && t >= again && wake < 0 && vote < 0) wake = t, again = -1;
        if (vote >= 0 && t >= vote) {
            (asked > row ? r.ups : r.downs)++;
                        row = asked, vote = -1, still = kStill;
            r.steps.push_back({t, row});
            wake = t;                                           // the thread looks again right away
        }
        if (wake >= 0 && t >= wake && vote < 0) {
            wake = -1;
            const Look look = {uint64_t(t + 1), uint64_t(input), uint64_t(lastJob), uint64_t(busy), count, pictures, row, cap, s.low, now < next, s.lit, full};
            const Answer a = policy.next(look, s.mode);
            ++r.looks;
            if (a.row < row && look.running && row <= cap) ++r.downBusy;
            if (a.row != row) asked = a.row, vote = t + kAnswer, again = -1;
            else again = a.us ? t + double(a.us) : -1;
            armed = a.row < std::min(cap, kTop);
        }
        // The graphics.
        double have = dt;
        if (still > 0) { const double d = std::min(still, have); still -= d, have -= d; }
        while (now < next) {
            if (left <= 0) left = jobs[now].us;
            const double speed = double(kMhz[row]) / kMhz[kTop], need = left / speed;
            if (need > have) { left -= have * speed; busy += have; break; }
            have -= need, busy += need, left = 0;
            r.ready[now] = t + dt - have - jobs[now].at;
            if (jobs[now].picture) ++pictures;
            if (jobs[now].due && t + dt - have > jobs[now].due) ++r.late;
            ++now;
        }
        r.share[row] += dt, r.total += dt;
    }
    return r;
}
static int bad;
static void check(bool good, const char *what) { if (!good) { ++bad; printf("   WRONG: %s\n", what); } }
struct Pair { Result fixed, curve; double worst, mean; double low; };
static Pair both(const char *name, const std::vector<Job> &jobs, Setup s, double end)
{
    Setup f = s; f.mode = kMeasure;
    Pair p{run(jobs, f, end), run(jobs, s, end), 0, 0, 0};
    unsigned n = 0;
    for (size_t i = 0; i < jobs.size(); ++i) {
        const double later = p.curve.ready[i] - p.fixed.ready[i];
        p.worst = std::max(p.worst, later), p.mean += later, ++n;
    }
    p.mean /= n ? n : 1;
    for (unsigned r = 1; r < kTop; ++r) p.low += p.curve.share[r];
    p.low = 100 * p.low / p.curve.total;
    printf("%-46s %s: later by %6.0f us at worst, %5.1f on average; late %u against %u; %5.1f %% of the time slower; up %u down %u, %u looks\n", name, s.mode == kSaving ? "saving" : "gentle", p.worst, p.mean,
           p.curve.late, p.fixed.late, p.low, p.curve.ups, p.curve.downs, p.curve.looks);
    check(!p.curve.downBusy, "came down while a job ran");
    for (size_t i = 1; i < p.curve.steps.size(); ++i)           // several steps down in one go, or too close together
        if (p.curve.steps[i].second < p.curve.steps[i - 1].second && p.curve.steps[i].first - p.curve.steps[i - 1].first < 15000 && !s.heat) { check(false, "two steps down within 15 ms"); break; }
    return p;
}
static std::vector<Job> stream(double from, double to, double period, double us, double heavy = 0, unsigned every = 0)
{
    std::vector<Job> jobs; unsigned n = 0;
    for (double t = from; t < to; t += period) jobs.push_back({t, every && ++n % every == 0 ? heavy : us, true, t + 6500});
    return jobs;
}
static std::vector<double> touches(double from, double to) { std::vector<double> v; for (double t = from; t < to; t += 8333) v.push_back(t); return v; }
static double S(double s) { return s * 1e6; }

int main(int argc, char **argv)
{
    if (argc > 3) kWake = atof(argv[1]), kAnswer = atof(argv[2]), kStill = atof(argv[3]);
    printf("assumed: thread awake after %.0f us, clock changed after %.0f us, standstill %.0f us\n", kWake, kAnswer, kStill);
    for (uint32_t mode : {uint32_t(kGentle), uint32_t(kSaving)}) {
        Setup s; s.mode = mode;
        const unsigned slack = mode == kSaving;                 // the price of the third mode: one picture when a load without a finger begins
        // One picture in ten seconds, as this tablet's desktop does.
        Pair p = both("idle desktop, a picture every 10 s", stream(S(2), S(60), S(10), 1160), s, S(60));
        check(p.low > 90, "does not rest at idle"); check(p.worst < 2000, "a lone picture suffers");
        check(p.curve.looks < 200, "an idle desktop costs too many looks");
        // Scrolling: the finger is seen 4 ms before its first picture, 3 s after rest; the list runs on for 2 s.
        s.fingers = touches(S(3) - 4000, S(8));
        p = both("120 Hz scrolling after rest, runs on 2 s", stream(S(3), S(10), 8333, 2500, 4200, 9), s, S(13));
        check(p.worst < 10, "scrolling differs from the fixed speed"); check(p.curve.ups == 1, "changes while scrolling");
        // The first movement after 1, 5 and 30 s.
        for (double rest : {1.0, 5.0, 30.0}) {
            s.fingers = touches(S(1), S(2)); auto more = touches(S(2 + rest) - 4000, S(3 + rest)); s.fingers.insert(s.fingers.end(), more.begin(), more.end());
            auto jobs = stream(S(1), S(2), 8333, 2500), later = stream(S(2 + rest), S(3 + rest), 8333, 2500); jobs.insert(jobs.end(), later.begin(), later.end());
            char name[60]; snprintf(name, sizeof name, "first movement after %.0f s of rest", rest);
            p = both(name, jobs, s, S(5 + rest)); check(p.worst < 1500, "the first picture suffers"); check(p.curve.late <= p.fixed.late, "late pictures");
        }
        s.fingers.clear();
        // The same by a mouse nobody tells us about: the job itself is the first sign.
        p = both("movement without a finger after 5 s", stream(S(5), S(8), 8333, 2500, 4200, 9), s, S(10));
        check(p.worst < (mode == kGentle ? 300 : 1400), "the first picture suffers"); check(p.curve.late <= p.fixed.late, "late pictures");
        // Mission Control, windows opening: heavy pictures at once.
        p = both("heavy pictures at once after 5 s", stream(S(5), S(6), 8333, 5500), s, S(10));
        check(p.worst < (mode == kGentle ? 300 : 1400), "the first picture suffers"); check(p.curve.late <= p.fixed.late + slack, "late pictures");
        p = both("a single heavy picture (20 ms) after rest", {{S(5), 20000, true, 0}}, s, S(8)); check(p.worst < (mode == kGentle ? 600 : 3000), "too slow");
        // Compute: one job of a second, a hundred short ones with somebody waiting for each.
        p = both("one job of 1 s", {{S(5), S(1), false, 0}}, s, S(9)); check(p.worst < 3500, "a long job suffers");
        std::vector<Job> small; for (int i = 0; i < 1000; ++i) small.push_back({S(5) + i * 1500.0, 400, false, 0});
        p = both("1000 small jobs in a row, no pictures", small, s, S(9)); check(p.worst < 1000 && p.mean < 20, "small jobs suffer");
        std::vector<Job> now; for (int i = 0; i < 40; ++i) now.push_back({S(5) + i * 300000.0, 400, false, 0});
        p = both("small jobs, one each 0.3 s", now, s, S(18)); check(p.curve.ups <= 6, "swings");
        // A blinking cursor.
        p = both("cursor blinks twice a second for 30 s", stream(S(3), S(33), 500000, 1160), s, S(35)); check(p.curve.ups <= 6, "swings");
        // Pictures nobody touches: light and heavy ones.
        p = both("60 Hz video, light", stream(S(5), S(35), 16667, 1160), s, S(37)); check(p.curve.late == 0, "late pictures"); check(p.curve.ups <= 5, "swings");
        if (mode == kSaving) check(p.low > 50, "does not slow down for a video");
        p = both("60 Hz video, every 30th picture 5 ms", stream(S(5), S(35), 16667, 1160, 5000, 30), s, S(37)); check(p.curve.late <= p.fixed.late + slack, "late pictures"); check(p.curve.ups <= 6, "swings");
        p = both("120 Hz without a finger, 2.5 ms each", stream(S(5), S(25), 8333, 2500), s, S(27)); check(p.curve.late == 0, "late pictures");
        p = both("everything at once, one job after another for 20 s", std::vector<Job>(1, {S(1), S(20), false, 0}), s, S(23)); check(p.curve.ups <= 1, "changes under full load");
        // Full performance on request, heat, a dark panel.
        s.full = [](double t) { return t > S(5) && t < S(15); };
        p = both("full performance held for 10 s", stream(S(6), S(14), S(1), 1160), s, S(20)); check(p.worst < 10, "not full"); check(p.low > 30, "never let go"); s.full = nullptr;
        s.heat = [](double t) { return t > S(6) && t < S(8) ? 8u : 12u; };
        const Result h = run(stream(S(5), S(10), 8333, 7000), s, S(12)); uint32_t was = 0, most = 0; for (auto &c : h.steps) { if (c.first < S(6.01)) was = c.second; else if (c.first < S(8)) most = std::max(most, c.second); }
        check(was == 8 && most <= 8, "the heat limit does not hold"); check(std::any_of(h.steps.begin(), h.steps.end(), [](auto &c) { return c.first > S(8) && c.second == 12; }), "does not come back after the heat"); s.heat = nullptr;
        s.lit = false; const Result d = run({}, s, S(5)); check(!d.steps.empty() && d.steps.back().second == kLowest, "a dark panel does not rest lowest"); s.lit = true;
        // Made-up weather: any mix, 200 times. Never down under a job, no swinging without end, back at the top under load.
        srand(7); unsigned mostUps = 0;
        for (int n = 0; n < 200; ++n) {
            std::vector<Job> jobs; double t = 100000;
            while (t < S(12)) {
                const int kind = rand() % 4; const double until = t + rand() % 1500000, period = kind == 0 ? 8333 : kind == 1 ? 16667 : 1000 + rand() % 200000, us = 200 + rand() % 6000;
                if (kind == 3) t = until; else for (; t < until; t += std::max(period, us)) jobs.push_back({t, us, kind < 2, 0});
            }
            s.low = 2 + rand() % 6; const Result r = run(jobs, s, S(20));
            if (r.downBusy) { check(false, "random: down under a job"); break; }
            mostUps = std::max(mostUps, r.ups);
            if (r.ups > 40) { check(false, "random: swings"); break; }
            if (r.steps.empty() || r.steps.back().second > s.low) { check(false, "random: no rest at the end"); break; }
        }
        s.low = 5; printf("200 random mixes of 12 s: at most %u ways up\n", mostUps);
    }
    {   // After a sleep the graphics are at the first step: up to the one for rest even if nothing happens, and to the top with the first job.
        Policy p; Look l = {}; l.us = 1000000, l.row = 1, l.cap = 12, l.low = 5, l.lit = true;
        Answer a = p.next(l, kGentle); for (int n = 0; n < 5 && a.row == 1 && a.us; ++n) l.us += a.us, a = p.next(l, kGentle);
        check(a.row == 5, "stays where the sleep left it"); l.row = 5, l.us += 1000000, l.jobs = 1, l.job = l.us - 100; check(p.next(l, kGentle).row == 12, "the first job after a sleep");
    }
    printf(bad ? "%d WRONG\n" : "all right\n", bad);
    return bad != 0;
}
