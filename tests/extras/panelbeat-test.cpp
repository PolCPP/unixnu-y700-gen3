// SPDX-License-Identifier: BSD-2-Clause-Patent
// PanelBeat.h with made-up panels: clang++ -std=c++20 -O1 -fsanitize=address,undefined tests/extras/panelbeat-test.cpp && ./a.out [a recording of late.c]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include "../../package/power/PanelBeat.h"
static int bad;
static void panel(double hz, double busy, const char *what)
{
    std::mt19937 r(7);
    std::uniform_real_distribution<double> u(0, 1);
    panel_beat::Clock c;
    c.rate(120);
    const double T = 1e9 / hz, first = 5e9 + 1234567;
    double worst = 0, early = 0, sum = 0;
    unsigned n = 0;
    uint64_t pause = 0;
    for (uint64_t k = 0; k < 40000; ++k) {
        if (pause) { --pause; continue; }
        if (u(r) < 0.0004) pause = uint64_t(u(r) * 1500);      // up to 12 s without a picture
        if (u(r) > busy) continue;
        const double edge = first + double(k) * T;
        c.seen(uint64_t(edge + u(r) * 470000));                 // seen up to 0.47 ms late
        c.seen(uint64_t(edge - T));                             // an old one again
        if (k < 1000) continue;
        const uint64_t now = uint64_t(edge + 3e6), next = c.after(now);
        const double off = double(next) - (edge + T);
        bad += next <= now;
        worst = std::fmax(worst, off), early = std::fmin(early, off), sum += off, ++n;
    }
    const bool good = early > -200000 && worst < 600000 && std::fabs(double(c.period()) - T) < 3000;
    bad += !good;
    printf("%-34s tick %+.0f us after the edge on average, %+.0f to %+.0f, length off by %.2f us %s\n", what, sum / n / 1000, early / 1000, worst / 1000, (double(c.period()) - T) / 1000, good ? "" : "WRONG");
}
int main(int n, char **v)
{
    panel(120.0, 1, "120.00 Hz, every picture");
    panel(119.9996, .7, "119.9996 Hz, 7 of 10 pictures");
    panel(119.39, .9, "119.39 Hz");
    panel(120.7, .5, "120.70 Hz, every second picture");
    {
        panel_beat::Clock c;
        bad += c.after(5) != 0 || c.runs();
        c.rate(120);
        bad += c.after(1000) <= 1000 || c.runs();
        c.seen(0);
        bad += c.runs();
        c.seen(9000000000ull);
        bad += !c.runs() || c.after(9000000001ull) != 9008333333ull || c.after(8999999999ull) != 9000000000ull;
    }
    if (n > 1) {                                                // the pictures of a real recording: is the next one where the clock says?
        FILE *f = fopen(v[1], "r");
        char l[400];
        panel_beat::Clock c;
        c.rate(120);
        unsigned long long k, a, b, s, before = 0;
        std::vector<double> off;
        while (f && fgets(l, sizeof l, f)) if (sscanf(l, "P %llu %llu %llu %llu", &k, &a, &b, &s) == 4 && s) {
            if (before && s - before < 100000 && off.size() < 100000) off.push_back(double(int64_t(s * 1000 - c.after(s * 1000 - 4000000))) / 1000);
            c.seen(s * 1000);
            before = s;
        }
        unsigned in = 0;
        for (double x : off) in += x > -350 && x < 600;
        printf("recording: %zu pictures, %u of them seen -0.35 to +0.6 ms from the tick, length %.2f us\n", off.size(), in, double(c.period()) / 1000);
        bad += off.size() < 50 || in < off.size() * 95 / 100;
    }
    puts(bad ? "NOT all right" : "panelbeat: all right");
    return bad != 0;
}
