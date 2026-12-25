// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef TB321FU_INPUT_H
#define TB321FU_INPUT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// A pointer report: buttons as a mask, x and y from 0 to 0x7fff over the screen. False while macOS does not listen yet.
bool native_pointer_post(uint32_t buttons, uint32_t x, uint32_t y);
// Every finger on the panel at this moment, in the touch chip's places; none when all are up.
struct native_finger {
    int id, x, y;
};
enum {kNativeTouchWidth = 16001, kNativeTouchHeight = 25601};
bool native_screen_post(const struct native_finger *fingers, unsigned count);
bool native_screen_wanted(void);        // the fingers go to the touch screen, not to the pointer
void native_tb321fu_touch_start(void);
#ifdef __cplusplus
}
#endif
#endif
