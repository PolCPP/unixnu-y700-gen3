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
struct lens {                                      // its motor, from the part "[NAME lens]" of the settings; positions are the motor's current, 0 is at rest
    int low, high;                                 // where a picture can be sharp
    int home;                                      // 50 cm if the settings have the calibration, else the middle
    int fixed;                                     // the one place it shall stay at, -1: find it
};
const struct mode *camera_mode(int camera);
const struct lens *camera_lens(void);                                     // of the camera that is on; NULL: it has none, or not the one the settings name
void camera_focus(int position);
int camera_start(int camera, const char *settings, struct light first);   // 0, or -1 with the reason on stderr
const uint8_t *camera_next(uint32_t *number, int ms);                     // the newest whole picture, valid until the call after next; NULL: none came
void camera_light(struct light);                                          // from the next picture but one
int camera_slot(int *behind);                                             // where the last picture lay, and how many pictures the writer was behind the address it was given
void camera_stop(void);                                                   // sensor and receiver off; the next start is quick
int camera_off(void);                                                     // after it: all of the camera's part of the chip, as a deep sleep needs it; 0 also if it was off
void camera_rescue(int camera, const char *settings);                      // a program ended with this camera on: everything of it off
void camera_say(void);
