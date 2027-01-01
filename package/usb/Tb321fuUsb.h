// SPDX-License-Identifier: BSD-2-Clause-Patent
// USB accessories (kern.tb321fu_usb): what the two files here share, and the rules that can be tested on a computer.
#ifndef TB321FU_USB_H
#define TB321FU_USB_H
#include <stddef.h>
#include <stdint.h>

// kern.tb321fu_usb: what was asked for; goes back to 0 by itself
enum { UsbConsole = 0, UsbLook = 1, UsbHost = 2, UsbWake = 3, UsbWakeRails = 4, UsbBare = 5, UsbTurned = 6, UsbSlow = 7, UsbFresh = 8, UsbJam = 9, UsbRest = 10 };   // 5: the core is a host, nobody drives it, for tests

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
// ---- the core's words for a host that may have a hub and slow devices behind it: what the tablet's own kernel sets for this controller ----
struct HostWord { uint32_t at, mask, value; };
constexpr unsigned kHostWords = 3;
inline unsigned usbHostWords(uint32_t version, HostWord words[kHostWords])   // version: the word at 0xc1a0, "170*" is 0x3137302a
{
    // Bit 17: the steps of a control transfer go in microframes of their own, slow devices need it. Bit 14 (try again by itself) stays off: a
    // device that falls silent in the middle of a transfer then hangs the whole controller (Linux took it back in 2023).
    words[0] = {0xc12c, 1u << 17 | 1u << 14, 1u << 17};
    if (version < 0x3137302a) return 1;
    words[1] = {0xc11c, 7u << 21, 1u << 21};                                  // one clock more between packets
    words[2] = {0xc60c, 1u << 16, 1u << 16};                                  // an endpoint that always says "not now" must not block the others
    return 3;
}
constexpr bool usbConnected(uint32_t portStatus) { return portStatus != UINT32_MAX && (portStatus & 1u); }

// ---- how long host mode stays ----
struct HostStay {
    static constexpr uint32_t kFirstMs = 600000, kLaterMs = 5000;    // nothing plugged in for so long: the console gets the port back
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

// The port says "connected", but macOS has no device there: its first questions went unanswered, or a sleep lost it. After 10 s host mode starts
// afresh, 3 times at most until a device was there. The first time in the same way, then as a USB 2 port.
struct HostCare {
    uint32_t quiet = 0, tries = 0;
    bool step(uint32_t ms, bool connected, bool device)      // true: start afresh now
    {
        if (device) tries = 0;
        if (!connected || device) { quiet = 0; return false; }
        if (tries >= 3 || (quiet += ms) < 10000) return false;
        quiet = 0;
        ++tries;
        return true;
    }
};

// ---- the type-C manager's words about a socket (UCSI, connector status) ----
// An accessory hangs on it: the port should be a host. Who gives the power (bit 20) does not matter: a hub with its own supply charges the tablet.
constexpr bool socketWantsHost(uint32_t status)
{
    const uint32_t partner = status >> 29;                                     // 2: a device, 4: a cable with a device behind it
    return (status & 1u << 19) && (partner == 2 || partner == 4);
}
// One USB 2 pair for both sockets: a switch leads it to one of them, the USB 3 lines go to the first only. With accessories in both the first
// wins, as under Android. second: may the second socket be used at all. Returns the socket, or 0.
constexpr unsigned hostSocket(uint32_t first, uint32_t other, bool second) { return socketWantsHost(first) ? 1 : second && socketWantsHost(other) ? 2 : 0; }

// A computer or a charger hangs on it (the two look the same here).
constexpr bool socketHasSource(uint32_t status) { return (status & 1u << 19) && !(status & 1u << 20) && status >> 29 == 1; }

// The console's side of the cable can come out of host mode or sleep deaf: a computer is there, but not one frame number arrives. Then its USB
// side starts afresh, after 6, 12 and 24 s; no more until the computer was heard or the cable was out (a charger never says a word).
struct ConsoleCare {
    uint32_t quiet = 0, tries = 0;
    bool second(bool source, bool heard)                    // once a second; true: start it afresh now
    {
        if (!source || heard) { quiet = tries = 0; return false; }
        if (tries >= 3 || ++quiet < 6u << tries) return false;
        quiet = 0;
        ++tries;
        return true;
    }
};

// The other way to be deaf: the computer is heard, but it resets the bus again and again and never chooses our configuration, because our answers
// do not arrive. Needs no word from the type-C manager. Afresh 3 s after the first reset, 4 times at most while the resets go on.
struct ConsoleStuck {
    uint32_t seen = 0, busy = 0, calm = 0, tries = 0;
    bool second(uint32_t resets, bool configured)            // once a second; true: start it afresh now
    {
        const bool more = resets != seen;
        seen = resets;
        if (configured) { busy = calm = tries = 0; return false; }
        if (more) { calm = 0; if (!busy) busy = 1; }
        else if (++calm >= 30) { busy = tries = 0; return false; }
        if (!busy || busy++ < 4 || tries >= 4) return false;
        busy = 0;                                            // the next reset begins a new count
        ++tries;
        return true;
    }
};

// The third way: after a deep sleep with a computer on the cable (2026-12-29) everything looked right, port open, bus alive, but the controller made
// no more reports, so nothing went out or came in. Text waits and 5 s pass without a report: afresh, 3 times at most until the reports go on.
struct ConsoleMute {
    uint32_t seen = 0, quiet = 0, tries = 0;
    bool second(bool waiting, uint32_t events, bool heard)   // once a second; true: start it afresh now
    {
        if (events != seen) { seen = events; quiet = tries = 0; return false; }
        if (!waiting || !heard) { quiet = 0; return false; }
        if (tries >= 3 || ++quiet < 5) return false;
        quiet = 0;
        ++tries;
        return true;
    }
};

// Once a second: is the port awake when somebody hangs on it, and at rest when nobody does. A start from storage leaves the controller running with
// its PHY in reset (console state 1); a computer on the cable then sees nothing. A charger looks the same and gets the console as well: it pays.
struct PortCare {
    enum Do { Nothing, Wake, WakeRails, Rest };
    static constexpr uint32_t kGone = 5, kTries = 4;
    bool had = false;                                        // the type-C manager is up only later: no rest before it named a source once
    uint32_t gone = 0, tries = 0, wait = 0;
    Do second(uint32_t console, bool source)                 // console: tb321fu_usb_console_state()
    {
        if (source) {
            had = true;
            gone = 0;
            if (console != 1) { if (console == 2) tries = wait = 0; return Nothing; }
            if (wait) { --wait; return Nothing; }
            if (tries >= kTries) return Nothing;             // until the next plug
            wait = ++tries < 2 ? 1 : 30;
            return tries == 1 ? Wake : WakeRails;
        }
        tries = wait = 0;
        if (console != 2 || !had) { gone = 0; return Nothing; }
        if (++gone < kGone) return Nothing;
        gone = 0;
        return Rest;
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
extern "C" uint32_t tb321fu_usb_console_resets(bool *configured);
extern "C" bool tb321fu_usb_console_waiting(uint32_t *events);
extern "C" void tb321fu_usb_console_jam(void);               // for a test: as if stuck
// Tb321fuUsbHost.cpp
enum class Fast { No, Yes, Turned };                         // USB 3 as well; Turned: with the plug's side taken the other way
const char *usbHostEnter(bool bare, Fast fast);
const char *usbHostLeave(void);
bool usbHostConnected(void);
bool usbHostDevice(void);                                    // macOS has a device on one of the two ports
void usbHostTick(void);
void usbHostReport(void);
void usbHostPorts(uint32_t ports[2]);                        // both port status words, 0 outside host mode
// Tb321fuUsbWake.cpp: the PHY and the repeater behind it start anew and take the role the core has when they do
const char *usbPhyAgain(void);
const char *usb3Supplies(void);
// Tb321fuUsb3.cpp
const char *usb3Start(bool other);
void usb3Words(void);
void usb3Stop(void);
void usb3Quiet(void);
uint32_t usb3Link(void);
// power/Tb321fuBattery.cpp: asks the DSP what hangs on a type-C socket (1 or 2); false without an answer. Only questions.
extern "C" bool tb321fu_socket_state(unsigned socket, uint32_t words[3]);
extern "C" bool tb321fu_socket_news(void);             // something was plugged in or out since the last call
extern "C" bool tb321fu_battery_cable(void);           // the charger's own word on it, up to 10 s old
#endif
#endif
