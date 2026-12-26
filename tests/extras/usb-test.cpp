// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host test of package/usb/Tb321fuUsb.h: the DMA map, the port writes, how long host mode stays, the repeater's pin.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../../package/usb/Tb321fuUsb.h"

// What an SMMU would make of an address with this map: level 1 of 4 KB tables, 36 bits in.
static bool walk(uint64_t address, uint64_t &out)
{
    const unsigned in = 64 - (kMapTcr & 63);
    if (in < 64 && address >> in) return false;
    const uint64_t word = usbMapWord(static_cast<unsigned>(address >> 30));
    if ((word & 3) != 1 || !(word & 1 << 10)) return false;
    assert((word >> 6 & 3) == 1 && (word >> 8 & 3) == 3 && (word >> 2 & 7) == 0 && (word & 1 << 11) && (word >> 53 & 3) == 3);
    out = (word & 0xffffc0000000ull) | (address & 0x3fffffff);
    return true;
}

int main()
{
    uint64_t out = 0;
    assert((64 - (kMapTcr & 63)) == 36 && kMapWords == 1u << (36 - 30));
    for (uint64_t address : {0x80000000ull, 0xa0001234ull, 0xffffffffull, 0x100000000ull, 0x8fffffff0ull, 0xfffffffffull}) assert(walk(address, out) && out == address);
    assert(!walk(0xa600000, out) && !walk(0x15000000, out) && !walk(0x7fffffff, out) && !walk(0x1000000000ull, out));

    // suspend is dropped, everything else about the port goes through; link sleep never gets armed
    assert(usbPortWrite(0x400, 1u << 16 | 3u << 5 | 1u << 9) == 1u << 9);
    for (uint32_t value : {1u << 4 | 1u << 9, 1u << 16 | 0u << 5 | 1u << 9, 1u << 16 | 15u << 5, 3u << 5, 0xfe0000u}) assert(usbPortWrite(0x400, value) == value);
    assert(usbPortWrite(0x404, 0x1ffff) == 0xffff && usbPortWrite(0x414, 0xffffffff) == 0xfffe0000);
    for (uint32_t at : {0u, 0x18u, 0x38u, 0x408u, 0x410u, 0x3fcu}) assert(usbPortWrite(at, 0x10060) == 0x10060);
    assert(usbConnected(0x203) && !usbConnected(0x2a0) && !usbConnected(UINT32_MAX));

    HostStay first;   // nothing ever comes: 10 min
    unsigned ms = 0;
    while (!first.step(500, false, true)) ms += 500;
    assert(ms == 599500);
    HostStay used;    // a hub is swapped within 5 s: stays; then it is gone
    for (int i = 0; i < 1000; ++i) assert(!used.step(500, true, true));
    for (int i = 0; i < 9; ++i) assert(!used.step(500, false, true));
    assert(!used.step(500, true, true));
    ms = 0;
    while (!used.step(500, false, true)) ms += 500;
    assert(ms == 4500);
    // what the type-C manager said on 2026-12-26: a Mac, the SanDisk, nothing
    assert(!socketWantsHost(0x202b5a46) && socketWantsHost(0x403d5a46 ) && !socketWantsHost(0));
    HostStay off;     // switched off while something is plugged in: only once it is unplugged
    for (int i = 0; i < 1000; ++i) assert(!off.step(500, true, false));
    assert(off.step(500, false, false));

    assert(repeaterState(1, 2, 0x80, 0x80) == Repeater::Running && repeaterState(0, 2, 0, 0x80) == Repeater::Reset);
    assert(repeaterState(1, 0, 0, 0x80) == Repeater::Running && repeaterState(1, 1, 0x80, 0) == Repeater::Unknown);
    assert(repeaterState(-1, 1, 0x80, 0x80) == Repeater::Unknown);
    // sources and the console's care
    assert(socketHasSource(1u << 19 | 1u << 29) && !socketHasSource(1u << 19 | 1u << 20 | 1u << 29) && !socketHasSource(1u << 29) && !socketHasSource(1u << 19 | 2u << 29));
    {
        ConsoleCare c;
        unsigned at[8] = {}, n = 0;
        for (unsigned t = 1; t <= 600; ++t) if (c.second(true, false)) at[n++] = t;
        assert(n == 3 && at[0] == 6 && at[1] == 18 && at[2] == 42);
        assert(!c.second(true, true));
        for (unsigned t = 1; t <= 5; ++t) assert(!c.second(true, false));
        assert(c.second(true, false));
        assert(!c.second(false, false) && c.tries == 0);
    }
    printf("usb map, port writes, stay and repeater: ok\n");
}
