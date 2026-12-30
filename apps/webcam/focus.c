// SPDX-License-Identifier: BSD-2-Clause-Patent
// The lens is moved through its whole range once, coarsely, then finely around the sharpest place. It stays there until the scene is clearly another
// one and has come to rest. Each place is approached from the far side, so that play in the lens's springs does not matter.
#include "focus.h"
#include <math.h>
#include <string.h>
enum { Black = 64, White = 1023 - Black };
static const float kMoving = 0.035f,               // mean change of the blocks from one picture to the next: something moves
                   kOther = 0.13f,                 // against the picture focused on: another scene
                   kPeak[2] = {1.2f, 1.12f},                  // the sharpest place against the least sharp one: less is noise or a flat scene
                   kDark = 0.04f,                  // brightness of the window with the sensor at its limit: below it no search, the noise would hide nearly everything
                   kSure = 9, kLeast = 1.05f;      // in little light: the peak against the noise of a place, and against the least sharp place
enum { Quiet = 10, Patience = 90, Pause = 45, Odd = 20 };          // pictures: at rest; waited for rest before going home; between searches; a new sharpness must last

void focus_view(const uint8_t *raw, const struct mode *m, struct view *v)
{
    // The middle half each way, one line in four, only the green points of it: four of them, two and two, make one value 4 points wide. The second
    // difference of these values is large at edges; every line is measured against its own brightness, so lamps that flicker do not count.
    const int left = m->width / 4 & ~7, wide = m->width / 2 & ~7, top = m->height / 4 & ~1, tall = m->height / 2 & ~1;
    const int first = m->order == 1 || m->order == 2 ? 0 : 1;                                       // the green column of an even line
    float sum[FocusDown][FocusAcross] = {{0}}, sharp[2] = {0}, light = 0;
    int cells[FocusDown][FocusAcross] = {{0}}, lines = 0;
    for (int y = 0; y < tall; y += 4) {
        const uint8_t *in = raw + (size_t)(top + y) * (size_t)m->stride + left / 4 * 5;
        const int row = y * FocusDown / tall, n = wide / 4;
        int a = 0, b = 0, all = 0;
        int p = 0, q = 0, c2 = 0;
        int64_t energy = 0, wide2 = 0;
        for (int i = 0; i < n; ++i, in += 5) {
            const int c = (in[first] << 2 | (in[4] >> 2 * first & 3)) + (in[first + 2] << 2 | (in[4] >> 2 * (first + 2) & 3)) - 2 * Black;
            const int bend = a - 2 * b + c;
            const int much = i > n / 4 && i < n * 3 / 4 ? 4 : 1;                                     // the middle counts more: what is held before the camera
            if (i > 1) energy += (int64_t)bend * bend * much;
            a = b; b = c; all += c;
            c2 += c;
            if (i & 1) {                           // the same with values 8 points wide
                const int bend2 = p - 2 * q + c2;
                if (i > 3) wide2 += (int64_t)bend2 * bend2 * much;
                p = q; q = c2; c2 = 0;
            }
            sum[row][i * FocusAcross / n] += (float)c; ++cells[row][i * FocusAcross / n];
        }
        const float mean = (float)all / (float)n;
        sharp[0] += (float)energy / (float)n / (mean * mean + 256);
        sharp[1] += (float)wide2 / (float)n / 2 / (mean * mean + 256);
        light += mean; ++lines;
    }
    const float mean = light / (float)lines;
    v->sharp[0] = sharp[0] / (float)lines; v->sharp[1] = sharp[1] / (float)lines;
    v->level = mean / (2 * White);
    for (int y = 0; y < FocusDown; ++y) for (int x = 0; x < FocusAcross; ++x)
        v->block[y][x] = cells[y][x] ? sum[y][x] / (float)cells[y][x] / (mean > 4 ? mean : 4) : 1;
}
static float differ(const struct view *a, const struct view *b)
{
    float d = 0;
    for (int y = 0; y < FocusDown; ++y) {          // each line of blocks against its own brightness: flicker again
        float p = 0, q = 0;
        for (int x = 0; x < FocusAcross; ++x) { p += a->block[y][x]; q += b->block[y][x]; }
        const float k = q > 0.01f ? p / q : 1;
        const float fair = k < 0.5f ? 0.5f : k > 2 ? 2 : k;
        for (int x = 0; x < FocusAcross; ++x) d += fabsf(a->block[y][x] - b->block[y][x] * fair);
    }
    return d / (FocusDown * FocusAcross);
}

static int inside(const struct focus *f, float p) { return p < (float)f->lens.low ? f->lens.low : p > (float)f->lens.high ? f->lens.high : (int)lroundf(p); }
static void move(struct focus *f, float to) { f->position = inside(f, to); f->wait = 1; }          // the picture on its way when the lens moves is not judged
static void hold(struct focus *f, const struct view *v)
{
    f->state = FocusHold; f->chosen = *v; f->chosenDark = f->dark; f->since = f->quiet = f->odd = 0;
}
static void home(struct focus *f)                  // nothing to be found here
{
    f->found = false;
    f->from = f->lens.home; f->state = FocusCheck; move(f, (float)f->lens.home); f->wait = 2;
}
static void land(struct focus *f, float to)
{
    f->from = inside(f, to);
    f->state = FocusLand; move(f, to - (float)f->step / 2);
}

void focus_begin(struct focus *f, const struct lens *lens)
{
    memset(f, 0, sizeof *f);
    f->lens.low = lens->low; f->lens.high = lens->high; f->lens.home = lens->home;
    f->position = lens->home;
    f->step = (lens->high - lens->low) / (FocusCoarse - 1);
    f->state = FocusSettle;
}
bool focus_busy(const struct focus *f) { return f->state != FocusSettle && f->state != FocusHold; }

static float peak(const struct focus *f, float best, double wide, bool soft)     // soft: near places count more, far ones less, none not at all
// The top of the curve that fits all places around the best one best: three alone would follow the noise.
{
    const float *const value = f->value[f->kind];
    int top = 0;
    for (int i = 1; i < f->points; ++i) if (value[i] > value[top]) top = i;
    double m[3][4] = {{0}};                        // y = c0 + c1 x + c2 x x, x from the best place, as parts of the width
    for (int i = 0; i < f->points; ++i) {
        const double x = (f->at[i] - best) / wide, w = soft ? exp(-2 * x * x) : fabs(x) <= 1, k[3] = {1, x, x * x}, y = value[i] / value[top];
        for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) m[r][c] += w * k[r] * k[c]; m[r][3] += w * k[r] * y; }
    }
    bool good = true;
    for (int i = 0; i < 3 && good; ++i) {
        good = m[i][i] > 1e-9;
        for (int r = 0; r < 3 && good; ++r) { if (r == i) continue; const double t = m[r][i] / m[i][i]; for (int c = 0; c < 4; ++c) m[r][c] -= t * m[i][c]; }
    }
    if (!good || m[2][3] / m[2][2] > -1e-6) return soft ? best : f->at[top];
    const double x = -(m[1][3] / m[1][1]) / (m[2][3] / m[2][2]) / 2;
    return (float)(best + wide * (x < -1 ? -1 : x > 1 ? 1 : x));
}

static bool taken(struct focus *f, const struct view *v)                    // the sharpness at this place; in little light the mean of two pictures
{
    float now[2] = {v->sharp[0], v->sharp[1]};
    if (f->dim) {
        f->half = !f->half;
        if (f->half) { f->pair[0] = now[0]; f->pair[1] = now[1]; return false; }
        f->spread += fabsf(now[1] - f->pair[1]);
        now[0] = (now[0] + f->pair[0]) / 2; now[1] = (now[1] + f->pair[1]) / 2;
    }
    f->at[f->points] = (float)f->position; f->value[0][f->points] = now[0]; f->value[1][f->points++] = now[1];
    return true;
}

int focus_next(struct focus *f, const struct view *v, struct light light, bool dim)
{
    const float change = f->count ? differ(&f->before, v) : 1;
    const bool moving = change > kMoving * (focus_busy(f) ? 2 : 1), same = f->gain > 0 && light.gain < f->gain * 1.2f && light.gain > f->gain / 1.2f;
    f->before = *v; ++f->count; ++f->since; ++f->pictures;
    f->dark = dim && v->level < kDark * (f->state == FocusHold && f->chosenDark ? 1.4f : 1);           // out of the dark only when it is clearly brighter
    f->quiet = moving || !same ? 0 : f->quiet + 1;
    if (!same) f->gain = light.gain;
    if (f->wait > 0) { --f->wait; return f->position; }
    if (moving && (f->state == FocusScan || f->state == FocusRefine)) {                              // the places cannot be compared any more
        f->position = f->found ? f->best : f->lens.home;
        f->wait = 2; f->state = FocusSettle; f->count = 1; f->quiet = 0;
        return f->position;
    }
    switch (f->state) {
    case FocusSettle:                              // brightness and scene come to rest first
        if (f->quiet < Quiet) {
            if (f->count > Patience) { hold(f, v); f->chosenDark = true; }                           // it never rests: stay, and look again when it does
            break;
        }
        f->pictures = 0; ++f->searches;
        if (f->dark) { home(f); break; }
        f->points = 0; f->dim = dim; f->half = false; f->spread = 0; f->state = FocusScan; move(f, (float)f->lens.low); f->wait = 2;              // the way there may be long
        break;
    case FocusScan: {
        if (!taken(f, v)) break;
        if (f->points < FocusCoarse) { move(f, (float)f->lens.low + (float)((f->lens.high - f->lens.low) * f->points) / (FocusCoarse - 1)); break; }
        int top = 0, kind = 0;
        for (; kind < 2; ++kind) {
            const float *value = f->value[kind];
            int least = top = 0;
            for (int i = 1; i < FocusCoarse; ++i) { if (value[i] > value[top]) top = i; if (value[i] < value[least]) least = i; }
            const float noise = f->spread / FocusCoarse / 1.6f;                                      // of the mean of two, from how far they are apart
            if (value[top] > value[least] * kPeak[kind]) break;
            if (kind && f->dim && value[top] > value[least] * kLeast && value[top] - value[least] > noise * kSure) break;
        }
        if (kind == 2) { home(f); break; }
        f->kind = kind;
        if (kind) {                                // little light: the noise makes tops of its own, so the whole peak is looked at, if there is only one
            const float *value = f->value[1];
            float least = value[0];
            for (int i = 1; i < FocusCoarse; ++i) least = value[i] < least ? value[i] : least;
            const float high = least + (value[top] - least) * 0.7f;
            int a = top, b = top;
            while (a && value[a - 1] > high) --a;
            while (b < FocusCoarse - 1 && value[b + 1] > high) ++b;
            const float rival = least + (value[top] - least) * 0.87f;                                // the side of a wide peak may have a bump; a second peak is nearly as high
            bool single = b - a < FocusCoarse * 2 / 3;
            for (int i = 0; i < FocusCoarse; ++i) if ((i < a - 1 || i > b + 1) && value[i] > rival) single = false;
            if (!single) { home(f); break; }
            f->best = (int)lroundf(peak(f, f->at[top], f->step * 2.6, false));
        } else f->best = (int)f->at[top];
        f->state = FocusRefine; move(f, (float)f->best - (float)f->step * (kind ? 1 : 0.5f)); f->wait = 2;
        break;
    }
    case FocusRefine: {
        static const float kPlaces[4] = {-0.5f, -0.25f, 0.25f, 0.5f};
        if (!taken(f, v)) break;
        const int next = f->points - FocusCoarse;
        if (next < 4) move(f, (float)f->best + kPlaces[next] * (float)(f->step * (f->kind ? 2 : 1)));
        else if (!f->kind) land(f, peak(f, (float)f->best, f->step * 1.1, false));
        else {                                     // noise is large here: from the whole peak's top not further than a step, a little at a time
            float to = (float)f->best;
            const float low = to - (float)f->step, high = to + (float)f->step;
            for (int i = 0; i < 3; ++i) { to = peak(f, to, f->step * 1.4, true); to = to < low ? low : to > high ? high : to; }
            land(f, to);
        }
        break;
    }
    case FocusLand:
        f->position = f->from; f->wait = 1; f->state = FocusCheck; f->found = true; f->best = f->from;
        break;
    case FocusCheck: {
        float most = 0;
        for (int i = 0; i < f->points; ++i) most = f->value[f->kind][i] > most ? f->value[f->kind][i] : most;
        if (f->found && v->sharp[f->kind] < most * 0.75f && !f->tries++) { f->state = FocusSettle; f->quiet = 0; f->count = 1; break; }      // once more, then it stays
        f->tries = 0;
        hold(f, v);
        break;
    }
    case FocusHold: {
        const float d = differ(&f->chosen, v), ratio = v->sharp[0] / (f->chosen.sharp[0] > 1e-9f ? f->chosen.sharp[0] : 1e-9f);
        if (!same) { f->odd = 0; f->chosen.sharp[0] = v->sharp[0]; }                                       // the noise is another one now
        f->odd = ratio < 0.55f || ratio > 1.9f ? f->odd + 1 : 0;
        const bool other = d > kOther || f->odd > Odd || (f->chosenDark && !f->dark);
        if (other && f->since > Pause && f->quiet >= Quiet) { f->state = FocusSettle; f->count = 1; }
        break;
    }
    }
    return f->position;
}
