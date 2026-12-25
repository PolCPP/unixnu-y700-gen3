// SPDX-License-Identifier: BSD-2-Clause-Patent
// USB accessories (kern.tb321fu_usb): what the two files here share, and the rules that can be tested on a computer.
#ifndef TB321FU_USB_H
#define TB321FU_USB_H
#include <stddef.h>
#include <stdint.h>

// kern.tb321fu_usb: what was asked for; goes back to 0 by itself
enum { UsbConsole = 0, UsbLook = 1, UsbHost = 2, UsbWake = 3, UsbWakeRails = 4 };

// ---- the SMMU's identity map for the controller's stream: the first 64 GB of addresses but the first 2 (registers), 1 GB a word ----
constexpr unsigned kMapWords = 64;
constexpr uint64_t usbMapWord(unsigned gigabyte)
{
    // block, normal memory (attribute 0), read and write, inner shareable, accessed, not global, never code
    return gigabyte < 2 || gigabyte >= kMapWords ? 0 : (static_cast<uint64_t>(gigabyte) << 30) | 1u | 1u << 6 | 3u << 8 | 1u << 10 | 1u << 11 | 3ull << 53;
}
// 36 bits of address in, 4 KB tables from level 1, walks cached and inner shareable, no second table
constexpr uint32_t kMapTcr = 28u | 1u << 8 | 1u << 10 | 3u << 12 | 1u << 23;
constexpr uint32_t kMapTcr2 = 2u | 7u << 15;                              // 40 bits out
constexpr uint32_t kMapControl = 1u | 1u << 1 | 1u << 2 | 1u << 5 | 1u << 8 | 1u << 12;   // on; faults end the access and do not stall

// ---- the xHCI driver's register writes: what the tablet's device tree switches off for this controller ----
constexpr uint32_t kPortBase = 0x400;     // from the operational registers; one port each 16 bytes: 0 is USB 2, 1 is USB 3
inline uint32_t usbPortWrite(uint32_t atOperational, uint32_t value)
{
    if (atOperational == kPortBase && (value & 1u << 16) && ((value >> 5) & 15u) == 3u) return value & ~(1u << 16 | 15u << 5);   // no suspend (U3)
    if (atOperational == kPortBase + 4) return value & ~(1u << 16);           // "snps,usb2-lpm-disable": no hardware link sleep
    if (atOperational == kPortBase + 16 + 4) return value & ~0x1ffffu;        // "snps,dis-u1/u2-entry-quirk"
    return value;
}
constexpr bool usbConnected(uint32_t portStatus) { return portStatus != UINT32_MAX && (portStatus & 1u); }

// ---- how long host mode stays ----
struct HostStay {
    static constexpr uint32_t kFirstMs = 90000, kLaterMs = 20000;   // nothing plugged in for so long: the console gets the port back
    uint32_t alone = 0;
    bool seen = false;
    // true once: leave host mode. wanted: the switch still says host
    bool step(uint32_t ms, bool connected, bool wanted)
    {
        if (connected) { alone = 0; seen = true; return false; }
        alone += ms;
        return !wanted || alone >= (seen ? kLaterMs : kFirstMs);
    }
};

// ---- the PMIC pin that holds the repeater in reset (PM8550VS C, GPIO 4; "low" resets) ----
enum class Repeater { Unknown, Reset, Running };
constexpr Repeater repeaterState(int level, int mode, int source, int enable)
{
    if (level < 0 || mode < 0 || source < 0 || enable < 0) return Repeater::Unknown;
    if (!(enable & 0x80)) return Repeater::Unknown;                            // the pin is off: only the board's own resistor decides
    if (mode & 3) return source & 0x80 ? Repeater::Running : Repeater::Reset;  // driven: 1 out, 2 in and out
    return level & 1 ? Repeater::Running : Repeater::Reset;
}

#ifdef KERNEL
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
class Registers {   // one window of device registers; plain 32 bit loads and stores
    IOMemoryMap *map = nullptr;
    volatile uint32_t *at = nullptr;
public:
    bool open(uint64_t physical, uint32_t bytes)
    {
        if (at) return true;
        IODeviceMemory *range = IODeviceMemory::withRange(physical, bytes);
        map = range ? range->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
        OSSafeReleaseNULL(range);
        at = map ? reinterpret_cast<volatile uint32_t *>(map->getVirtualAddress()) : nullptr;
        return at != nullptr;
    }
    uint32_t read(uint32_t offset) const { return at[offset / 4]; }
    volatile uint32_t *address(uint32_t offset) const { return at + offset / 4; }
    void write(uint32_t offset, uint32_t value) const
    {
        at[offset / 4] = value;
        __asm__ volatile("dsb sy" ::: "memory");
    }
    void change(uint32_t offset, uint32_t clear, uint32_t set) const { write(offset, (read(offset) & ~clear) | set); }
    bool wait(uint32_t offset, uint32_t mask, uint32_t want, uint32_t us) const
    {
        for (uint32_t waited = 0;; waited += 10) {
            if ((read(offset) & mask) == want) return true;
            if (waited >= us) return false;
            IODelay(10);
        }
    }
};
// osfmk/arm64/tb321fu_usb_console.c (patches/tb321fu-usb-host.patch)
extern "C" uint32_t tb321fu_usb_console_state(void);          // 0 not asked for, 1 refused, 2 has the controller, 3 lent it
extern "C" const char *tb321fu_usb_console_open(void);        // these three: null, or why not
extern "C" const char *tb321fu_usb_console_lend(uint32_t *bank);
extern "C" const char *tb321fu_usb_console_return(void);
// Tb321fuUsbHost.cpp
const char *usbHostEnter(void);
const char *usbHostLeave(void);
bool usbHostConnected(void);
void usbHostTick(void);
void usbHostReport(void);
#endif
#endif
