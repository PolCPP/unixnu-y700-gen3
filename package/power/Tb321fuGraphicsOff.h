// SPDX-License-Identifier: BSD-2-Clause-Patent
// The graphics altogether off while the memory rests: with their clocks and base supply (CX) left on, the chip never comes back once the memory's road is given up (found
// with Tb321fuNap.h, 2026-12-27; off, it rests and wakes). gpu/GpuRest.h comes first and takes the controller's own requests back; afterwards its firmware starts anew.
// The boot core alone, interrupts masked. Registers: facts from Linux (gcc-sm8650.c, gpucc-sm8650.c, arm-smmu.h), the order as its driver lets them go. Included once, by Tb321fuChipSleep.h.
#pragma once
namespace graphics_off {
namespace {
constexpr uint32_t kGccClocks[3] = {0x154, 0x10, 0x18}, kOwnClocks[7] = {0x9150, 0x913c, 0x9148, 0x93e8, 0x914c, 0x9160, 0x900c}, kTables = 0x7000, kBase = 0x9108;
constexpr uint32_t kBankWords[8] = {0x04, 0x10, 0x20, 0x24, 0x30, 0x38, 0x3c, 0x00};    // of a table bank, the switch last
constexpr uint32_t kGlobalWords[6] = {0x800, 0x804, 0xc00, 0xc04, 0x1000, 0x1004}, kWords = 6 + 16;
volatile uint32_t *gGcc, *gOwn, *gMmu;
uint32_t gWas[11], gKept[kWords], gBanks, gLost, gFirst, gGood, gUs[2], gBaseWas, gBaseOff;
bool gOff;
uint64_t now() { uint64_t t, hz; __asm__ volatile("isb\n\tmrs %0, cntvct_el0\n\tmrs %1, cntfrq_el0" : "=r"(t), "=r"(hz)); return t / (hz / 1000000); }
bool ready() {
    if (!gGcc) gGcc = tb_clock_window(0x00171000, 0x1000);
    if (!gOwn) gOwn = tb_clock_window(0x03d90000, 0xa000);
    if (!gMmu) gMmu = tb_clock_window(0x03da0000, 0x40000);
    return gGcc && gOwn && gMmu;
}
bool waits(volatile uint32_t *block, uint32_t at, bool set, uint32_t us) {
    for (uint32_t k = 0; k < us; ++k) { if (tb_load(block, at) >> 31 == set) return true; IODelay(1); }
    return false;
}
// Place n of what goes: the clocks in order, the tables' clock last.
volatile uint32_t *place(uint32_t n, uint32_t &at) { at = n < 3 ? kGccClocks[n] : n < 10 ? kOwnClocks[n - 3] : kTables; return n < 3 ? gGcc : gOwn; }
uint32_t word(uint32_t n) { return n < 6 ? kGlobalWords[n] : gBanks + 0x1000 * ((n - 6) / 8) + kBankWords[(n - 6) % 8]; }
// what: 1 the clocks to the memory, 2 its own, 4 the tables' clock and the base supply.
void off(uint32_t what) {
    if (gOff || !gGcc || !gOwn || !gMmu || !what) return;
    const uint64_t from = now();
    const uint32_t id = tb_load(gMmu, 0x24);
    gBanks = (2u << (id >> 28 & 7)) * (id >> 31 ? 0x10000 : 0x1000);
    if (gBanks > 0x3e000) gBanks = 0;
    for (uint32_t n = 0; n < kWords; ++n) gKept[n] = gBanks ? tb_load(gMmu, word(n)) : 0;
    gGood = gLost = gFirst = 0;
    for (uint32_t n = 0; n < 11; ++n) {
        uint32_t at;
        volatile uint32_t *const block = place(n, at);
        gWas[n] = 0;
        if (!(what & (n < 3 ? 1u : n < 10 ? 2u : 4u))) continue;
        gWas[n] = tb_load(block, at);
        if (!(gWas[n] & 1)) { gGood |= 1u << n; continue; }
        tb_store(block, at, gWas[n] & 0x7ffffffe);
        __asm__ volatile("dsb sy");
        gGood |= uint32_t(waits(block, at, true, 500)) << n;
    }
    gBaseWas = tb_load(gOwn, kBase);
    if (what & 4 && !(gBaseWas & 1)) {
        tb_store(gOwn, kBase, (gBaseWas & 0x7fffffff) | 1);
        __asm__ volatile("dsb sy");
        gGood |= uint32_t(waits(gOwn, kBase, false, 1500)) << 11;
    }
    gBaseOff = tb_load(gOwn, kBase);
    gUs[0] = uint32_t(now() - from);
    gOff = true;
}
void on() {
    if (!gOff) return;
    const uint64_t from = now();
    if ((gBaseOff ^ gBaseWas) & 1) {
        tb_store(gOwn, kBase, gBaseWas & 0x7ffffffe);
        __asm__ volatile("dsb sy");
        gGood |= uint32_t(waits(gOwn, kBase, true, 1500)) << 12;
        IODelay(2);
    }
    for (uint32_t n = 11; n-- > 0;) {
        uint32_t at;
        volatile uint32_t *const block = place(n, at);
        if (!(gWas[n] & 1)) continue;
        tb_store(block, at, gWas[n] & 0x7fffffff);
        __asm__ volatile("dsb sy");
        (void)waits(block, at, false, 200);
    }
    // The address tables' registers are kept by the block (bit 11 of its supply's switch); what was lost all the same is put back. What they had looked up is not to be trusted.
    for (uint32_t n = 0; gBanks && n < kWords; ++n) {
        if (tb_load(gMmu, word(n)) == gKept[n]) continue;
        if (!gLost++) gFirst = word(n);
        tb_store(gMmu, word(n), gKept[n]);
    }
    for (uint32_t bank = 0; gBanks && bank < 2; ++bank) {
        tb_store(gMmu, gBanks + 0x1000 * bank + 0x618, 0);
        tb_store(gMmu, gBanks + 0x1000 * bank + 0x7f0, 0);
        for (uint32_t k = 0; k < 1000 && tb_load(gMmu, gBanks + 0x1000 * bank + 0x7f4) & 1; ++k) IODelay(1);
    }
    __asm__ volatile("dsb sy");
    gUs[1] = uint32_t(now() - from);
    gOff = false;
}
void report() {
    if (!gUs[0]) return;
    printf("[TB321FU-SLEEP] the graphics off: %x in %u us, power %08x then %08x, back in %u us, table registers lost %u (first %x), banks at %x\n", gGood, gUs[0], gBaseWas, gBaseOff, gUs[1], gLost, gFirst, gBanks);
    gUs[0] = 0;
}
}   // namespace
}   // namespace graphics_off
extern "C" int tb321fu_graphics_off(uint32_t what) {           // Tb321fuNap.h; 128: make ready, a thread
    if (what == 128) return graphics_off::ready() ? 0 : -12;
    graphics_off::off(what);
    return int(graphics_off::gGood);
}
