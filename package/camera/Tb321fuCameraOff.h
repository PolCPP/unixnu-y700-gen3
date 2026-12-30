// SPDX-License-Identifier: GPL-2.0-only
// The camera's part of the chip off, from whatever state a program left it in, as Qualcomm's own driver does it: sensors, receiver and writer, then the
// memory network is asked to rest and must say so, then the clocks, the power switch, the clock source. A deep sleep takes the chip's paths to the memory
// away; with this network still open the tablet never came back. Pure order, tested by webcam/test/off.c; who includes it brings Io: rd, wr, us, wait.
// Nothing of the camera's block is spoken to before its power, clock source and clocks are seen to be on.
#pragma once
#include <stdint.h>
namespace camera_off {
constexpr uint32_t kGcc = 0x100000, kPins = 0xf100000, kClocks = 0xade0000, kSource = kClocks, kPower = kClocks + 0x132bc, kPowerState = kPower + 4,
                   kReceiver = 0xaccb000, kWriter = 0xaccc400, kNetwork = 0xac1305c;
// Gates from kClocks + 0x10000 on. The first kNeeded must run to speak to receiver and network: buses, network, receiver.
constexpr uint16_t kGates[] = {0x32d0, 0x3220, 0x322c, 0x3274, 0x31bc, 0x31c8, 0x3284, 0x3050, 0x3018, 0x3024, 0x3040, 0x304c, 0x32b8,
                               0x511c, 0x5120, 0x515c, 0x5160, 0x519c, 0x51a0, 0x31e4, 0x3200, 0x3290, 0x3294};       // lanes of three cameras, control buses, two that keep time
constexpr unsigned kNeeded = 13, kAll = sizeof kGates / sizeof *kGates;
// What the gates hang on. Those that run from the clock source go back to the crystal before it stops (Linux: clk_rcg2_shared_ops).
constexpr uint16_t kRoots[] = {0x0034, 0x0018, 0x325c, 0x31a4, 0x31cc, 0x31e8, 0x104c, 0x5104, 0x5144, 0x5184, 0x3000, 0x3028};
constexpr uint16_t kSensorClocks[] = {0x5018, 0x5034, 0x506c}, kInput[] = {0x500, 0x200, 0x204}, kClear[] = {0x84, 0x14, 0x80};
constexpr uint16_t kPinPages[] = {11, 15, 109, 126};             // three resets, the enable pin of the sensors' supply chip
constexpr uint32_t pinLevel(unsigned i) { return kPins + kPinPages[i] * 0x1000u + 4; }
struct Took { uint32_t rest, off; };                             // us
enum { WentOff = 0, WasOff = 1, NotReachable = -1, NoClock = -2, Restless = -3, PowerStays = -4 };

template <class Io> __attribute__((noinline)) bool until(Io &io, uint32_t at, uint32_t mask, uint32_t value, uint32_t us)
{
    for (const uint64_t from = io.us();; io.wait(us > 1000 ? 200 : 20)) {
        if ((io.rd(at) & mask) == value) return true;
        if (io.us() - from > us) return false;
    }
}
template <class Io> __attribute__((noinline)) void bits(Io &io, uint32_t at, uint32_t mask, bool on) { io.wr(at, on ? io.rd(at) | mask : io.rd(at) & ~mask); }

// Less than half a second in all, whatever hangs. Negative: the power is still on, or nobody can tell.
template <class Io> int off(Io &io, Took &took)
{
    if (!(io.rd(kGcc + 0x26004) & 1)) return NotReachable;
    // Resets low, clocks off, then the sensors' supply chip off. Only the level of the pins: one that nobody made an output stays what it is.
    for (unsigned i = 0; i < 3; ++i) io.wr(pinLevel(i), 0);
    for (const uint16_t gate : kSensorClocks) bits(io, kClocks + 0x10000 + gate, 1, false);
    io.wait(1000);
    io.wr(pinLevel(3), 0);
    const bool powered = !(io.rd(kPower) & 1);
    if (powered) {
        if ((io.rd(kSource) & 0x80000005) != 0x80000005) return NoClock;
        bits(io, kGcc + 0x26010, 1, true), bits(io, kGcc + 0x2601c, 1, true);
        for (unsigned i = 0; i < kNeeded; ++i) {
            const uint32_t gate = kClocks + 0x10000 + kGates[i];
            bits(io, gate, 1, true);
            if (i && !until(io, gate, 0x80000000, 0, 1000)) return NoClock;        // the first says nothing about itself, as in the programs
        }
        bool rests = false;
        for (unsigned tries = 0; tries < 2 && !rests; ++tries) {
            for (const uint16_t at : kInput) io.wr(kReceiver + at, 0);     // the input first, so that what has arrived is still written
            io.wait(5000);
            io.wr(kWriter, 0);
            io.wait(1000);
            for (const uint16_t at : kClear) io.wr(kReceiver + at, 1);
            io.wr(kReceiver + 0xc, 0x11), io.wr(kReceiver + 0x10, 2);
            // "At rest" counts only from a network that was open, or if its only writer has just finished its reset.
            const bool sure = until(io, kReceiver + 0x7c, 1, 1, 100000) || io.rd(kNetwork + 4) & 1;
            const uint64_t from = io.us();
            io.wr(kNetwork, 0);
            rests = until(io, kNetwork + 4, 3, 0, 100000) && sure;
            took.rest = uint32_t(io.us() - from);
            if (!rests) io.wr(kNetwork, 1), io.wait(10000);
        }
        if (!rests) return Restless;
    }
    const uint64_t from = io.us();
    for (unsigned i = kAll; i-- > 1;) if (i < kAll - 2) bits(io, kClocks + 0x10000 + kGates[i], 1, false);
    if (powered) {
        io.wait(100);
        bits(io, kPower, 1u << 11, false);                       // else its registers would live through it
        bits(io, kPower, 1, true);
        if (!until(io, kPowerState, 1u << 15, 1u << 15, 10000)) { bits(io, kPower, 1, false); return PowerStays; }
    }
    for (unsigned i = 0; i < kAll; i = i ? i + 1 : kAll - 2) bits(io, kClocks + 0x10000 + kGates[i], 1, false);
    bits(io, kGcc + 0x26010, 1, false), bits(io, kGcc + 0x2601c, 1, false);      // 0x26004 and 0x26028 stay, as in Linux: Tb321fuRoadsEarly.h
    if (io.rd(kSource) & 5) {                                    // Linux: alpha_pll_lucid_evo_disable
        for (const uint16_t place : kRoots) {
            const uint32_t root = kClocks + 0x10000 + place;
            if (!(io.rd(root + 4) & 0x700) && !(io.rd(root) & 2)) continue;      // 2: somebody was stopped while setting it
            bits(io, root, 2, true), (void)until(io, root, 0x80000000, 0, 1000);
            io.wr(root + 4, (io.rd(root + 4) & ~0x10371fu) | 1);
            bits(io, root, 1, true), (void)until(io, root, 1, 0, 1000);
            bits(io, root, 2, false);
        }
        bits(io, kSource, 1, false), bits(io, kSource + 0x18, 7, false);
        io.wr(kSource + 4, 0);
        bits(io, kSource, 4, false);
    }
    took.off = uint32_t(io.us() - from);
    return powered ? WentOff : WasOff;
}
}   // namespace camera_off
