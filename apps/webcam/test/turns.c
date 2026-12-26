// SPDX-License-Identifier: BSD-2-Clause-Patent
// turns - a made-up raw picture, red, green, blue and white in its corners, through all four turns; says which colour lands where and how long it takes.
#include "../picture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(void)
{
    const struct mode m = {"test", 1632, 1224, 2048, 0, 4984, 32};
    uint8_t *raw = calloc((size_t)m.stride, (size_t)m.height), *out = malloc(OutBytes);
    for (int y = 0; y < m.height; ++y) for (int x = 0; x < m.width; ++x) {
        const int corner = (y >= m.height / 2) * 2 + (x >= m.width / 2), point = (y & 1) * 2 + (x & 1);   // BGGR: 0 blue, 1 and 2 green, 3 red
        const int color = point == 0 ? 2 : point == 3 ? 0 : 1, v = 64 + (corner == 3 || corner == color ? 500 : 20);
        uint8_t *at = raw + y * m.stride + x / 4 * 5; at[x & 3] = (uint8_t)(v >> 2); at[4] |= (uint8_t)((v & 3) << 2 * (x & 3));
    }
    static const char *want[4] = {"red green blue white", "blue red white green", "white blue green red", "green white red blue"};
    int bad = 0;
    for (int t = 0; t < 4; ++t) {
        struct look k; picture_begin(&k, &m); k.red = k.blue = 1; k.turn = t * 90;
        struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
        for (int i = 0; i < 20; ++i) { k.red = k.blue = 1; k.digital = 1; picture_make(raw, &m, &k, out); }
        clock_gettime(CLOCK_MONOTONIC, &b);
        char got[64] = "";
        for (int c = 0; c < 4; ++c) {
            const uint8_t *p = out + ((c >> 1 ? 600 : 120) * OutWidth + (c & 1 ? 1000 : 280)) * 2;
            const int u = p[1] - 128, v = p[3] - 128;
            strcat(got, abs(u) < 12 && abs(v) < 12 ? "white" : v > 30 ? "red" : u > 30 ? "blue" : "green"); if (c < 3) strcat(got, " ");
        }
        const int ok = !strcmp(got, want[t]); bad += !ok;
        printf("%3d: %s %s, %.1f ms\n", t * 90, got, ok ? "right" : "WRONG", ((b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6) / 20);
    }
    return bad;
}
