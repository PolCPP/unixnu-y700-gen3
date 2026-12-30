// SPDX-License-Identifier: BSD-2-Clause-Patent
// lens - ../focus.c with a made-up lens in front of made-up scenes: does it find the sharp place, in what time, and does it then stay?
// The lens: blur as of this camera's (3.4 mm, F2.2, points of 2.24 um: 2.35 points for each dioptre beside the sharp place), it needs time to come to
// rest, and its springs have some play. The noise is as of a small sensor. Numbers with a seed: every run is the same.
#include "../focus.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
enum { Lines = 3000 };                             // made up, see REAR_LINES in ../camera.c
static const struct mode m = {"rear", 2104, 1560, 2640, 1, Lines, 16, 0, {1, 0, 0, 0, 1, 0, 0, 0, 1}};
enum { Far = 240, Near = 500, Waves = 14 };        // the motor's positions for 10 m and 8 cm, invented
static const struct lens lens = {214, 526, 280, -1};
static double place(double metres) { return Far + (Near - Far) * (1 / metres - 0.1) / (12.5 - 0.1); }
static uint32_t seed;
static uint32_t dice(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
static float bell[4096];

struct scene { double metres, behind; double light, contrast, gain; double flicker; double speed; int texture; bool real; };    // behind: distance of the outer parts, 0: all the same; real: the noise measured on the tablet, else four times that
static double lensAt, lensPast, lensPlay = 3;
static uint8_t *raw;
static void picture(const struct scene *s, int number, double blurAt)
{
    static float line[4][2104];
    const double shift = s->speed * number;
    for (int kind = 0; kind < 4; ++kind) {         // four kinds of lines, each with its own pattern
        for (int side = 0; side < 2; ++side) {
            const double metres = side && s->behind > 0 ? s->behind : s->metres;
            const double wide = sqrt(1 + pow(2.35 * (blurAt - place(metres)) / (Near - Far) * 12.4, 2));
            double amount[Waves], wave[Waves], phase[Waves];
            for (int w = 0; w < Waves; ++w) {
                wave[w] = 0.003 * pow(1.38, w); phase[w] = (s->texture * 7 + kind * 13 + w * w * 5) % 63 / 10.0 + shift * wave[w] * 6.283;
                const double z = 3.14159 * wave[w] * wide;
                amount[w] = s->contrast * 0.25 / sqrt(w + 1) * (z > 1e-6 ? 2 * j1(z) / z : 1);
            }
            for (int x = 0; x < m.width; ++x) {
                const int outer = x < 700 || x >= 1400;
                if (outer != side) continue;
                double v = 1;
                for (int w = 0; w < Waves; ++w) v += amount[w] * sin(6.283 * wave[w] * x + phase[w]);
                line[kind][x] = (float)(s->light * 959 * (v < 0.05 ? 0.05 : v));
            }
        }
    }
    for (int y = 390; y < 1170; y += 4) {               // the lines focus_view reads
        uint8_t *at = raw + y * m.stride;
        const double lamp = 1 + s->flicker * sin(y * 0.0065 + number * 2.1);                         // 100 Hz against 29.4 pictures a second
        const float *from = line[y / 90 % 4];
        for (int x = 0; x < m.width; x += 4, at += 5) {
            int low = 0;
            for (int k = 0; k < 4; ++k) {
                const float v = from[x + k] * (float)lamp;
                int q = 64 + (int)(v + bell[dice() & 4095] * sqrtf(s->real ? v * (float)s->gain * 0.04f + (float)(s->gain * s->gain) * 0.02f + 1 : v * (float)s->gain * 0.16f + (float)(s->gain * s->gain) * 0.3f + 1) + 0.5f);
                q = q < 0 ? 0 : q > 1023 ? 1023 : q;
                at[k] = (uint8_t)(q >> 2); low |= (q & 3) << 2 * k;
            }
            at[4] = (uint8_t)low;
        }
    }
}
struct result { double stands; int first, moves, late, end, busy; bool found; int searches; };
static struct focus f;
static int number;
static struct result run(const struct scene *s, int pictures, bool fresh, int jump, double dim)   // jump: one picture is missing now and then
{
    struct result r = {0};
    struct view v;
    if (fresh) { focus_begin(&f, &lens); lensAt = lensPast = f.position; }
    const int before = f.searches;
    for (int i = 0; i < pictures; ++i) {
        const double goal = f.position, side = goal > lensAt ? -lensPlay : goal < lensAt ? lensPlay : 0, was = lensAt;
        if (goal != was) lensPast = was, lensAt = goal + side * 0;
        static double play; if (side != 0) play = side;
        // The picture after an order still sees the way there, the next one nearly the place itself.
        static double rest; rest = goal != was ? (was - goal) * 0.6 : rest * 0.04;
        picture(s, number++, lensAt + play + rest);
        r.stands = lensAt + play;                      // the order is not the place: the springs have play
        if (jump && i % 17 == 3) { rest *= 0.04; continue; }
        focus_view(raw, &m, &v);
        const bool busy = focus_busy(&f);
        const int old = f.position;
        const struct light light = {Lines, (float)s->gain};
        (void)dim; focus_next(&f, &v, light, s->gain >= 15.2);
        r.busy += busy;
        if (!r.first && busy && !focus_busy(&f)) r.first = i + 1;
        if (f.position != old) { ++r.moves; if (r.first) ++r.late; }
        if (f.position < 0 || f.position > lens.high) { printf("outside: %d\n", f.position); exit(1); }
    }
    r.end = f.position; r.found = f.found; r.searches = f.searches - before;
    return r;
}
static int bad;
static void check(const char *what, const struct result *r, bool ok, double want)
{
    float most[2] = {0}, least[2] = {1e9f, 1e9f};
    for (int k = 0; k < 2; ++k) for (int i = 0; i < f.points && i < FocusCoarse; ++i) { const float x = f.value[k][i]; most[k] = x > most[k] ? x : most[k]; least[k] = x < least[k] ? x : least[k]; }
    printf("%-45s at %3d, the lens at %3.0f (sharp %5.1f) after %3d pictures, %d search, %d moves later, peaks %.2f %.2f: %s\n", what, r->end, r->stands, want, r->first, r->searches, r->late, f.points ? most[0] / least[0] : 0, f.points ? most[1] / least[1] : 0, ok ? "right" : "WRONG");
    bad += !ok;
}
// A sweep instead of pictures: sharpness over the lens's place, as the program's --sweep prints it, played back with noise.
static struct { float at, sharp[2]; } sweep[256];
static int swept;
static double normal(void) { return bell[dice() & 4095]; }
// The time from an order to a picture that shows it: a picture's middle is lit for 33 ms, until 8 ms before its end; at its end the program gets it, or
// one that is `age` pictures older (the tablet's writer has a queue: once two), and gives its order `slow` ms later; the lens creeps to its place.
static int age;
static double slow = 3, creep = 4;
static struct { double when, from, to; } way[8];   // the last orders
static int ways;
static double lensWhen(double t)
{
    for (int i = ways - 1; i >= 0 && i > ways - 8; --i) if (t >= way[i & 7].when) return way[i & 7].to + (way[i & 7].from - way[i & 7].to) * exp(-(t - way[i & 7].when) / creep);
    return ways ? way[(ways > 8 ? ways - 7 : 0) & 7].from : 0;
}
static double curve(int j, double at)
{
    if (at <= sweep[0].at) return sweep[0].sharp[j];
    for (int k = 1; k < swept; ++k) if (at <= sweep[k].at) return sweep[k - 1].sharp[j] + (sweep[k].sharp[j] - sweep[k - 1].sharp[j]) * (at - sweep[k - 1].at) / (sweep[k].at - sweep[k - 1].at);
    return sweep[swept - 1].sharp[j];
}
static struct result replay(const struct lens *l, double noise, int pictures, double level)
{
    struct result r = {0};
    focus_begin(&f, l);
    double before = f.position;
    r.stands = f.position; ways = 1; way[0].when = -1e9; way[0].from = way[0].to = f.position;
    for (int i = 0; i < pictures; ++i) {
        const double end = i * 34.0;
        struct view v = {.level = (float)level};
        double sum[2] = {0};
        for (int part = 0; part < 11; ++part) { const double at = lensWhen(end - age * 34 - 8 - 3.3 * part); for (int j = 0; j < 2; ++j) sum[j] += curve(j, at) / 11; }
        for (int j = 0; j < 2; ++j) v.sharp[j] = (float)(sum[j] * (1 + noise * normal()));
        for (int y = 0; y < FocusDown; ++y) for (int x = 0; x < FocusAcross; ++x) v.block[y][x] = 1 + 0.01f * (float)normal();
        const bool busy = focus_busy(&f);
        const int old = f.position;
        focus_next(&f, &v, (struct light){Lines, 16}, true);
        if (f.position != before) {
            const double from = lensWhen(end + slow);
            r.stands = f.position + (f.position > before ? -lensPlay : lensPlay); before = f.position;
            way[ways & 7].when = end + slow; way[ways & 7].from = from; way[ways++ & 7].to = r.stands;
        }
        if (!r.first && busy && !focus_busy(&f)) r.first = i + 1;
        if (f.position != old) { ++r.moves; if (r.first) ++r.late; }
        if (f.position < 0 || f.position > l->high) { printf("outside: %d\n", f.position); exit(1); }
    }
    r.end = f.position; r.found = f.found; r.searches = f.searches;
    return r;
}
#define DIOPTRE ((Near - Far) / 12.4)
int main(int n, char **v)
{
    const int part = n > 1 ? atoi(v[1]) : 7;       // 1, 2, 4: the three parts, to run at the same time
    seed = n > 2 ? (uint32_t)atoi(v[2]) : 2463534242u;
    for (int i = 0; i < 4096; ++i) { double t = 0; for (int k = 0; k < 12; ++k) t += dice() / 4294967296.0; bell[i] = (float)(t - 6); }
    raw = calloc((size_t)m.stride, (size_t)m.height);
    struct result r;
    struct scene s;
    if (part & 1) {
    static const double kFar[] = {0.09, 0.15, 0.25, 0.4, 0.8, 2, 10};
    for (int i = 0; i < 7; ++i) {
        const struct scene s = {.metres = kFar[i], .light = 0.17, .contrast = 0.6, .gain = 2, .texture = i};
        char name[64]; snprintf(name, sizeof name, "a thing at %.2f m", kFar[i]);
        r = run(&s, 130, true, 0, 1);
        check(name, &r, r.found && r.searches == 1 && !r.late && fabs(r.stands - place(kFar[i])) < 0.45 * DIOPTRE, place(kFar[i]));
    }
    }
    if (part & 2) {
    s = (struct scene){.metres = 0.3, .light = 0.17, .contrast = 0.6, .gain = 2, .flicker = 0.25};
    r = run(&s, 130, true, 0, 1); check("0.30 m, a lamp that flickers by a quarter", &r, r.found && r.searches == 1 && !r.late && fabs(r.stands - place(0.3)) < 0.45 * DIOPTRE, place(0.3));
    s.flicker = 0; r = run(&s, 130, true, 1, 1); check("0.30 m, every 17th picture missing", &r, r.found && r.searches == 1 && !r.late && fabs(r.stands - place(0.3)) < 0.45 * DIOPTRE, place(0.3));
    s = (struct scene){.metres = 0.3, .light = 0.08, .contrast = 0.4, .gain = 16};
    r = run(&s, 130, true, 0, 1); check("0.30 m, little light: there or 50 cm", &r, !r.late && (r.found ? fabs(r.stands - place(0.3)) < DIOPTRE : r.end == lens.home), place(0.3));
    s.metres = 0.1; r = run(&s, 130, true, 0, 1); check("0.10 m, little light: there or 50 cm", &r, !r.late && (r.found ? fabs(r.stands - place(0.1)) < 1.5 * DIOPTRE : r.end == lens.home), place(0.1));
    s = (struct scene){.metres = 0.3, .light = 0.02, .contrast = 0.2, .gain = 16};
    r = run(&s, 300, true, 0, 4); check("almost dark: 50 cm, no search", &r, !r.found && r.end == lens.home && !r.late, lens.home);
    s = (struct scene){.metres = 0.3, .light = 0.17, .contrast = 0.6, .gain = 2, .texture = 3};
    r = run(&s, 130, false, 0, 1); check("then the lamp goes on: it searches", &r, r.found && r.searches == 1 && fabs(r.stands - place(0.3)) < 0.45 * DIOPTRE, place(0.3));
    s = (struct scene){.metres = 1, .light = 0.17, .contrast = 0, .gain = 4};
    r = run(&s, 400, true, 0, 1); check("an empty wall: 50 cm, and no second search", &r, !r.found && r.end == lens.home && r.searches == 1, lens.home);
    s = (struct scene){.metres = 0.35, .behind = 3, .light = 0.17, .contrast = 0.6, .gain = 2};
    r = run(&s, 130, true, 0, 1); check("0.35 m before a wall at 3 m: the near one", &r, r.found && !r.late && fabs(r.stands - place(0.35)) < 0.6 * DIOPTRE, place(0.35));
    }
    if (part & 4) {
    s = (struct scene){.metres = 0.5, .light = 0.17, .contrast = 0.6, .gain = 2, .texture = 1};
    r = run(&s, 600, true, 0, 1); check("0.50 m for 20 s: one search, then still", &r, r.found && r.searches == 1 && !r.late, place(0.5));
    s.gain = 3; r = run(&s, 200, false, 0, 1); check("the same a little darker: it stays", &r, !r.searches, place(0.5));
    s = (struct scene){.metres = 0.12, .light = 0.17, .contrast = 0.6, .gain = 3, .texture = 5};
    r = run(&s, 200, false, 0, 1); check("now a thing at 0.12 m: found anew", &r, r.found && r.searches == 1 && fabs(r.stands - place(0.12)) < 0.45 * DIOPTRE, place(0.12));
    const int held = f.position;
    s.speed = 40; r = run(&s, 200, false, 0, 1); check("it moves for 7 s: the lens stays", &r, !r.searches && r.end == held, held);
    s.speed = 0; s.metres = 0.6; s.texture = 2; r = run(&s, 200, false, 0, 1); check("it rests at 0.60 m: found", &r, r.found && r.searches >= 1 && fabs(r.stands - place(0.6)) < 0.45 * DIOPTRE, place(0.6));
    s.speed = 40; r = run(&s, 300, true, 0, 1); check("moving from the start: 50 cm, no search", &r, !r.searches && r.end == lens.home, lens.home);
    s.speed = 0; r = run(&s, 200, false, 0, 1); check("and when it rests: found", &r, r.found && r.searches >= 1 && fabs(r.stands - place(0.6)) < 0.45 * DIOPTRE, place(0.6));
    }
    if (part & 8) {
    // A scene in weak daylight as the tablet saw one, sensor at its limit; the numbers are invented, the shape is alike: noise is most of it, the fine
    // measure has hardly a top, the coarse one a wide one that falls off slowly on the far side.
    static const int kTop[] = {225, 250, 290, 330, 380, 430, 480, 510};
    for (int i = 0; i < 8; ++i) for (int hard = 1; hard <= 2; ++hard) {
        swept = 0;
        for (int at = 214; at <= 526; at += 13, ++swept) {
            const double d = at - kTop[i], wide = d < 0 ? 105 : 62;
            sweep[swept].at = (float)at; sweep[swept].sharp[1] = (float)(0.031 + 0.0155 / (1 + d * d / wide / wide)); sweep[swept].sharp[0] = (float)(0.058 + 0.005 / (1 + d * d / 900));
        }
        char name[64]; snprintf(name, sizeof name, "weak daylight, top at %d, noise %d%%", kTop[i], hard);
        r = replay(&lens, 0.01 * hard, 600, 0.11);
        check(name, &r, r.found && r.searches == 1 && !r.late && fabs(r.stands - kTop[i]) < 8 + 5 * hard, kTop[i]);
    }
    for (int k = 0; k < swept; ++k) sweep[k].sharp[0] = 0.058f, sweep[k].sharp[1] = 0.031f;
    r = replay(&lens, 0.01, 600, 0.11); check("an empty wall in weak daylight: 50 cm", &r, !r.found && r.end == lens.home && r.searches == 1 && !r.late, lens.home);
    // Less and less light on the same thing.
    static const double kLight[] = {0.112, 0.08, 0.056, 0.045, 0.036, 0.015, 0.005};
    for (int i = 0; i < 7; ++i) for (int near = 0; near < 2; ++near) {
        s = (struct scene){.metres = near ? 0.15 : 0.5, .light = kLight[i], .contrast = 0.22, .gain = 16, .real = true, .texture = i};
        char name[64]; snprintf(name, sizeof name, "%.2f m, light %.3f%s", s.metres, s.light, s.light < 0.04 ? ": too dark, no search" : "");
        r = run(&s, 200, true, 0, 1);
        const bool there = r.found && fabs(r.stands - place(s.metres)) < (s.light > 0.07 ? 12 : 20);
        check(name, &r, !r.late && r.searches <= 1 && (s.light < 0.04 ? !r.found && r.end == lens.home && r.moves == 0 : s.light > 0.07 ? there : there || (!r.found && r.end == lens.home)), place(s.metres));
    }
    // Again a sweep: a lens that creeps for longer, a program that is slow with its order.
    for (int i = 1; i < 7; i += 2) {
        swept = 0;
        for (int at = 214; at <= 526; at += 13, ++swept) { const double d = at - kTop[i], wide = d < 0 ? 105 : 62; sweep[swept].at = (float)at; sweep[swept].sharp[1] = (float)(0.031 + 0.0155 / (1 + d * d / wide / wide)); sweep[swept].sharp[0] = 0.058f; }
        creep = 10; slow = 12; r = replay(&lens, 0.01, 600, 0.11); creep = 4; slow = 3;
        check("weak daylight, slow lens and slow program", &r, r.found && r.searches == 1 && !r.late && fabs(r.stands - kTop[i]) < 13, kTop[i]);
    }
    s = (struct scene){.metres = 1, .light = 0.05, .contrast = 0, .gain = 16, .real = true};
    r = run(&s, 400, true, 0, 1); check("an empty wall in weak light: 50 cm", &r, !r.found && r.end == lens.home && r.searches == 1 && !r.late, lens.home);
    // The light goes up and down around the limit: that alone starts no search after search.
    int searches = 0;
    for (int i = 0; i < 12; ++i) { s = (struct scene){.metres = 0.3, .light = i & 1 ? 0.045 : 0.037, .contrast = 0.22, .gain = 16, .real = true}; r = run(&s, 90, !i, 0, 1); searches += r.searches; }
    check("light around the limit for 36 s: no hunting", &r, searches <= 2, place(0.3));
    }
    if (n > 3) {                                   // lens 0 SEED FILE: a sweep the tablet printed; its top: where five places together are sharpest, there and back
        FILE *in = fopen(v[3], "r"); char line[200], way[8]; struct lens l = {0, 0, 0, -1};
        float both[256] = {0}, most = 0, top = 0;
        while (in && fgets(line, sizeof line, in)) {
            int at; float a, b;
            sscanf(line, "sweep: range %d to %d, home %d", &l.low, &l.high, &l.home);
            if (sscanf(line, "sweep: %7s %d fine %f coarse %f", way, &at, &a, &b) != 4) continue;
            if (!strcmp(way, "up") && swept < 256) { sweep[swept].at = (float)at; sweep[swept].sharp[0] = a; both[swept] = b; sweep[swept++].sharp[1] = b; }
            else for (int k = 0; k < swept; ++k) if (sweep[k].at == (float)at) { both[k] += b; sweep[k].sharp[0] = (sweep[k].sharp[0] + a) / 2; sweep[k].sharp[1] = (sweep[k].sharp[1] + b) / 2; }
        }
        const int side = swept > 16 ? 2 : 1;       // 5 or 3 places together
        for (int k = side; k < swept - side; ++k) { float x = 0; for (int i = -side; i <= side; ++i) x += both[k + i]; if (x > most) most = x, top = sweep[k].at; }
        double mean = 0;
        for (int k = 0; k < 6 && swept > 4; ++k) { r = replay(&l, 0.01, 600, 0.11); mean += r.stands / 6; check("the sweep from the tablet", &r, r.found && r.searches == 1 && !r.late && fabs(r.stands - top) < 15, top); }
        age = 2; slow = 12; r = replay(&l, 0.01, 600, 0.11); check("  with pictures two too old: too near", &r, r.stands - mean > 15, top); age = 0; slow = 3;
        check("  as many as asked for", &r, swept > 4, top);
    }
    struct view view; struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < 200; ++i) focus_view(raw, &m, &view);
    clock_gettime(CLOCK_MONOTONIC, &b);
    printf("a picture costs %.2f ms\n", ((b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6) / 200);
    free(raw);
    return printf("%s\n", bad ? "WRONG" : "all right"), bad != 0;
}
