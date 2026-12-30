// SPDX-License-Identifier: BSD-2-Clause-Patent
// The raw picture is a grid of one red, two green and one blue point (10 bits each). For every line of the output the two sensor lines around it
// are completed to full colour from their neighbours, blended, resampled across, balanced, mixed to the display's colours and bent to its curve.
#include "picture.h"
#include <dispatch/dispatch.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { Black = 64, White = 1023 - Black, Most = 2104 + 8, CurveBits = 12 };
static uint8_t curve[1 << CurveBits];
static uint16_t *turned;                           // for a quarter turn: the sensor's points with lines and columns exchanged
static uint16_t left[OutWidth];                    // where each output point lies in the sensor's line, and how far on to the next (of 256)
static uint16_t part[OutWidth];
static float shade[OutWidth];

void picture_begin(struct look *k, const struct mode *m)
{
    for (int i = 0; i < 1 << CurveBits; ++i) {      // the display's own curve with a soft shoulder, so that bright parts do not end at once
        float x = (float)i / ((1 << CurveBits) - 1);
        x = x < 0.7f ? x : 0.7f + 0.3f * (1 - expf(-(x - 0.7f) / 0.3f * 1.6f)) / (1 - expf(-1.6f));
        x = x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f;
        curve[i] = (uint8_t)(x * 255 + 0.5f);
    }
    for (int i = 0; i < OutWidth; ++i) {
        const float far = ((float)i + 0.5f) / OutWidth * 2 - 1;
        shade[i] = far * far;
    }
    static size_t room;
    const size_t points = (size_t)m->width * (size_t)m->height;
    if (points > room) { free(turned); turned = malloc(points * sizeof *turned); room = points; }
    *k = (struct look){.light = {2400, 4}, .digital = 1, .red = 1.7f, .blue = 1.7f};
}

static void unpack(const uint8_t *in, int width, uint16_t *restrict out)          // 5 bytes hold 4 points: the high 8 bits each, then the low 2 of all
{
    for (int i = 0; i < width / 4; ++i) {
        const uint8_t low = in[i * 5 + 4];
        for (int k = 0; k < 4; ++k) {
            const int v = (in[i * 5 + k] << 2 | (low >> (2 * k) & 3)) - Black;
            out[i * 4 + k] = (uint16_t)(v < 0 ? 0 : v);
        }
    }
}

// One line with all three colours, times 4. a, b, c: the lines above, at and below. green: whether the line's first point is green; red: the line has red.
static void complete(const uint16_t *a, const uint16_t *b, const uint16_t *c, int width, bool green, bool red, uint16_t *restrict R, uint16_t *restrict G, uint16_t *restrict B)
{
    uint16_t *restrict own = red ? R : B, *restrict other = red ? B : R;
    for (int x = 1; x < width - 1; ++x) {
        const uint16_t here = (uint16_t)(b[x] * 4), side = (uint16_t)((b[x - 1] + b[x + 1]) * 2), up = (uint16_t)((a[x] + c[x]) * 2);
        const uint16_t cross = (uint16_t)(b[x - 1] + b[x + 1] + a[x] + c[x]), corner = (uint16_t)(a[x - 1] + a[x + 1] + c[x - 1] + c[x + 1]);
        const uint16_t g = (uint16_t)-(uint16_t)(((x & 1) == 0) == green);          // all ones on a green point
        G[x] = (uint16_t)((here & g) | (cross & ~g));
        own[x] = (uint16_t)((side & g) | (here & ~g));
        other[x] = (uint16_t)((up & g) | (corner & ~g));
    }
}

struct sums { double r, g, b, light, clipped, n, gray; };
struct job { const uint8_t *raw; const struct mode *m; const struct look *k; bool quarter, up; uint8_t *out; struct sums sums[8]; };
enum { Strips = 8 };

// Lines and columns exchanged, eight lines at a time so that neighbours in the result are written together.
static void exchange(void *arg, size_t which)
{
    const struct job *j = arg;
    const struct mode *m = j->m;                    // already the exchanged one: its height is the sensor's width
    const int width = m->height, height = m->width, from = (int)which * (height / 8) / Strips * 8, to = which + 1 == Strips ? height : (int)(which + 1) * (height / 8) / Strips * 8;
    uint16_t (*line)[Most] = malloc(sizeof(uint16_t[8][Most]));
    for (int y = from; y < to; y += 8) {
        const int n = to - y < 8 ? to - y : 8;
        for (int k = 0; k < n; ++k) unpack(j->raw + (size_t)(y + k) * (size_t)m->stride, width, line[k]);
        for (int x = 0; x < width; ++x) for (int k = 0; k < n; ++k) turned[(size_t)x * (size_t)height + (size_t)(y + k)] = line[k][x];
    }
    free(line);
}

static void strip(void *arg, size_t which)
{
    struct job *j = arg;
    const struct mode *m = j->m;
    const int crop = m->width * 9 / 16 < m->height - 4 ? m->width * 9 / 16 : m->height - 4;
    const int top = (m->height - crop) / 2 & ~1;
    const float step = (float)crop / OutHeight;
    uint16_t (*lines)[Most] = malloc(sizeof(uint16_t[4][Most])), (*full)[3][Most] = malloc(sizeof(uint16_t[2][3][Most]));
    float (*mix)[OutWidth] = malloc(sizeof(float[3][OutWidth]));
    int held[4] = {-1, -1, -1, -1}, done[2] = {-1, -1};
    struct sums t = {0};
    const float *const M = m->colour, corners = m->corners;
    const float scale = 1 / (4.0f * White), kr = j->k->red * j->k->digital, kg = j->k->digital, kb = j->k->blue * j->k->digital;
    for (int y = (int)which * OutHeight / Strips; y < ((int)which + 1) * OutHeight / Strips; ++y) {
        const float at = (float)top + ((float)(j->up ? OutHeight - 1 - y : y) + 0.5f) * step - 0.5f;
        const int row = (int)at < 1 ? 1 : (int)at > m->height - 3 ? m->height - 3 : (int)at;
        const float down = at - (float)row < 0 ? 0 : at - (float)row > 1 ? 1 : at - (float)row;
        for (int i = 0; i < 2; ++i) {
            const int want = row + i, place = want & 1;
            if (done[place] == want) continue;
            for (int q = want - 1; q <= want + 1; ++q)
                if (held[q & 3] != q) {
                    held[q & 3] = q;
                    if (j->quarter) memcpy(lines[q & 3], turned + (size_t)q * (size_t)m->width, (size_t)m->width * sizeof *turned);
                    else unpack(j->raw + (size_t)q * (size_t)m->stride, m->width, lines[q & 3]);
                }
            // order 0 BGGR, 1 GRBG, 2 GBRG, 3 RGGB: an even line has red in 1 and 3, and starts with green in 1 and 2.
            const bool even = !(want & 1), red = (m->order & 1) == even, green = (m->order == 1 || m->order == 2) == even;
            complete(lines[(want - 1) & 3], lines[want & 3], lines[(want + 1) & 3], m->width, green, red, full[place][0], full[place][1], full[place][2]);
            done[place] = want;
        }
        const uint16_t (*p)[Most] = (const uint16_t (*)[Most])full[row & 1], (*n)[Most] = (const uint16_t (*)[Most])full[(row + 1) & 1];
        const int v = (int)(down * 256);
        const float vertical = ((float)y + 0.5f) / OutHeight * 2 - 1, tall = vertical * vertical * 0.32f;
        for (int c = 0; c < 3; ++c)
            for (int x = 0; x < OutWidth; ++x) {
                const int i = left[x], f = part[x];
                const int one = p[c][i] * (256 - v) + n[c][i] * v, two = p[c][i + 1] * (256 - v) + n[c][i + 1] * v;
                mix[c][x] = ((float)one * (float)(256 - f) + (float)two * (float)f) * (scale / 65536);
            }
        if (y % 8 == 4)
            for (int x = 4; x < OutWidth; x += 8) {
                const float r = mix[0][x], g = mix[1][x], b = mix[2][x], most = r > g ? r > b ? r : b : g > b ? g : b;
                const float weight = 1 - 0.6f * (shade[x] + vertical * vertical) / 2;               // the middle counts more
                t.light += (double)(g * weight); t.n += (double)weight;
                t.clipped += most > 0.97f;
                if (most < 0.9f && g > 0.01f) { t.r += (double)r; t.g += (double)g; t.b += (double)b; t.gray += 1; }
            }
        uint8_t *out = j->out + y * OutWidth * 2;
        uint16_t bent[3][OutWidth];
        const float m0 = M[0], m1 = M[1], m2 = M[2], m3 = M[3], m4 = M[4], m5 = M[5], m6 = M[6], m7 = M[7], m8 = M[8];
        for (int x = 0; x < OutWidth; ++x) {
            const float lens = 1 + corners * (shade[x] + tall);                                       // the lens darkens the corners
            float r = mix[0][x] * kr * lens, g = mix[1][x] * kg * lens, b = mix[2][x] * kb * lens;
            r = r > 1.2f ? 1.2f : r; g = g > 1.2f ? 1.2f : g; b = b > 1.2f ? 1.2f : b;
            const float R = m0 * r + m1 * g + m2 * b, G = m3 * r + m4 * g + m5 * b, B = m6 * r + m7 * g + m8 * b;
            const float most = (float)((1 << CurveBits) - 1);
            bent[0][x] = (uint16_t)(R < 0 ? 0 : R > 1 ? most : R * most);
            bent[1][x] = (uint16_t)(G < 0 ? 0 : G > 1 ? most : G * most);
            bent[2][x] = (uint16_t)(B < 0 ? 0 : B > 1 ? most : B * most);
        }
        for (int c = 0; c < 3; ++c) for (int x = 0; x < OutWidth; ++x) bent[c][x] = curve[bent[c][x]];
        for (int x = 0; x < OutWidth; x += 2) {     // BT.601, 16..235
            const int r0 = bent[0][x], g0 = bent[1][x], b0 = bent[2][x], r1 = bent[0][x + 1], g1 = bent[1][x + 1], b1 = bent[2][x + 1];
            const int r = r0 + r1, g = g0 + g1, b = b0 + b1;
            out[2 * x] = (uint8_t)(((66 * r0 + 129 * g0 + 25 * b0 + 128) >> 8) + 16);
            out[2 * x + 1] = (uint8_t)(((-38 * r - 74 * g + 112 * b + 256) >> 9) + 128);
            out[2 * x + 2] = (uint8_t)(((66 * r1 + 129 * g1 + 25 * b1 + 128) >> 8) + 16);
            out[2 * x + 3] = (uint8_t)(((112 * r - 94 * g - 18 * b + 256) >> 9) + 128);
        }
    }
    j->sums[which] = t;
    free(lines); free(full); free(mix);
}

static float hold(float x, float least, float most) { return x < least ? least : x > most ? most : x; }

void picture_make(const uint8_t *raw, const struct mode *m, struct look *k, uint8_t *yuyv)
{
    // A quarter turn clockwise is the exchange and then right for left; three of them the exchange and then the last line first.
    struct mode mode = *m;
    struct job j = {.raw = raw, .m = &mode, .k = k, .quarter = k->turn == 90 || k->turn == 270, .up = k->turn == 180 || k->turn == 270, .out = yuyv};
    if (j.quarter) {
        mode.width = m->height; mode.height = m->width;
        mode.order = m->order == 1 ? 2 : m->order == 2 ? 1 : m->order;
        dispatch_apply_f(Strips, DISPATCH_APPLY_AUTO, &j, exchange);
    }
    static int last = -1, lastWidth;
    if (last != k->turn || lastWidth != mode.width) {
        last = k->turn; lastWidth = mode.width;
        const float step = (float)(mode.width - 4) / OutWidth;
        for (int i = 0; i < OutWidth; ++i) {
            const float at = 2 + ((float)(k->turn == 180 || k->turn == 90 ? OutWidth - 1 - i : i) + 0.5f) * step - 0.5f;
            left[i] = (uint16_t)at;
            part[i] = (uint16_t)((at - floorf(at)) * 256);
        }
    }
    dispatch_apply_f(Strips, DISPATCH_APPLY_AUTO, &j, strip);
    struct sums t = {0};
    for (int i = 0; i < Strips; ++i) {
        const struct sums *q = &j.sums[i];
        t.r += q->r; t.g += q->g; t.b += q->b; t.light += q->light; t.clipped += q->clipped; t.n += q->n; t.gray += q->gray;
    }
    if (t.n < 1) return;
    k->mean = (float)(t.light / t.n);
    k->clipped = (float)(t.clipped / t.n);
    // Colour: on the average a room is grey. Slowly, and only as far as lamps and daylight go.
    if (t.gray > 200 && t.r > 0 && t.b > 0) {
        k->red += (hold((float)(t.g / t.r), 1.0f, 2.8f) - k->red) * 0.06f;
        k->blue += (hold((float)(t.g / t.b), 1.0f, 3.2f) - k->blue) * 0.06f;
    }
    // Brightness: exposure first, then the sensor's gain, then arithmetic. A tenth off is left alone, and each step waits for the one before.
    static int pause;
    const float aim = 0.17f / (1 + 6 * k->clipped), now = k->mean * k->digital;
    if (pause > 0) { --pause; return; }
    const float off = now > 0.0005f ? aim / now : 8;
    if (off > 0.9f && off < 1.12f) return;
    const float all = (float)k->light.exposure * k->light.gain * k->digital * powf(hold(off, 0.2f, 6), 0.6f);
    k->light.exposure = (int)hold(all, 8, (float)m->lines);
    k->light.gain = hold(all / (float)k->light.exposure, 1, m->sensitivity);
    k->digital = hold(all / ((float)k->light.exposure * k->light.gain), 1, 4);
    pause = 4;
}

// What can be said about a raw picture without looking at it. Next to each other and above each other points of one colour are about equally alike if
// the line length is right; the two greens are alike if the grid begins with the right colour.
void picture_say(const uint8_t *raw, const struct mode *m)
{
    uint16_t *a = malloc((size_t)m->width * sizeof *a), *b = malloc((size_t)m->width * sizeof *b);
    double mean[4] = {0}, across = 0, down = 0, n = 0;
    int least = 1023, most = 0;
    for (int y = 0; y + 3 < m->height; y += 16)
        for (int odd = 0; odd < 2; ++odd) {
            const uint8_t *line = raw + (size_t)(y + odd) * (size_t)m->stride;
            unpack(line, m->width, a); unpack(line + 2 * m->stride, m->width, b);
            for (int x = 0; x + 2 < m->width; ++x) {
                const int v = line[x / 4 * 5 + (x & 3)] << 2 | (line[x / 4 * 5 + 4] >> 2 * (x & 3) & 3);
                least = v < least ? v : least; most = v > most ? v : most;
                mean[odd * 2 + (x & 1)] += v; across += abs(a[x + 2] - a[x]); down += abs(b[x] - a[x]); ++n;
            }
        }
    static const char *const kGrid[4] = {"blue green green red", "green red blue green", "green blue red green", "red green green blue"};
    fprintf(stderr, "picture: raw lowest %d highest %d of 1023; %s: %.1f %.1f %.1f %.1f; change across %.2f, down %.2f\n", least, most, kGrid[m->order],
            mean[0] / n * 4, mean[1] / n * 4, mean[2] / n * 4, mean[3] / n * 4, across / n, down / n);
    free(a); free(b);
}
