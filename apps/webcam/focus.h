// SPDX-License-Identifier: BSD-2-Clause-Patent
// Automatic focus by contrast: how sharp the middle of a raw picture is, and where the lens goes next.
#pragma once
#include "camera.h"
enum { FocusAcross = 16, FocusDown = 12, FocusCoarse = 13 };
struct view {                                      // what the search needs of one picture
    float sharp[2];                                // structure against brightness, fine and coarse; in a flat picture only the noise is left
    float level;                                   // brightness of the window, 0..1
    float block[FocusDown][FocusAcross];           // the window in coarse blocks, against its own brightness
};
struct focus {
    struct { int low, high, home; } lens;          // where it may search, and the place for when nothing can be found
    enum { FocusSettle, FocusScan, FocusRefine, FocusLand, FocusCheck, FocusHold } state;
    int position, from, wait, step, best, tries;   // from: where the final place is approached from
    int quiet, count, odd, since;
    float at[FocusCoarse + 4], value[2][FocusCoarse + 4];
    float pair[2], spread;                         // little light: two pictures a place; how far they are apart tells the noise
    int points, kind;                              // kind: which of the two the search goes by; the coarse one sees more in little light
    struct view before, chosen;                    // the picture before this one, and the one focused on
    float gain;
    bool dim, half, dark, chosenDark, found;       // dim: the sensor is at its limit; half: the first picture of a place is there; dark: no use in searching
    int pictures, searches;                        // of the last search; searches so far
};
void focus_view(const uint8_t *raw, const struct mode *, struct view *);
void focus_begin(struct focus *, const struct lens *);
int focus_next(struct focus *, const struct view *, struct light, bool dim);     // for every picture; where the lens shall be
bool focus_busy(const struct focus *);                                           // it searches: the exposure stays as it is meanwhile
