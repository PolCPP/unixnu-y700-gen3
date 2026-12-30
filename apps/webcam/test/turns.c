// SPDX-License-Identifier: BSD-2-Clause-Patent
// turns - a made-up raw picture as each camera sends it, red, green, blue and white in its corners, through all four turns: says which colour lands
// where, how long it takes, and whether the automatic brightness stays inside the sensor's limits. test/run.sh builds and runs it.
#include "../picture.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static const struct mode kFront = {"front", 1632, 1224, 2048, 0, 4984, 32, 0.35f, {1.50f, -0.38f, -0.12f, -0.24f, 1.46f, -0.22f, -0.03f, -0.47f, 1.50f}},
                         kRear = {"rear", 2104, 1560, 2640, 1, 3000 /* made up, see REAR_LINES in camera.c */, 16, 0, {1, 0, 0, 0, 1, 0, 0, 0, 1}};
static const int kColor[4][4] = {{2, 1, 1, 0}, {1, 0, 2, 1}, {1, 2, 0, 1}, {0, 1, 1, 2}};      // of each point of the 2 x 2, by order; 0 red, 1 green, 2 blue
static uint8_t *draw(const struct mode *m, int kind, double light)              // exactly as large as the real one, so that a step outside is noticed
{
    uint8_t *raw = calloc((size_t)m->stride, (size_t)m->height);
    for (int y = 0; y < m->height; ++y) for (int x = 0; x < m->width; ++x) {
        const int color = kColor[m->order][(y & 1) * 2 + (x & 1)], corner = (y >= m->height / 2) * 2 + (x >= m->width / 2);
        int v = 64;
        if (kind == 0) v += corner == 3 || corner == color ? 500 : 20;
        else v += (int)((300 + 200 * sin(x * .01) * cos(y * .013)) * light);     // a soft grey pattern
        v = v > 1023 ? 1023 : v;
        uint8_t *at = raw + y * m->stride + x / 4 * 5; at[x & 3] = (uint8_t)(v >> 2); at[4] |= (uint8_t)((v & 3) << 2 * (x & 3));
    }
    return raw;
}
static int turns(const struct mode *m)
{
    static const char *want[4] = {"red green blue white", "blue red white green", "white blue green red", "green white red blue"};
    uint8_t *raw = draw(m, 0, 1), *out = malloc(OutBytes);
    int bad = 0;
    for (int t = 0; t < 4; ++t) {
        struct look k; picture_begin(&k, m); k.turn = t * 90;
        struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
        for (int i = 0; i < 20; ++i) { k.red = k.blue = 1; k.digital = 1; picture_make(raw, m, &k, out); }
        clock_gettime(CLOCK_MONOTONIC, &b);
        char got[64] = "";
        for (int c = 0; c < 4; ++c) {
            const uint8_t *p = out + ((c >> 1 ? 600 : 120) * OutWidth + (c & 1 ? 1000 : 280)) * 2;
            const int u = p[1] - 128, v = p[3] - 128;
            strcat(got, abs(u) < 12 && abs(v) < 12 ? "white" : v > 30 ? "red" : u > 30 ? "blue" : "green"); if (c < 3) strcat(got, " ");
        }
        const int ok = !strcmp(got, want[t]); bad += !ok;
        printf("%s %3d: %s %s, %.1f ms\n", m->name, t * 90, got, ok ? "right" : "WRONG", ((b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6) / 20);
    }
    picture_say(raw, m);
    free(raw); free(out);
    return bad;
}
static int brightness(const struct mode *m)                                       // a room from very dark to very bright; the made-up sensor obeys at once
{
    static const double kRoom[] = {1e-7, 2e-6, 2e-5, 3e-4, 5e-3};
    uint8_t *out = malloc(OutBytes);
    int bad = 0;
    for (int i = 0; i < 5; ++i) {
        struct look k; picture_begin(&k, m); k.turn = 90;
        for (int n = 0; n < 80; ++n) {
            uint8_t *raw = draw(m, 1, kRoom[i] * k.light.exposure * k.light.gain);
            picture_make(raw, m, &k, out);
            free(raw);
            bad += k.light.exposure < 8 || k.light.exposure > m->lines || k.light.gain < 1 || k.light.gain > m->sensitivity || k.digital < 1 || k.digital > 4;
        }
        const float level = k.mean * k.digital;
        const int ok = i == 0 || i == 4 ? 1 : level > 0.1f && level < 0.25f;       // the ends are beyond what the sensor can do
        bad += !ok;
        printf("%s room %g: exposure %d gain %.2f digital %.2f level %.3f %s\n", m->name, kRoom[i], k.light.exposure, k.light.gain, k.digital, level, ok ? "right" : "WRONG");
    }
    free(out);
    return bad;
}
int main(int n, char **v)
{
    if (n > 1 && !strcmp(v[1], "sum")) {                                          // the front camera's pictures as one number, to compare two versions
        uint8_t *out = malloc(OutBytes); uint64_t sum = 14695981039346656037ull;
        for (int kind = 0; kind < 2; ++kind) for (int t = 0; t < 4; ++t) {
            struct look k; picture_begin(&k, &kFront); k.turn = t * 90;
            uint8_t *raw = draw(&kFront, kind, 1);
            for (int i = 0; i < 6; ++i) { picture_make(raw, &kFront, &k, out); for (int j = 0; j < OutBytes; ++j) sum = (sum ^ out[j]) * 1099511628211ull; }
            free(raw);
        }
        return printf("%016llx\n", sum), 0;
    }
    const int bad = turns(&kFront) + turns(&kRear) + turns(&kFront) + (n > 1 && !strcmp(v[1], "short") ? 0 : brightness(&kFront) + brightness(&kRear));
    return printf("%s\n", bad ? "WRONG" : "all right"), bad != 0;
}
