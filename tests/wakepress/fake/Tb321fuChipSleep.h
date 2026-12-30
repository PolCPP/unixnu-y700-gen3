// Stands in for package/power/Tb321fuChipSleep.h: what goes down with the chip is not this test's matter, only that it comes back as often.
#pragma once
#include "kernel.h"
extern int simDown, simUp;
extern uint32_t simGic(uint32_t at);
inline uint32_t tb_load(volatile uint32_t *, uint32_t at) { return simGic(at); }
inline volatile uint32_t *tb_clock_window(uint64_t, uint64_t) { return nullptr; }
namespace chip_sleep {
namespace {
constexpr uint32_t kPlace = 7;
uint32_t simWords[1];
volatile uint32_t *gGic = simWords;
uint32_t gHow = 115, gGraphics, gKeep, gWords, gTry, gOrder;
bool gNoOuter, gOtherMost, gScreenRails, gMemoryLeast, gSameOrder;
bool ready(uint32_t) { return true; }
void down(uint32_t) { ++simDown; }
void up() { ++simUp; }
void parts(bool) {}
void report() {}
void blockers() {}
int who(bool) { return 0; }
int watch(uint32_t) { return 0; }
}
}
namespace supply {
namespace {
int gParked;
uint32_t gPower, gWhich;
volatile uint32_t *gPowerGcc;
void usb(bool) {}
void down(bool) {}
int set(uint32_t) { return 0; }
}
}
