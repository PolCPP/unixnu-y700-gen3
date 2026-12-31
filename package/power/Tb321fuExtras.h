// SPDX-License-Identifier: BSD-2-Clause-Patent
// The switches of the light sensor, the cover and USB accessories (Tb321fuExtras.c), all off until set: sysctl or boot argument.
#ifndef TB321FU_EXTRAS_H
#define TB321FU_EXTRAS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void tb321fu_extras_start(void);                 // reads the boot arguments; Sound.cpp

void tb321fu_extras_set(uint32_t which, int32_t value);   // from the cable: 0 light, 1 cover, 2 usb, 24 to 26 charging

// kern.tb321fu_light (tb-light=): 0 off, 1 measure only, 2 the sensor for macOS
extern volatile int32_t tb321fu_light_mode;
extern volatile int32_t tb321fu_light_step;      // kern.tb321fu_light_step: percent the light may move before macOS hears of it
extern volatile int32_t tb321fu_light_mlux;      // kern.tb321fu_lux: what is measured, in thousandths of a lux; -1 nothing yet
int native_light_start(void);                    // Pointer.cpp: 0 once the sensor is there
bool native_light_post(uint32_t mlux);
bool native_light_taken(void);                   // macOS's light service runs on it

// kern.tb321fu_cover (tb-cover=): 0 off, 1 watch and log, no register written, 2 the interrupt too, still only log, 3 sleep and wake
extern volatile int32_t tb321fu_cover_mode;
extern volatile int32_t tb321fu_cover_state;     // kern.tb321fu_cover_state: -1 not known, 0 open, 1 closed
void tb321fu_cover_changed(void);                // the switch was moved; Tb321fuCover.cpp
bool tb321fu_console_user(void);                 // is the caller logged in at the screen? Tb321fuCover.cpp
void tb321fu_cover_hub(int32_t value, uint32_t message);   // the sensor hub's word on the magnet, for the log

// kern.tb321fu_usb: 0 the console has the port, 1 look and log, 2 USB 2 accessories, 3 wake the port after a start without a computer,
// 4 the same with votes for its supplies, 5 to 7 ways to be a host, 8 the console afresh, 9 the console jammed (a test), 10 the port at rest as
// after a start from storage (a test; it wakes by itself when a computer hangs on it). Goes back to 0 by itself. No boot argument.
extern volatile int32_t tb321fu_usb_mode, tb321fu_usb_auto;

// kern.tb321fu_ipi, from the cable `set ipi`: how the cores call each other, a test (UniXNU ArmCpu.cpp, armcpu_ipi_control). 0 as SPIs, as always; 1 as SGIs,
// only after 2, the probe, has passed since the start and the last sleep; 3 one SGI gets lost on purpose; 4 and 5 the cores' statistics off and on.
// Reads 1 while SGIs are used. It goes back to 0 by itself with every sleep and when an SGI is not taken in time. debug.tb321fu_ipi: the report.
void tb321fu_usb_changed(void);                  // package/usb/Tb321fuUsbWake.cpp

// kern.tb321fu_ipi_auto (Tb321fuIpiAuto.c), for root and whoever is logged in at the screen: 1 switches the above on by itself, ten seconds after this and after
// every full wake, when a probe passes; 0, as at every start, not, and off at once. Reads 2 after a strike: then nothing goes on by itself until the next start.
// kern.tb321fu_ipi=0 ends it too. Its counts since the start are the last line of debug.tb321fu_ipi.
int tb321fu_ipi_auto_set(int on);
int tb321fu_ipi_auto_get(void);
void tb321fu_ipi_auto_power(bool awake);         // Tb321fuSleep.cpp: false, a sleep begins; true, a full wake or a sleep called off
unsigned tb321fu_ipi_auto_row(char *row, unsigned size);
#ifdef __cplusplus
}
#endif
#endif
