// SPDX-License-Identifier: BSD-2-Clause-Patent
// The fast half of the USB port: the QMP PHY (0x88e8000), the PS5169 signal chip between it and the socket, and the DWC3's link. Started on the
// way into host mode, after the USB 2 half; when any step fails, all of it goes off again and the port stays a USB 2 port as before.
//
// The order of the PHY's start, of the clock hand-over and of the link settings follows bmk-keyeast/UniXNU-tb710fu (Tb710fuUsb3Phy.h and
// Tb710fuOtg.cpp, BSD-2-Clause-Patent), a tablet with the same chip; rewritten for this one. The PHY's table is this tablet's own device tree
// (ssphy@88e8000, qcom,qmp-phy-init-seq). PS5169 register facts: this tablet's published kernel and Linux's ps5169 (GPL, read, not copied).
#include <IOKit/IOLib.h>
#include <string.h>
#include "Tb321fuUsb.h"

namespace {
Registers gGcc, gDomain, gTcsr, gPhy, gCore, gPort, gSda, gScl;
bool gRunning;
bool gStays;                                                 // the controller did not let go of the PHY's clock: until the tablet starts again nobody touches that PHY
bool gRateOwed;                                              // the last change of the PHY's own clock never ended; its choice reads as done all the same

// ---- the signal chip, over its two-wire bus. The bus belongs to a serial engine that Android and the DSP share, so the two pins are taken
// for a few milliseconds as plain pins, only when the bus is quiet, and given back as they were. ----
constexpr uint32_t kTakeMask = 0x3u | 0xfu << 2 | 1u << 9, kPullUp = 3, kDrive = 1u << 9;   // pull, function (0: plain pin), output on
void line(const Registers &pin, bool high) { pin.change(0, kDrive, high ? 0 : kDrive); IODelay(5); }
bool level(const Registers &pin) { return pin.read(4) & 1; }
bool clockUp(void)
{
    line(gScl, true);
    for (unsigned i = 0; i < 100 && !level(gScl); ++i) IODelay(5);
    return level(gScl);
}
bool sendByte(uint8_t value)
{
    for (int bit = 7; bit >= 0; --bit) {
        line(gSda, value >> bit & 1);
        if (!clockUp()) return false;
        line(gScl, false);
    }
    line(gSda, true);
    const bool up = clockUp(), taken = !level(gSda);
    line(gScl, false);
    return up && taken;
}
uint8_t takeByte(void)
{
    uint8_t value = 0;
    line(gSda, true);
    for (int bit = 7; bit >= 0; --bit) {
        (void)clockUp();
        value = static_cast<uint8_t>(value << 1 | (level(gSda) ? 1 : 0));
        line(gScl, false);
    }
    line(gSda, true);                                        // the last byte: no acknowledge
    (void)clockUp();
    line(gScl, false);
    return value;
}
void begin(void) { line(gSda, true); (void)clockUp(); line(gSda, false); line(gScl, false); }
void end(void) { line(gSda, false); (void)clockUp(); line(gSda, true); }
constexpr uint8_t kChip = 0x30 << 1;
int chipRead(uint8_t reg)
{
    begin();
    const bool there = sendByte(kChip) && sendByte(reg);
    int value = -1;
    if (there) {
        begin();
        if (sendByte(kChip | 1)) value = takeByte();
    }
    end();
    return value;
}
bool chipWrite(uint8_t reg, uint8_t value)
{
    begin();
    const bool done = sendByte(kChip) && sendByte(reg) && sendByte(value);
    end();
    return done;
}
// on: two lanes for USB, turned as the plug is; off: the chip sleeps.
const char *chip(bool on, bool turned)
{
    if (!gSda.open(0x0f100000 + 56 * 0x1000, 0x1000) || !gScl.open(0x0f100000 + 57 * 0x1000, 0x1000)) return "no pins for the signal chip";
    unsigned quiet = 0;
    for (unsigned i = 0; i < 2000 && quiet < 50; ++i, IODelay(10)) quiet = level(gSda) && level(gScl) ? quiet + 1 : 0;
    if (quiet < 50) return "the signal chip's bus is busy";
    const uint32_t kept[4] = {gSda.read(0), gScl.read(0), gSda.read(4), gScl.read(4)};
    const Registers *const both[] = {&gSda, &gScl};
    for (const Registers *pin : both) {
        pin->write(4, 0);                                    // driven means low; high is the pull-up's work
        pin->change(0, kTakeMask, kPullUp);
    }
    IODelay(20);
    const char *why = nullptr;
    const int id = chipRead(0xad) << 8 | chipRead(0xac);
    if (id != 0x6987) why = "the signal chip does not answer";
    bool good = true;
    if (!why && on) {
        static const uint8_t kSettings[][2] = {
            {0x40, 0x80}, {0x04, 0x44}, {0xa0, 0x02}, {0x51, 0x87}, {0x50, 0x00}, {0x54, 0x01}, {0x5d, 0x66}, {0x52, 0x10}, {0x55, 0x00}, {0x56, 0x00},
            {0x57, 0x00}, {0x58, 0x00}, {0x59, 0x00}, {0x5a, 0x00}, {0x5b, 0x00}, {0x5e, 0x05}, {0x5f, 0x00}, {0x60, 0x00}, {0x61, 0x03}, {0x65, 0x40},
            {0x66, 0x00}, {0x67, 0x03}, {0x75, 0x0c}, {0x77, 0x00}, {0x78, 0x7c}};
        good = chipWrite(0x9d, 0x80);
        IODelay(10000);
        good = good && chipWrite(0x9d, 0x00);
        for (const auto &s : kSettings) good = good && chipWrite(s[0], s[1]);
        good = good && chipWrite(0x40, turned ? 0xd0 : 0xc0) && chipWrite(0x8d, 0x01) && chipWrite(0x90, 0x01);
    } else if (!why) {
        good = chipWrite(0x40, 0x80) && chipWrite(0x8d, 0x00) && chipWrite(0x90, 0x00);
    }
    const int mode = why ? -1 : chipRead(0x40);
    if (!why && !good) why = "the signal chip refused a setting";
    gSda.write(4, kept[2]);
    gScl.write(4, kept[3]);
    gScl.write(0, kept[1]);
    gSda.write(0, kept[0]);
    printf("tb321fu usb3: signal chip %#x, mode %#x, pins were %#x %#x: %s\n", id, mode, kept[0], kept[1], why ? why : on ? "on" : "off");
    return why;
}

// ---- the PHY ----
constexpr uint32_t kAux = 0x60, kCommonAux = 0x64, kPipe = 0x68, kPipeSource = 0x6c, kAuxCommand = 0x70, kAuxChoice = 0x74;   // from 0x139000
constexpr uint32_t kPhyReset = 0, kCommonReset = 8, kPower = 0x18, kPowerState = 0x1c;                                         // from 0x150000
constexpr uint32_t kOff = 1u << 31, kRetain = 1u << 11;
const struct { uint16_t at; uint8_t value; } kPhyTable[] = {
    {0x1000, 0xc0}, {0x1004, 0x01}, {0x1010, 0x02}, {0x1014, 0x16}, {0x1018, 0x36}, {0x101c, 0x04}, {0x1020, 0x16}, {0x1024, 0x41}, {0x1028, 0x41},
    {0x102c, 0x00}, {0x1030, 0x55}, {0x1034, 0x75}, {0x1038, 0x01}, {0x103c, 0x01}, {0x1048, 0x25}, {0x104c, 0x02}, {0x1050, 0x5c}, {0x1054, 0x0f},
    {0x1058, 0x5c}, {0x105c, 0x0f}, {0x1060, 0xc0}, {0x1064, 0x01}, {0x1070, 0x02}, {0x1074, 0x16}, {0x1078, 0x36}, {0x1080, 0x08}, {0x1084, 0x1a},
    {0x1088, 0x41}, {0x108c, 0x00}, {0x1090, 0x55}, {0x1094, 0x75}, {0x1098, 0x01}, {0x10a8, 0x25}, {0x10ac, 0x02}, {0x10bc, 0x0a}, {0x10c0, 0x01},
    {0x10cc, 0x62}, {0x10d0, 0x02}, {0x10e8, 0x0c}, {0x1110, 0x1a}, {0x1124, 0x14}, {0x1140, 0x04}, {0x1170, 0x20}, {0x1174, 0x16}, {0x11a4, 0xb6},
    {0x11a8, 0x4b}, {0x11ac, 0x37}, {0x11b4, 0x0c}, {0x1234, 0x00}, {0x1238, 0x00}, {0x123c, 0x1f}, {0x1240, 0x09}, {0x1284, 0xf5}, {0x128c, 0x3f},
    {0x1290, 0x3f}, {0x1294, 0x5f}, {0x12a4, 0x12}, {0x12e4, 0x21}, {0x1408, 0x0a}, {0x1414, 0x06}, {0x1430, 0x2f}, {0x1434, 0x7f}, {0x143c, 0xff},
    {0x1440, 0x0f}, {0x1444, 0x99}, {0x144c, 0x08}, {0x1450, 0x08}, {0x1454, 0x00}, {0x1458, 0x0a}, {0x1460, 0xa0}, {0x14d4, 0x54}, {0x14d8, 0x0f},
    {0x14dc, 0x13}, {0x14ec, 0x0f}, {0x14f0, 0x4a}, {0x14f4, 0x0a}, {0x14f8, 0x07}, {0x14fc, 0x00}, {0x1510, 0x47}, {0x151c, 0x04}, {0x1524, 0x0e},
    {0x155c, 0x3f}, {0x1560, 0xbf}, {0x1564, 0xff}, {0x1568, 0xdf}, {0x156c, 0xed}, {0x1570, 0xdc}, {0x1574, 0x5c}, {0x1578, 0x9f}, {0x157c, 0x1d},
    {0x1580, 0x3d}, {0x15a0, 0x04}, {0x15a4, 0x38}, {0x15a8, 0x0c}, {0x15b0, 0x10}, {0x15e4, 0x14}, {0x15f8, 0x08}, {0x1634, 0x00}, {0x1638, 0x00},
    {0x163c, 0x1f}, {0x1640, 0x09}, {0x1684, 0xf5}, {0x168c, 0x3f}, {0x1690, 0x3f}, {0x1694, 0x5f}, {0x16a4, 0x12}, {0x16e4, 0x05}, {0x1808, 0x0a},
    {0x1814, 0x06}, {0x1830, 0x2f}, {0x1834, 0x7f}, {0x183c, 0xff}, {0x1840, 0x0f}, {0x1844, 0x99}, {0x184c, 0x08}, {0x1850, 0x08}, {0x1854, 0x00},
    {0x1858, 0x0a}, {0x1860, 0xa0}, {0x18d4, 0x54}, {0x18d8, 0x0f}, {0x18dc, 0x13}, {0x18ec, 0x0f}, {0x18f0, 0x4a}, {0x18f4, 0x0a}, {0x18f8, 0x07},
    {0x18fc, 0x00}, {0x1910, 0x47}, {0x191c, 0x04}, {0x1924, 0x0e}, {0x195c, 0xbf}, {0x1960, 0xbf}, {0x1964, 0xbf}, {0x1968, 0xdf}, {0x196c, 0xfd},
    {0x1970, 0xdc}, {0x1974, 0x5c}, {0x1978, 0x9f}, {0x197c, 0x1d}, {0x1980, 0x3d}, {0x19a0, 0x04}, {0x19a4, 0x38}, {0x19a8, 0x0c}, {0x19b0, 0x10},
    {0x19e4, 0x14}, {0x19f8, 0x08}, {0x1cc4, 0xc4}, {0x1cc8, 0x89}, {0x1ccc, 0x20}, {0x1cd8, 0x13}, {0x1cdc, 0x21}, {0x1d88, 0x99}, {0x1d90, 0xe7},
    {0x1d94, 0x03}, {0x1db0, 0x0a}, {0x1dc0, 0x88}, {0x1dc4, 0x13}, {0x1dd0, 0x0c}, {0x1ddc, 0x4b}, {0x1dec, 0x10}, {0x1f00, 0x68}, {0x1f18, 0xf8},
    {0x1f3c, 0x07}, {0x1f40, 0x40}, {0x1f44, 0x00}, {0x120c, 0x30}, {0x160c, 0x30},
};
uint32_t gKept[8];                                           // aux, common aux, pipe source, aux choice, power, core words: user clock, link timer, sleep

bool pipeFrom(bool fast)                                     // which clock the controller's fast side runs on: the PHY's, or the USB 2 half's
{
    constexpr uint32_t kChoice = 0xf8808, kUtmi = 1u | 1u << 3, kStop = 1u << 8;
    gCore.change(kChoice, 0, kStop);
    IODelay(100);
    gCore.change(kChoice, kUtmi, fast ? 0 : kUtmi);
    IODelay(100);
    gCore.change(kChoice, kStop, 0);
    return (gCore.read(kChoice) & (kUtmi | kStop)) == (fast ? 0 : kUtmi);
}
constexpr uint32_t kUserClock = 0xc11c, kExtraInput = 0xf89e4, kLinkTimer = 0xd010, kLinkState = 0xd050;
constexpr uint32_t kForceUtmi = 1u << 26, kNoFast = 1u << 5, kTimerMask = 0xffu << 16 | 0xffu, kTimer300ns = 6u << 16 | 5u;

void phyOff(bool open = true)                                // open: its own clocks ran. Without them it must not be touched
{
    if (open) {
        gPhy.change(0x1c00, 0, 1);
        gPhy.change(0x1c44, 3, 0);
        gPhy.change(0x1c40, 1, 0);
    }
    gDomain.change(kPhyReset, 0, 1);
    gDomain.change(kCommonReset, 0, 1);
    IODelay(10);
    gGcc.change(kPipe, 1, 0);
    gGcc.change(kPipeSource, 3, gKept[2] & 3);
    gGcc.change(kCommonAux, 1, gKept[1] & 1);
    gGcc.change(kAux, 1, gKept[0] & 1);
    gDomain.change(kCommonReset, 1, 0);
    gDomain.change(kPhyReset, 1, 0);
    IODelay(10);
    gDomain.change(kPower, 1 | kRetain, gKept[4] & (1 | kRetain));
}
// The controller first goes back to the USB 2 half's clock. If it does not, the clock it runs on must not be cut.
void phyLeave(void)
{
    if (pipeFrom(false)) return phyOff();
    gStays = true;
    printf("tb321fu usb3: the clock did not change back: the PHY stays on, no USB 3 until the tablet starts again\n");
}
const char *phyOn(bool turned)
{
    if (gGcc.read(kAux) == UINT32_MAX || gDomain.read(kPower) == UINT32_MAX) return "the clock controller does not answer";
    gKept[0] = gGcc.read(kAux);
    gKept[1] = gGcc.read(kCommonAux);
    gKept[2] = gGcc.read(kPipeSource);
    gKept[3] = gGcc.read(kAuxChoice);
    gKept[4] = gDomain.read(kPower);
    // After "fastboot boot" the boot loader's PHY still runs. Nobody uses it: the controller lives on the USB 2 half's clock until pipeFrom().
    if ((gGcc.read(kPipe) & (kOff | 1)) == 1) printf("tb321fu usb3: the boot loader left the PHY running, status %#x\n", gGcc.read(kPipe));
    if (const char *why = usb3Supplies()) return why;
    gTcsr.change(0x108, 0, 1);                               // the PHY's reference clock
    gDomain.change(kPower, 1, 0);
    if (!gDomain.wait(kPowerState, 1u << 16, 1u << 16, 5000)) {
        gDomain.change(kPower, 1, gKept[4] & 1);
        return "the PHY's power domain did not come on";
    }
    gDomain.change(kPower, 0, kRetain);
    gGcc.change(kPipe, 1, 0);
    gDomain.change(kPhyReset, 0, 1);
    gDomain.change(kCommonReset, 0, 1);
    IODelay(10);
    gDomain.change(kCommonReset, 1, 0);
    gDomain.change(kPhyReset, 1, 0);
    if (!((gKept[0] | gKept[1]) & 1) && (gRateOwed || (gKept[3] & 0x71f) != 1)) {   // 19.2 MHz from the crystal, undivided
        gGcc.change(kAuxChoice, 0x71f, 1);
        gGcc.change(kAuxCommand, 0, 1);
        gRateOwed = !gGcc.wait(kAuxCommand, 1, 0, 1000);
        if (gRateOwed) { phyOff(false); return "the PHY's own clock did not take its rate"; }
    }
    gGcc.change(kAux, 0, 1);
    gGcc.change(kCommonAux, 0, 1);
    if (!gGcc.wait(kAux, kOff, 0, 1000) || !gGcc.wait(kCommonAux, kOff, 0, 1000)) { phyOff(false); return "the PHY's own clocks did not start"; }
    gGcc.change(kPipeSource, 3, 0);
    gGcc.change(kPipe, 0, 1);
    IODelay(10);
    gPhy.change(0x08, 0, 1);                                 // out of its sleep
    gPhy.change(0x1c, 0, 0xf);                               // both halves' resets are ours for now
    gPhy.write(0x10, turned ? 3 : 2);
    gPhy.write(0x00, 1);                                     // USB, no display
    gPhy.change(0x1c, 0xc, 0);
    gPhy.change(0x0c, 3, 0);
    gPhy.change(0x04, 1, 0);
    gPhy.change(0x1c40, 0, 1);
    for (const auto &s : kPhyTable) gPhy.write(s.at, s.value);
    IODelay(20);
    if (!pipeFrom(true)) { phyLeave(); return "the clock did not change over"; }
    gPhy.change(0x1c00, 1, 0);
    gPhy.change(0x1c44, 0, 3);
    IODelay(200);
    if (!gPhy.wait(0x1c14, 1u << 6, 0, 10000) || !gGcc.wait(kPipe, kOff | 1, 1, 1000)) {
        printf("tb321fu usb3: phy status %#x, pipe clock %#x\n", gPhy.read(0x1c14), gGcc.read(kPipe));
        phyLeave();
        return "the PHY did not get ready";
    }
    return nullptr;
}
}  // namespace

// The link's own settings; again after AppleUSBXHCI's reset of the controller.
void usb3Words(void)
{
    if (!gRunning) return;
    gCore.change(kUserClock, kForceUtmi, 0);
    gCore.change(kExtraInput, kNoFast, 0);
    gCore.change(kLinkTimer, kTimerMask, kTimer300ns);
}
// Before the core's own reset, with the role already set. null: the fast side runs. The port works as a USB 2 port either way.
const char *usb3Start(bool other)
{
    if (gRunning) return nullptr;
    if (gStays) return "the PHY of the last time is still on";
    if (!gGcc.open(0x139000, 0x1000) || !gDomain.open(0x150000, 0x1000) || !gTcsr.open(0x1ff1000, 0x1000) || !gPhy.open(0x88e8000, 0x3000) ||
        !gCore.open(0xa600000, 0x100000) || !gPort.open(0x0f100000 + 29 * 0x1000, 0x1000)) return "no registers";
    const uint32_t first = gPort.read(4) & 1;
    IODelay(100);
    if ((gPort.read(4) & 1) != first) return "the plug's side is not settled";
    const bool turned = (first != 0) != other;
    if (const char *why = chip(true, turned)) return why;
    gCore.change(0xc2c0, 1u << 27 | 1u << 17, 0);            // the fast PHY must not sleep while it starts
    gKept[5] = gCore.read(kUserClock) & kForceUtmi;
    gKept[6] = gCore.read(kLinkTimer) & kTimerMask;
    gKept[7] = gCore.read(kExtraInput) & kNoFast;
    if (const char *why = phyOn(turned)) {
        (void)chip(false, false);
        return why;
    }
    gRunning = true;
    usb3Words();
    printf("tb321fu usb3: on, plug side %u%s, link %#x, clock choice %#x\n", first, other ? " taken the other way" : "", gCore.read(kLinkState), gCore.read(0xf8808));
    return nullptr;
}
// A USB 2 only port must not look like a USB 3 one: a drive that sees the fast lines tries them first, and may stay there.
void usb3Quiet(void)
{
    if (gRunning || gStays || !gGcc.open(0x139000, 0x1000) || !gDomain.open(0x150000, 0x1000) || (gGcc.read(kPipe) & (kOff | 1)) != 1) return;
    gDomain.change(kPhyReset, 0, 1);
    gDomain.change(kCommonReset, 0, 1);
    IODelay(10);
    gGcc.change(kPipe, 1, 0);
    printf("tb321fu usb3: the boot loader's PHY is off\n");
}
uint32_t usb3Link(void) { return gRunning ? gCore.read(kLinkState) : 0; }
void usb3Stop(void)
{
    if (!gRunning) return;
    gRunning = false;
    gCore.change(kUserClock, kForceUtmi, gKept[5]);
    gCore.change(kExtraInput, kNoFast, gKept[7]);
    gCore.change(kLinkTimer, kTimerMask, gKept[6]);
    phyLeave();
    (void)chip(false, false);
}
