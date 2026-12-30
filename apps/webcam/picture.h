// SPDX-License-Identifier: BSD-2-Clause-Patent
// From the sensor's raw picture to the one macOS gets, with automatic brightness and colour.
#pragma once
#include "camera.h"
enum { OutWidth = 1280, OutHeight = 720, OutBytes = OutWidth * OutHeight * 2 };
struct look {
    struct light light;                            // what the sensor is asked for next
    float digital;                                 // brightening after the sensor
    float red, blue;                               // against green
    int turn;                                      // how far the picture has to be turned clockwise to stand upright: 0, 90, 180, 270
    float mean, clipped;                           // of the last picture: 0..1 of full scale before the curve
};
void picture_begin(struct look *, const struct mode *);
void picture_make(const uint8_t *raw, const struct mode *, struct look *, uint8_t *yuyv);   // YUY2, full height of 720
void picture_say(const uint8_t *raw, const struct mode *);                                 // numbers about a raw picture, on stderr
