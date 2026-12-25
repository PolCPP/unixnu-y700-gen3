// SPDX-License-Identifier: BSD-2-Clause-Patent
// The power and volume buttons, the screen's on and off, and system sleep: what the drivers in this directory share.
#ifndef TB321FU_POWER_H
#define TB321FU_POWER_H
#include <stdint.h>

// Bits of the button report (Pointer.cpp's consumer device): bit 0 Menu, unused.
#define TB_BUTTON_POWER (1u << 1)
#define TB_BUTTON_VOLUME_UP (1u << 2)
#define TB_BUTTON_VOLUME_DOWN (1u << 3)
#define TB_BUTTON_INTID (32u + 481u)   // PDC pin 1, the power chips' bus

#ifdef __cplusplus
extern "C" {
#endif
bool native_buttons_post(uint32_t buttons);          // Pointer.cpp: false while nothing listens
void tb321fu_buttons_start(void);                    // Tb321fuButtons.cpp
void tb321fu_buttons_press(uint32_t buttons);        // as if pressed and let go, from the computer
int tb321fu_buttons_sleep_check(void);               // the boot core alone, interrupts masked: 1 when the power button is or was down
bool tb321fu_buttons_ready(void);                    // the interrupt is on
bool tb321fu_buttons_proven(void);                   // and the power button was pressed at least once
void tb321fu_sleep_start(void);                      // Tb321fuSleep.cpp
void tb321fu_sleep_wake_after(uint32_t seconds);     // wake by itself after that long, for tests; 0 never
bool tb321fu_bl_screen_off(void);                    // Tb321fuBacklight.cpp: macOS turned the screen off
void tb321fu_bl_set_sleep(bool asleep);
#ifdef __cplusplus
}
#endif
#endif
