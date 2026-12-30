// SPDX-License-Identifier: GPL-2.0-only
// The tablet's cameras through /dev/tb321fu-camera (package/camera/Tb321fuCamera.h): live raw pictures. Orders and values as in Linux
// (camcc-sm8650, i2c-qcom-cci, camss) and in the tablet's own settings lists, which are read from a file.
#pragma once
#include <stdbool.h>
#include <stdint.h>
struct mode {
    const char *name;
    int width, height, stride;                     // raw 10, packed
    int order;                                     // 0 BGGR, 1 GRBG, 2 GBRG, 3 RGGB of the picture as it arrives
    int lines;                                     // exposure at the most, in the sensor's own unit
    float sensitivity;                             // gain at the most
    float corners;                                 // how much the lens darkens the corners (0: not measured, left alone)
    float colour[9];                               // the sensor's red, green, blue to the display's, line by line
};
struct light { int exposure; float gain; };        // what the sensor is asked for
const struct mode *camera_mode(int camera);
int camera_start(int camera, const char *settings, struct light first);   // 0, or -1 with the reason on stderr
const uint8_t *camera_next(uint32_t *number, int ms);                     // the newest whole picture, valid until the call after next; NULL: none came
void camera_light(struct light);                                          // from the next picture but one
void camera_stop(void);
void camera_rescue(int camera);                                            // a program ended with this camera on: everything of it off
void camera_say(void);
