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
#define TB_COVER_INTID (32u + 623u)    // PDC pin 108, the cover's magnet on pin 65
#define TB_WORD_INTID (32u + 229u)     // the other processors' mailbox (package/audio/Tb710fuAdsp.cpp)

#ifdef __cplusplus
extern "C" {
#endif
bool native_buttons_post(uint32_t buttons);          // Pointer.cpp: false while nothing listens
void tb321fu_buttons_start(void);                    // Tb321fuButtons.cpp
void tb321fu_buttons_press(uint32_t buttons);        // as if pressed and let go, from the computer
int tb321fu_buttons_sleep_check(void);               // the boot core alone, interrupts masked: 1 when the power button is or was down, 2 for the alarm
struct tb321fu_button_look {uint32_t asked, power, volume, other, arbiter, latched, now;};   // of the last sleep: how often the line was looked at, what was seen then; the button's words at its end
void tb321fu_buttons_sleep_begin(void);              // the same: a sleep begins
bool tb321fu_buttons_sleep_end(struct tb321fu_button_look *look);   // the same: whatever ended it, was the power button pressed?
bool tb321fu_buttons_wanted(void);                   // a press asked for the screen and it is not on yet
void tb321fu_buttons_kick(void);                     // a thread: the buttons' thread looks at such a wish
uint32_t tb321fu_buttons_tell(char *text, uint32_t size);   // counters and the last press, for kern.tb321fu_wakes
bool tb321fu_sleep_under_way(void);                  // Tb321fuSleep.cpp: going to sleep, or not fully back; any context
void tb321fu_sleep_timer(void);                      // any context: a wish came or went, so the next sleep ends at once or as ever
int tb321fu_alarm_set(uint32_t seconds);             // the same: the power chip's clock alarm, 0 off
void tb321fu_alarm_line(uint32_t on);                // whether the interrupt controller lets it through, for the report
void tb321fu_alarm_report(void);
bool tb321fu_buttons_ready(void);                    // the interrupt is on
bool tb321fu_buttons_proven(void);                   // and the power button was pressed at least once
void tb321fu_sleep_start(void);                      // Tb321fuSleep.cpp
uint32_t tb321fu_sleep_count(void);                  // sleeps so far
void tb321fu_bluetooth_sleep(bool going);            // bluetooth/Tb321fuBluetooth.cpp, a thread: the link to the controller rests, and back
uint32_t tb321fu_sleep_going(void);                  // how often macOS said that it goes to sleep
int tb321fu_alarm_how(uint32_t value);               // which alarms end a test sleep (`remote.py set alarm N`, Tb321fuSleep.cpp)
void tb321fu_sleep_wake_after(uint32_t seconds);     // wake by itself after that long, for tests; 0 never
void tb321fu_sleep_look(uint32_t seconds, bool word); // a thread: every sleep from now on ends in the dark after so long (0 never), or at a word of the battery's processor
uint32_t tb321fu_sleep_looked(void);                 // what ended the last one: 1 that time, 2 that word, 0 something else
bool tb321fu_bl_screen_off(void);                    // Tb321fuBacklight.cpp: macOS turned the screen off
void tb321fu_bl_set_sleep(bool asleep);
void tb321fu_cover_going(bool sleeping, uint32_t testAfter);   // Tb321fuCover.cpp: into sleep, and back
void tb321fu_cover_sleep_begin(void);                // the boot core alone, interrupts masked
int tb321fu_cover_sleep_check(void);                 // the same: 1 when the cover was opened
bool tb321fu_cover_late(void);                       // it was opened on the way into the last sleep
bool tb321fu_cover_shut(void);                       // the cover holds the touch screen still; also for input/Touch.cpp
// Tb321fuNight.cpp: what a sleep turns down beside the cores
void tb321fu_night_start(void);
void tb321fu_night_going(bool sleeping);             // a thread: about to sleep, and back
void tb321fu_night_last(void);                      // all programs have answered: the graphics may rest
void tb321fu_night_down(void);                       // the boot core alone, interrupts masked: the last thing before the wait
void tb321fu_night_up(void);                         // the same: the first thing after it
void tb321fu_night_tick(void);                       // the same: now and then in between
extern bool tb321fu_night_restless;                  // the graphics were still on their way as the system went to sleep: nothing they need may go down
int tb321fu_night_set(uint32_t value);               // kern.tb321fu_night
// Tb321fuScreen.cpp: the screen's electronics; the same four moments
int tb321fu_screen_set(uint32_t value);
void tb321fu_screen_going(bool sleeping);
void tb321fu_nap_start(void);
void tb321fu_screen_start(void);                    // tells where the start before stopped, if it did in there
uint32_t tb321fu_screen_trail_now(void);
uint64_t tb321fu_screen_trail_place(void);        // where the place is kept, physical; 0: no trail now
void tb321fu_screen_trail(uint32_t place);          // 1 display down, 2 all down, 3 awake, 4 requests back, 5 memory and paths back, 6 display back, 7 picture back, 8 threads run, 20 the firmware gave the core back
void tb321fu_screen_note(uint32_t n, uint32_t value);   // one of 24 words beside the trail, shown at the next start; the boot core alone
void tb321fu_screen_down(void);
void tb321fu_screen_up(void);
unsigned tb321fu_screen_dark(void);                  // its power is off, and 1: its memory path's requests may go too, 2: also its rails
#ifdef __cplusplus
}
#endif
#endif
