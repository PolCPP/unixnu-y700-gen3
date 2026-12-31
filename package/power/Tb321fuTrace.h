// SPDX-License-Identifier: BSD-2-Clause-Patent
// Who is late when a picture is late? The moments between two pictures, noted only while somebody reads them (sysctl debug.tb321fu_trace, for 5 s after
// each reading); otherwise one load and a branch. The reader is late.c, the judge late.py.
#ifndef TB321FU_TRACE_H
#define TB321FU_TRACE_H
#include <stdint.h>

enum : uint32_t {
    kTraceTick = 1,     // the panel's picture began about 0.1 ms ago (PanelBeat.h); the compositor's processor time so far, us
    kTraceFinger,       // fingers given to macOS: how many | x << 8 | y << 24, places 0 to 32767 of the first
    kTraceArrival,      // the compositor hands a picture over: us since it came onto the core | its waits so far << 24 | the core << 40
    kTraceJob,          // work for the graphics: the process that brought it
    kTraceDone,         // the graphics' interrupt: its status
    kTraceMark,         // a setting from the cable: which << 8 | value
    kTraceSwipe,        // the kernel's own finger begins (reports a second | ms << 8) and ends (0)
};
extern "C" volatile uint32_t tb321fu_trace_on;
extern "C" void tb321fu_trace_add(uint32_t what, uint64_t more);
static inline void tb321fu_trace(uint32_t what, uint64_t more)
{
    if (__builtin_expect(tb321fu_trace_on, 0)) tb321fu_trace_add(what, more);
}

extern "C" void tb321fu_beat_picture(void);                     // the compositor's thread hands a picture over
extern "C" bool tb321fu_beat_set(uint32_t which, uint32_t value);     // 7 a mark for the recording, 21 warm, 22 beat; false: not ours
extern "C" volatile uint32_t tb321fu_finger_beat;               // input/Pointer.cpp: 1 fingers in step with the pictures
extern "C" void tb321fu_finger_tick(void);
#endif
