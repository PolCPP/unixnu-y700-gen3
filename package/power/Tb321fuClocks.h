// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the clock drivers share. One thread (Tb321fuClocks.cpp) looks at the cores and hands the same look to the memory (Tb321fuMemory.cpp) and to
// the cores' speed (Tb321fuCpuFreq.cpp). Everything is off at first: the thread sleeps for good and no register is touched.
#ifndef TB321FU_CLOCKS_H
#define TB321FU_CLOCKS_H
#include <stddef.h>
#include <stdint.h>
#include "../CpuSpeed.h"

// The switches: sysctl debug.<name>, and at the start the boot argument in brackets. These are the values without one.
constexpr uint32_t kTbMemDefault = 0;    // tb321fu_mem [tb-mem]: 0 nothing, 1 only read and report, 2 follow the work, 3 always the highest
constexpr uint32_t kTbRestDefault = 0;   // tb321fu_mem_rest [tb-rest]: 0 leave the GPU start's standing request, 3 to 8 lower it to that rung
constexpr uint32_t kTbL3Default = 0;     // tb321fu_l3 [tb-l3]: 0 leave the shared cache's clock alone, 1 it follows the work too
constexpr uint32_t kTbQuickDefault = 0;  // tb321fu_mem_quick [tb-quick]: the memory's quick mode: 0 as found (off), 1 when a fast core waits, 2 always
constexpr uint32_t kTbCpuDefault = 0;    // tb321fu_cpu [tb-cpu]: 0 nothing, 1 only read and report, 2 gentle, 3 saving

struct TbClockLook {
    uint64_t now;                             // mach_absolute_time
    uint32_t ms;                              // since the look before
    uint32_t busy[CpuSpeed::kDomains];        // per mille, the busiest core of each speed domain
    bool lit, touched, moving;
};

// Do pictures keep coming? One alone (a clock, a blinking cursor) does not count, two close together do, until a quarter of a second without any.
class TbPictures {
    uint32_t count_ = 0, since_ = 1000, hold_ = 0;

public:
    void reset(uint32_t count) { count_ = count, since_ = 1000, hold_ = 0; }
    bool next(uint32_t count, uint32_t ms)
    {
        const uint32_t more = count - count_;
        count_ = count;
        since_ = since_ + ms > 1000 ? 1000 : since_ + ms;
        hold_ = hold_ > ms ? hold_ - ms : 0;
        if (more) {
            if (more > 1 || since_ <= 50 || hold_) hold_ = 250;
            since_ = 0;
        }
        return hold_ != 0;
    }
};

// Of the look after next, in ms; the smaller of the two is taken. 0: this part needs none.
uint32_t tb_memory_look(const TbClockLook &look, uint32_t mode, uint32_t rest, uint32_t l3, uint32_t quick, const uint32_t khz[CpuSpeed::kDomains]);
uint32_t tb_cpu_look(const TbClockLook &look, uint32_t mode);
void tb_memory_release(void);                 // everything as it was found; also before a sleep
void tb_cpu_release(void);
void tb_cpu_clocks(uint32_t khz[CpuSpeed::kDomains]);          // what each domain runs at when it works; 0 unknown
int tb_memory_text(char *text, size_t size);
int tb_cpu_text(char *text, size_t size);
volatile uint32_t *tb_clock_window(uint64_t at, uint64_t bytes);

#ifdef TB_CLOCKS_FAKE                          // the test on the computer (par/clocks/tests/drivers.cpp)
uint32_t tb_load(volatile uint32_t *base, uint32_t offset);
void tb_store(volatile uint32_t *base, uint32_t offset, uint32_t value);
#else
inline uint32_t tb_load(volatile uint32_t *base, uint32_t offset)
{
    uint32_t value;
    __asm__ volatile("ldr %w0, [%1]\n\tdsb ld" : "=r"(value) : "r"(base + offset / 4) : "memory");
    return value;
}
inline void tb_store(volatile uint32_t *base, uint32_t offset, uint32_t value)
{
    __asm__ volatile("str %w0, [%1]\n\tdsb sy" :: "r"(value), "r"(base + offset / 4) : "memory");
}
#endif

extern "C" {
void tb321fu_clocks_start(void);              // Sound.cpp's native_tb321fu_sound_start
void tb321fu_clocks_touched(void);            // Pointer.cpp: a finger or the pointer; from any thread, never waits
uint64_t tb321fu_core_idle(int cpu);          // Tb321fuCoreTimes.c
int tb321fu_core_bind(int cpu);
}
#endif
