// SPDX-License-Identifier: BSD-2-Clause-Patent
// The switch kern.tb321fu_usb and what stands around host mode: a look at the port's power, clocks and PHY that writes nothing, and the way
// to wake the controller after a start of the tablet by itself. The boot loader then hands it over switched off (it only starts USB for its
// fastboot screen), the console leaves it so, and no port appears on the computer.
//
// Register facts: Linux's gcc-sm8650, tcsrcc-sm8650, phy-snps-eusb2, pinctrl-spmi-gpio and rpmh-regulator (GPL, read, not copied) and this
// tablet's device tree. Of these only power domain, clocks, PHY and, with switch position 4, the PHY's four supplies are written, all of
// them the application processor's own. The repeater's reset pin and settings belong to a PMIC and to a bus shared with the DSP: read only.
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <kern/thread.h>
#include <string.h>
#include "../audio/QcomRpmh.h"
#include "../power/Tb321fuExtras.h"
#include "Tb321fuUsb.h"

extern "C" void native_tb321fu_rsc_lock(bool take);          // Sound.cpp
extern "C" uint32_t tb710fu_rpmh_irq_update(uintptr_t address, uint32_t mask, uint32_t value);

namespace {
Registers gGcc, gPhyReset, gTcsr, gPhy, gCore;
constexpr uint32_t kReset = 0, kDomain = 4, kDomainState = 8, kRateCommand = 0x2c, kRateChoice = 0x30;   // from 0x139000, gcc
struct Branch { uint32_t at; bool voted; const char *name; };
constexpr Branch kBranches[] = {{0x88, true, "config bus"}, {0x8c, true, "memory bus"}, {0x18, false, "core"}, {0x24, false, "sleep"}, {0x28, false, "utmi"}};
constexpr uint32_t kBranchCount = sizeof(kBranches) / sizeof(kBranches[0]);
constexpr uint32_t kClockRef = 0x118;                        // tcsr usb2 clkref, from 0x1ff1000

bool running(const Branch &b)
{
    const uint32_t v = gGcc.read(b.at);
    return !(v >> 31) || (b.voted && (((v >> 28) & 7) == 2 || (v & 3) == 3));
}
bool powered(void) { return (gGcc.read(kDomainState) & 1u << 16) && !(gGcc.read(kDomain) & 1); }
bool allRunning(void)
{
    for (const Branch &b : kBranches) if (!running(b)) return false;
    return true;
}
bool windows(void)
{
    return gGcc.open(0x139000, 0x1000) && gPhyReset.open(0x112000, 0x1000) && gTcsr.open(0x1ff1000, 0x1000) && gPhy.open(0x88e3000, 0x1000) &&
           gCore.open(0xa600000, 0x100000);
}

// ---- one PMIC pin, read through the arbiter's observer channel, as Tb321fuButtons.cpp does ----
int pmicRead(uint32_t apid, uint8_t address)
{
    static Registers observer;
    if (!observer.open(0x0c440000, 0x40000) || (apid + 1) * 0x20 > 0x40000) return -1;
    const uint32_t channel = apid * 0x20;
    observer.write(channel, 1u << 27 | static_cast<uint32_t>(address) << 4);
    if (!observer.wait(channel + 8, 1, 1, 2000) || (observer.read(channel + 8) & 0xe)) return -1;
    return static_cast<int>(observer.read(channel + 0x18) & 0xff);
}
Repeater repeater(void)
{
    static Registers arbiter;
    if (!arbiter.open(0x0c400000, 0x4000)) return Repeater::Unknown;
    const uint32_t version = arbiter.read(0), count = arbiter.read(4) & 0x7ff;
    if (version < 0x70000000 || version >= 0x80000000 || count > 0x800) return Repeater::Unknown;
    for (uint32_t apid = 0; apid < count; ++apid) {
        if (((arbiter.read(0x2000 + 4 * apid) >> 8) & 0xfff) != 0x28b) continue;   // PMIC 2, 0x8b00
        const int level = pmicRead(apid, 0x10), mode = pmicRead(apid, 0x40), source = pmicRead(apid, 0x44), enable = pmicRead(apid, 0x46);
        const Repeater state = repeaterState(level, mode, source, enable);
        printf("tb321fu usb: repeater reset pin: level %#x mode %#x source %#x enable %#x: %s\n", level, mode, source, enable,
               state == Repeater::Running ? "running" : state == Repeater::Reset ? "held in reset" : "not known");
        return state;
    }
    printf("tb321fu usb: repeater reset pin: not ours to read\n");
    return Repeater::Unknown;
}


// The repeater's reset pin low and high again. Only when the arbiter gives that pin to this processor and it is an output now.
bool repeaterAgain(void)
{
    static Registers arbiter, owners, channels;
    if (!arbiter.open(0x0c400000, 0x4000) || !owners.open(0x0c42d000, 0x2000)) return false;
    const uint32_t version = arbiter.read(0), count = arbiter.read(4) & 0x7ff;
    if (version < 0x70000000 || version >= 0x80000000) return false;
    for (uint32_t apid = 0; apid < count && apid < 0x400; ++apid) {
        if (((arbiter.read(0x2000 + 4 * apid) >> 8) & 0xfff) != 0x28b) continue;
        const uint32_t owner = owners.read(4 * apid) & 7;
        const int mode = pmicRead(apid, 0x40), source = pmicRead(apid, 0x44), enable = pmicRead(apid, 0x46);
        if (owner || mode < 0 || !(mode & 3) || source != 0x80 || enable < 0 || !(enable & 0x80)) {
            printf("tb321fu usb: repeater not reset: owner %u mode %#x source %#x enable %#x\n", owner, mode, source, enable);
            continue;
        }
        if (!channels.open(0x0c500000, 0x400000)) return false;
        const auto put = [&](uint32_t value) {
            channels.write(0x1000 * apid + 0x10, value);
            channels.write(0x1000 * apid, 0x44u << 4);        // extended write, long address, one byte
            return channels.wait(0x1000 * apid + 8, 1, 1, 10000) && !(channels.read(0x1000 * apid + 8) & 0xe);
        };
        const bool low = put(0);
        IOSleep(2);
        const bool high = put(0x80);
        IOSleep(5);
        printf("tb321fu usb: repeater reset: low %u high %u, level %#x\n", low, high, pmicRead(apid, 0x10));
        return low && high;
    }
    return false;
}

// What the DSP says about both sockets.
void sockets(void)
{
    for (unsigned n = 1; n <= 2; ++n) {
        uint32_t w[3] = {};
        if (!tb321fu_socket_state(n, w)) {
            printf("tb321fu usb: socket %u: no answer, cci %#x\n", n, w[2]);
            continue;
        }
        static const char *const kPartner[] = {"none", "computer or charger", "accessory", "cable", "cable and accessory", "debug", "audio", "?"};
        printf("tb321fu usb: socket %u: %s, power %s, partner %s, mode %u, words %#x %#x %#x\n", n, w[0] & 1u << 19 ? "connected" : "empty",
               w[0] & 1u << 20 ? "given" : "taken", kPartner[w[0] >> 29], (w[0] >> 16) & 7, w[0], w[1], w[2]);
    }
}

// Writes nothing. The PHY's words are read only with the clocks on.
void look(void)
{
    static const char *const kConsole[] = {"not asked for", "refused", "has the port", "lent the port"};
    printf("tb321fu usb: console %s, power %#x/%#x, rate %#x/%#x, reset %#x, phy reset %#x, clkref %#x/%#x\n", kConsole[tb321fu_usb_console_state() & 3],
           gGcc.read(kDomain), gGcc.read(kDomainState), gGcc.read(kRateCommand), gGcc.read(kRateChoice), gGcc.read(kReset), gPhyReset.read(0),
           gTcsr.read(kClockRef), gTcsr.read(0x108));
    for (const Branch &b : kBranches) printf("tb321fu usb: clock %s %#x %s\n", b.name, gGcc.read(b.at), running(b) ? "on" : "OFF");
    (void)repeater();
    sockets();
    if (!powered() || !allRunning() || !(gTcsr.read(kClockRef) & 1)) return;
    static const uint16_t kWords[] = {0x3c, 0x50, 0x54, 0x58, 0x5c, 0x60, 0x64, 0x68, 0x6c, 0x70, 0x78, 0x7c, 0x94, 0x98, 0xb8};
    char line[200];
    int used = 0;
    for (uint16_t at : kWords) used += scnprintf(line + used, sizeof(line) - static_cast<size_t>(used), " %x=%02x", at, gPhy.read(at));
    printf("tb321fu usb: phy%s\n", line);
    printf("tb321fu usb: core id %#x role %#x port %#x state %#x\n", gCore.read(0xc120), gCore.read(0xc110), gCore.read(0xc200), gCore.read(0xc70c));
}

// ---- the PHY's supplies, voted for as the tablet's own device tree has them ----
struct Rail { const char *name; uint32_t millivolts; };
constexpr Rail kRails[] = {{"ldoi1", 880}, {"ldoi3", 1200}, {"ldob15", 1800}, {"ldob5", 3104}};
constexpr Rail kFastRails[] = {{"ldog3", 880}, {"ldoi3", 1200}};   // the fast PHY's, up to 47 mA: full power, never the saving mode
constexpr uint32_t kTcs = 2, kTcsAt = 0xd00, kDbBytes = 0x20000;   // group 0 is the graphics', 1 the sound's
const char *vote(const Rail *rails, unsigned count, bool full)
{
    static Registers rsc, database;
    if (!rsc.open(0x17a20000, 0x2000) || !database.open(0x81c60000, kDbBytes)) return "no registers for the supplies";
    uint8_t *copy = static_cast<uint8_t *>(IOMallocData(kDbBytes));
    if (!copy) return "no memory";
    for (uint32_t i = 0; i < kDbBytes; i += 4) {
        const uint32_t word = database.read(i);
        memcpy(copy + i, &word, 4);
    }
    QcomRpmhResource found[4];
    bool all = true;
    for (unsigned i = 0; i < count; ++i) all = all && qcom_cmd_db_find(copy, kDbBytes, rails[i].name, &found[i]) == QcomRpmhOk && found[i].address;
    IOFreeData(copy, kDbBytes);
    if (!all) return "the power database does not name the supplies";
    const QcomRscLayout layout = qcom_rsc_layout(rsc.read(0));
    const uint32_t base = kTcsAt + layout.tcs_stride * kTcs, bit = 1u << kTcs;
    const char *why = nullptr;
    native_tb321fu_rsc_lock(true);
    const bool idle = rsc.read(base + layout.status) == 1 && !rsc.read(base + layout.cmd_enable) && !(rsc.read(base + layout.control) & 1u << 24);
    const uint32_t before = idle ? tb710fu_rpmh_irq_update(reinterpret_cast<uintptr_t>(rsc.address(kTcsAt)), bit, bit) : UINT32_MAX;
    if (before == UINT32_MAX) why = "the supplies' command group is in use";
    for (unsigned i = 0; i < count && !why; ++i) {
        const uint32_t addresses[3] = {found[i].address, found[i].address + 4, found[i].address + 8}, values[3] = {rails[i].millivolts, 1, 7};   // voltage, on, mode
        QcomRpmhWrite writes[16];
        const unsigned n = qcom_rpmh_active_request(&layout, kTcs, addresses, values, full ? 3 : 2, writes, 16);
        for (unsigned w = 0; w < n; ++w) rsc.write(kTcsAt + writes[w].offset, writes[w].value);
        if (!n || !rsc.wait(kTcsAt + layout.irq_status, bit, bit, 20000)) why = "a supply's vote was not answered";
        const unsigned m = qcom_rpmh_finish(&layout, kTcs, writes, 16);
        for (unsigned w = 0; w < m; ++w) rsc.write(kTcsAt + writes[w].offset, writes[w].value);
        printf("tb321fu usb: supply %s %u mV: %s\n", rails[i].name, rails[i].millivolts, why ? why : "voted on");
    }
    if (before != UINT32_MAX && !(before & bit)) (void)tb710fu_rpmh_irq_update(reinterpret_cast<uintptr_t>(rsc.address(kTcsAt)), bit, 0);
    native_tb321fu_rsc_lock(false);
    return why;
}

// ---- waking the controller ----
void phyStart(void)
{
    static const struct { uint8_t at, mask, value; } kSteps[] = {   // Linux's order for this PHY with its 38.4 MHz clock
        {0x94, 0x02, 0x02}, {0x50, 0x02, 0x02}, {0x54, 0x09, 0x09}, {0x00, 0, 0},       {0x98, 0x40, 0x00}, {0xb8, 0x01, 0x01}, {0x54, 0x70, 0x40},
        {0x5c, 0xff, 0xc8}, {0x60, 0x0f, 0x00}, {0x60, 0xf0, 0x00}, {0x58, 0xfe, 0x02}, {0x68, 0xfc, 0x20}, {0x68, 0x03, 0x01}, {0x6c, 0x1f, 0x10},
        {0x70, 0x07, 0x00}, {0x6c, 0xc0, 0x40}, {0x64, 0x10, 0x10}, {0x7c, 0x07, 0x00}, {0x7c, 0x60, 0x40}, {0x7c, 0x18, 0x08}, {0x78, 0x38, 0x18},
        {0x78, 0xc0, 0x00}, {0x64, 0x0c, 0x0c}, {0x3c, 0x01, 0x01}, {0x54, 0x02, 0x02}, {0x54, 0x04, 0x00}, {0x50, 0x02, 0x00}, {0x64, 0x08, 0x00}};
    for (const auto &step : kSteps) {
        if (step.mask) gPhy.change(step.at, step.mask, step.value);
        else gPhy.change(0x130, 0x04, 0x04);                 // the PHY's own register bus
    }
    IODelay(2000);
}
void sleepAgain(void)
{
    for (unsigned i = kBranchCount; i-- > 0;) gGcc.change(kBranches[i].at, 1, 0);
    gGcc.change(kRateCommand, 2, 0);
    gGcc.change(kDomain, 0, 1);
}
const char *wake(bool rails)
{
    const uint32_t console = tb321fu_usb_console_state();
    if (console == 0) return "usb-console=1 is missing";
    if (console != 1) return "the port is awake already";
    // The boot loader leaves the controller running after a start from storage too, but the PHY in reset and without its clock: then all of it.
    if (!rails && powered() && allRunning() && (gTcsr.read(kClockRef) & 1) && !(gPhyReset.read(0) & 1)) return tb321fu_usb_console_open();
    if (gGcc.read(kDomain) == UINT32_MAX || gGcc.read(kDomain) == 0) return "the clock controller does not answer";
    if (rails) if (const char *why = vote(kRails, 4, false)) return why;
    gTcsr.change(kClockRef, 0, 1);
    gGcc.change(kDomain, 1, 0);
    if (!gGcc.wait(kDomainState, 1u << 16, 1u << 16, 5000)) {
        gGcc.change(kDomain, 0, 1);
        return "the power domain did not come on";
    }
    gGcc.change(kReset, 0, 1);                               // the core and its registers start from nothing
    IODelay(200);
    gGcc.change(kReset, 1, 0);
    IODelay(200);
    gGcc.change(kRateCommand, 0, 2);                         // 200 MHz, a third of PLL 0, which much else runs on
    gGcc.write(kRateChoice, 1u << 8 | 5);
    gGcc.change(kRateCommand, 0, 1);
    if (!gGcc.wait(kRateCommand, 1, 0, 1000)) {
        sleepAgain();
        return "the core clock did not take its rate";
    }
    for (const Branch &b : kBranches) {
        gGcc.change(b.at, 0, 1);
        for (unsigned us = 0; us < 1000 && !running(b); us += 10) IODelay(10);
        if (!running(b)) {
            printf("tb321fu usb: clock %s stays off, %#x\n", b.name, gGcc.read(b.at));
            sleepAgain();
            return "a clock did not start";
        }
    }
    gGcc.change(kRateCommand, 2, 0);                         // the branch asks for the clock now
    const uint32_t id = gCore.read(0xc120);
    if ((id >> 16) != 0x3331 && (id >> 16) != 0x5533 && (id >> 16) != 0x3332) {
        sleepAgain();
        return "no controller answers";
    }
    // A device, clock gating off ("snps,disable-clk-gating") and the slow clock's divider for 32 kHz: the word the boot loader leaves after
    // "fastboot boot" (0x00102001 in every saved log).
    gCore.change(0xc110, 0x1fffu << 19 | 3u << 12, 2u << 19 | 2u << 12 | 1);
    if (const char *why = usbPhyAgain()) return why;         // after the role: the repeater takes the one the core has
    return tb321fu_usb_console_open();                       // an error from here on leaves it powered, so that a look can tell more
}

// The way back: the PHY in reset and without its clock, as after a start from storage. Giving the controller back to the console is then refused
// (its soft reset needs the PHY), which leaves it halted and the console in state 1.
const char *restPort(void)
{
    uint32_t bank = 0;
    if (const char *why = tb321fu_usb_console_lend(&bank)) return why;
    gPhyReset.change(0, 0, 1);
    IODelay(200);
    gTcsr.change(kClockRef, 1, 0);
    return tb321fu_usb_console_return() ? nullptr : "the controller came back without its PHY";
}

// ---- the switch ----
IOLock *gLock;
int32_t gAsked;
const char *const kNames[] = {"console", "look", "host mode", "wake", "wake with supplies", "bare host mode", "host mode, plug turned", "host mode, USB 2 only", "console afresh", "console jammed for a test", "port at rest"};
bool hosting(int32_t mode) { return mode == UsbHost || (mode >= UsbBare && mode <= UsbSlow); }

void settled(void)   // the switch back to 0; under gLock
{
    gAsked = UsbConsole;
    tb321fu_usb_mode = UsbConsole;
}

// ---- without being asked: a socket with an accessory makes the port a host ----
// A computer on the console's cable sends a frame number every 125 us; as long as it does, the port stays the console's.
bool computerThere(void)
{
    if (tb321fu_usb_console_state() != 2) return false;
    const uint32_t before = gCore.read(0xc70c) >> 3 & 0x3fff;
    IOSleep(3);
    return (gCore.read(0xc70c) >> 3 & 0x3fff) != before;
}
bool gSource;                                                // a computer or a charger, as of the last question
// Which socket has an accessory: 1, 2 or 0. The second only with kern.tb321fu_usb_auto=2, as long as nobody has tried it.
unsigned accessory(void)
{
    uint32_t words[2] = {};
    bool source = false;
    for (unsigned n = 0; n < 2; ++n) {
        uint32_t w[3] = {};
        if (!tb321fu_socket_state(n + 1, w)) continue;
        words[n] = w[0];
        if (socketHasSource(w[0])) source = true;
    }
    gSource = source;
    IOSleep(30);
    (void)tb321fu_socket_news();                             // what our own questions caused
    const unsigned found = hostSocket(words[0], words[1], __atomic_load_n(&tb321fu_usb_auto, __ATOMIC_RELAXED) >= 2);
    static bool told;
    const bool other = !found && hostSocket(words[0], words[1], true);
    if (other && !told) printf("tb321fu usb: an accessory in the second socket; kern.tb321fu_usb_auto=2 lets the port go there\n");
    told = other;
    return found;
}
// The switch between the sockets: pin 58 of the processor, low (its state after every start, by a pull-down) leads to the first. Which pin it is,
// and the 10 ms it takes, are facts from this tablet's published kernel (ucsi_glink.c, GPL, read, not copied).
bool leadTo(unsigned socket)
{
    static Registers pin;
    static uint32_t kept;
    static bool second;
    if ((socket == 2) == second) return true;
    if (!pin.open(0x0f100000 + 58 * 0x1000, 0x1000)) return false;
    if (socket == 2) {
        kept = pin.read(0);
        if (kept & (0xfu << 2 | 1u << 9)) {
            printf("tb321fu usb: the switch between the sockets is in other hands, %#x\n", kept);
            return false;
        }
        pin.write(4, 2);                                     // high, once it is driven
        pin.change(0, 3, 1u << 9);
    } else {
        pin.write(4, 0);
        pin.write(0, kept);
    }
    second = socket == 2;
    IOSleep(10);
    printf("tb321fu usb: the port leads to socket %u, pin %#x %#x\n", socket, pin.read(0), pin.read(4));
    return true;
}
// Called every second while the console has the port. Asks the DSP only in the seconds after a notice of its, and every 20 s in case one was lost.
bool wantsHost(void)
{
    static uint32_t quiet, attention;
    static const char *refused;
    if (!__atomic_load_n(&tb321fu_usb_auto, __ATOMIC_RELAXED)) return false;
    if (tb321fu_socket_news()) attention = 4;                // the partner is known only a moment after the plug
    if (attention) --attention;
    else if (++quiet < 20) return false;
    quiet = 0;
    if (!accessory()) { refused = nullptr; return false; }
    const char *why = windows() ? nullptr : "no registers";
    if (!why && computerThere()) why = "a computer uses the cable";
    if (!why && tb321fu_usb_console_state() == 1) why = wake(false);     // a start without a computer leaves the controller off
    if (why && why != refused) printf("tb321fu usb: an accessory, but %s\n", why);
    refused = why;
    return !why;
}

void portCare(void)      // every second while the console has the port; Tb321fuUsb.h has the rule
{
    static PortCare care;
    if (!__atomic_load_n(&tb321fu_usb_auto, __ATOMIC_RELAXED) || !windows()) return;
    const PortCare::Do now = care.second(tb321fu_usb_console_state(), gSource || tb321fu_battery_cable());
    if (now == PortCare::Nothing) return;
    const char *why = now == PortCare::Rest ? restPort() : wake(now == PortCare::WakeRails);
    printf("tb321fu usb: %s: %s\n", now == PortCare::Rest ? "nothing on the cable, port at rest" : now == PortCare::Wake ? "a computer or charger, port awake" :
           "a computer or charger, port awake with supplies", why ? why : "done");
}

const char *consoleAfresh(void)
{
    uint32_t bank = 0;
    const char *why = tb321fu_usb_console_lend(&bank);
    if (!why) {
        why = usbPhyAgain();
        const char *back = tb321fu_usb_console_return();
        if (!why) why = back;
    }
    return why;
}

void consoleCare(void)   // every second while the console has the port
{
    static ConsoleCare care;
    static ConsoleStuck stuck;
    static ConsoleMute mute;
    if (!__atomic_load_n(&tb321fu_usb_auto, __ATOMIC_RELAXED) || tb321fu_usb_console_state() != 2 || !windows()) return;
    bool configured = false;
    const uint32_t resets = tb321fu_usb_console_resets(&configured);
    const bool refused = stuck.second(resets, configured);
    const bool source = gSource || tb321fu_battery_cable();  // the type-C manager may owe an answer
    const bool deaf = care.second(source, source && computerThere());
    uint32_t events = 0;
    const bool waiting = tb321fu_usb_console_waiting(&events);
    const bool silent = mute.second(waiting, events, waiting && computerThere());
    if (!refused && !deaf && !silent) return;
    const char *why = consoleAfresh();
    if (refused) printf("tb321fu usb: a computer reset the bus %u times and got no answer it could use: console started afresh, %u: %s\n", resets, stuck.tries, why ? why : "done");
    else if (silent) printf("tb321fu usb: text waits, a computer is there, and the controller reports nothing: console started afresh, %u: %s\n", mute.tries, why ? why : "done");
    else printf("tb321fu usb: a computer or charger, and not a word from it: console started afresh, %u: %s\n", care.tries, why ? why : "done");
}

void worker(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-usb");
    HostStay stay;
    bool host = false, plugged = false, own = false, ever = false;
    int32_t next = 0;                                        // the way to try after one that brought no device
    uint32_t ticks = 0, seen[2] = {};
    unsigned socket = 1;
    HostCare care;
    int32_t as = 0;
    for (;;) {
        IOLockLock(gLock);
        if (!host && next && gAsked == UsbConsole) {
            gAsked = next;
            tb321fu_usb_mode = next;
        } else if (!host) {
            own = false;
            care = HostCare();
        }
        next = 0;
        while (!host && gAsked == UsbConsole) {
            AbsoluteTime until;
            clock_interval_to_deadline(1, kSecondScale, &until);
            if (IOLockSleepDeadline(gLock, &gAsked, until, THREAD_UNINT) != THREAD_TIMED_OUT) continue;
            IOLockUnlock(gLock);
            const bool now = wantsHost();
            if (!now) { portCare(); consoleCare(); }
            IOLockLock(gLock);
            if (now && gAsked == UsbConsole) { gAsked = UsbHost; tb321fu_usb_mode = UsbHost; own = true; }
        }
        const int32_t asked = gAsked;
        IOLockUnlock(gLock);
        if (!host) {
            const char *why = windows() ? nullptr : "no registers";
            if (!why && asked == UsbLook) look();
            else if (!why && hosting(asked)) {
                socket = accessory() == 2 ? 2 : 1;
                if (!leadTo(socket)) why = "the way to the second socket is not ours";
                else why = usbHostEnter(asked == UsbBare, asked == UsbSlow || socket == 2 ? Fast::No : asked == UsbTurned ? Fast::Turned : Fast::Yes);
                if (why) (void)leadTo(1);
            }
            else if (!why && asked == UsbFresh) why = tb321fu_usb_console_state() == 2 ? consoleAfresh() : "the console does not have the port";
            else if (!why && asked == UsbJam) tb321fu_usb_console_jam();
            else if (!why && asked == UsbRest) why = restPort();
            else if (!why) why = wake(asked == UsbWakeRails);
            printf("tb321fu usb: %s: %s\n", kNames[asked], why ? why : "done");
            host = hosting(asked) && !why;
            as = asked;
            seen[0] = seen[1] = 0;
            stay = HostStay();
            plugged = ever = false;
            ticks = 0;
            if (!host) {
                IOLockLock(gLock);
                if (gAsked == asked) settled();
                IOLockUnlock(gLock);
            }
            continue;
        }
        IOSleep(100);
        uint32_t now[2];
        usbHostPorts(now);
        if (now[0] != seen[0] || now[1] != seen[1]) printf("tb321fu usb: ports %#x %#x\n", seen[0] = now[0], seen[1] = now[1]);
        if (++ticks % 5) continue;
        const bool connected = usbHostConnected();
        usbHostTick();
        if (connected != plugged) {
            plugged = connected;
            ever = ever || connected;
            printf("tb321fu usb: %s\n", connected ? "something is plugged in" : "unplugged");
            usbHostReport();
        }
        if (ticks == 100 || ticks % 3000 == 0) usbHostReport();
        if (ticks % 50 == 0 && ticks <= 100) sockets();
        bool gone = own && !connected && ticks % 25 == 0 && accessory() != socket;   // pulled out before it said a word
        // It hangs there and says nothing: once more with the plug's side the other way, then as a USB 2 port, where it stays.
        if (own && !ever && !gone && ticks == 40 && asked == as && as != UsbSlow) {
            usbHostReport();
            next = as == UsbHost ? UsbTurned : UsbSlow;
            gone = true;
        }
        // Only with kern.tb321fu_usb_auto=2: nobody has seen macOS let go of a controller with such a device on it.
        const bool mute = own && asked == as && __atomic_load_n(&tb321fu_usb_auto, __ATOMIC_RELAXED) >= 2 && care.step(500, connected, usbHostDevice());
        if (mute) {
            next = care.tries == 1 ? as : UsbSlow;
            printf("tb321fu usb: something is plugged in, but macOS has no device: host mode afresh, %u\n", care.tries);
            usbHostReport();
        }
        if (!stay.step(500, connected, asked == as && !gone) && !mute) continue;
        const char *why = usbHostLeave();
        if (why) printf("tb321fu usb: %s\n", why);
        (void)leadTo(1);
        host = false;
        IOLockLock(gLock);
        settled();
        IOLockUnlock(gLock);
    }
}
}  // namespace

// The fast PHY's supplies: asked for once, and kept, because others may use them too.
const char *usb3Supplies(void)
{
    static bool voted;
    if (voted) return nullptr;
    const char *why = vote(kFastRails, 2, true);
    voted = !why;
    return why;
}

// Clocks and power are on already: the console had them. Returns why not, or null.
const char *usbPhyAgain(void)
{
    if (!windows()) return "no registers";
    gPhyReset.change(0, 0, 1);
    IODelay(200);
    (void)repeaterAgain();
    gPhyReset.change(0, 1, 0);
    IODelay(200);
    phyStart();
    return nullptr;
}

// From the sysctl, in the caller's thread: only passes the wish on. Host mode ends once nothing is plugged in.
extern "C" void tb321fu_usb_changed(void)
{
    static uint32_t started;
    if (!__atomic_exchange_n(&started, 1u, __ATOMIC_ACQ_REL)) {
        IOLock *lock = IOLockAlloc();
        thread_t thread = nullptr;
        __atomic_store_n(&gLock, lock, __ATOMIC_RELEASE);
        if (!lock || kernel_thread_start(worker, nullptr, &thread) != KERN_SUCCESS) {
            printf("tb321fu usb: no thread\n");
            __atomic_store_n(&gLock, static_cast<IOLock *>(nullptr), __ATOMIC_RELEASE);
            return;
        }
        thread_deallocate(thread);
    }
    IOLock *lock = __atomic_load_n(&gLock, __ATOMIC_ACQUIRE);
    if (!lock) return;
    IOLockLock(lock);
    gAsked = tb321fu_usb_mode;
    IOLockWakeup(lock, &gAsked, true);
    IOLockUnlock(lock);
}
