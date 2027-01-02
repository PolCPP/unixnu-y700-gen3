// SPDX-License-Identifier: BSD-2-Clause-Patent
// Tb321fuUsb3.cpp on a computer, with made-up registers that behave like the clocks, the PHY and the signal chip, and can fail. From ws/device:
//   clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Itests/usb3 -o /tmp/usb3 tests/usb3/usb3.cpp && /tmp/usb3
// Each story runs in a process of its own, as after a start of the tablet. What must hold in all of them: the PHY is only touched with power, both
// its clocks and no reset, and its clock is never cut while the controller runs on it.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

static std::map<uint64_t, uint32_t> gReg;
static uint64_t gHash = 14695981039346656037ull;
static unsigned gCount, gWrites, gClosed, gCut, gChecks, gBad;
static std::string gSaid;
enum Fault : unsigned { None = 0, Rate = 1, Aux = 2, CommonAux = 4, ToPhy = 8, ToUsb2 = 16, Ready = 32 };
static unsigned gFault;
constexpr uint64_t kSda = 0x0f138000, kScl = 0x0f139000, kSide = 0x0f11d004, kPhyAt = 0x88e8000, kMux = 0xa6f8808;

static void note(const char *f, ...) __attribute__((format(printf, 1, 2)));
static void note(const char *f, ...)
{
    char text[500];
    va_list a;
    va_start(a, f);
    vsnprintf(text, sizeof(text), f, a);
    va_end(a);
    for (const char *c = text; *c; ++c) gHash = (gHash ^ static_cast<uint8_t>(*c)) * 1099511628211ull;
    gHash = (gHash ^ 10) * 1099511628211ull;
    ++gCount;
}
static void IODelay(unsigned us) { note("delay %u", us); }
static int say(const char *f, ...) __attribute__((format(printf, 1, 2)));
static int say(const char *f, ...)
{
    char text[500];
    va_list a;
    va_start(a, f);
    vsnprintf(text, sizeof(text), f, a);
    va_end(a);
    gSaid += text;
    note("say %s", text);
    return 0;
}

// ---- the signal chip: a device on two wires ----
static struct {
    bool scl = true, sda = true, on = false, reading = false, pull = false;
    int bits = 0, part = 0;                                  // part: 0 address, 1 register, 2 value, 3 address for reading
    uint8_t shift = 0, reg = 0;
    std::map<int, uint8_t> words{{0xad, 0x69}, {0xac, 0x87}};
} gChip;
static void wires(void)
{
    auto &c = gChip;
    const bool scl = !(gReg[kScl] >> 9 & 1), sda = !(gReg[kSda] >> 9 & 1), sclWas = c.scl, sdaWas = c.sda;
    c.scl = scl, c.sda = sda;
    if (sclWas && scl && sdaWas && !sda) {
        c.part = c.part == 2 ? 3 : 0;
        c.on = true, c.bits = 0, c.shift = 0, c.reading = c.pull = false;
    } else if (sclWas && scl && !sdaWas && sda) {
        c.on = c.pull = false, c.part = 0;
    } else if (c.on && !sclWas && scl) {
        if (c.bits < 8 && !c.reading) c.shift = static_cast<uint8_t>(c.shift << 1 | (sda ? 1 : 0));
        ++c.bits;
    } else if (c.on && sclWas && !scl) {
        if (c.bits == 8 && !c.reading) {
            c.pull = true;
            if (c.part == 0) { c.pull = c.on = c.shift == 0x60; if (c.on) c.part = 1; }
            else if (c.part == 1) c.reg = c.shift, c.part = 2;
            else if (c.part == 2) c.words[c.reg] = c.shift;
            else c.pull = c.shift == 0x61;
        } else if (c.bits == 9) {
            c.bits = 0, c.pull = false;
            if (c.part == 3 && c.reading) c.on = false;
            else if (c.part == 3) c.reading = true, c.shift = c.words[c.reg], c.pull = !(c.shift & 0x80);
        } else {
            c.pull = c.reading && c.bits < 8 && !(c.shift >> (7 - c.bits) & 1);
        }
    }
    gReg[kSda + 4] = sda && !c.pull;
    gReg[kScl + 4] = scl;
}

// ---- the registers ----
static bool clockRuns(uint64_t at) { return !(gReg[at] >> 31); }
static void access(uint64_t at)
{
    if (at < kPhyAt || at >= kPhyAt + 0x3000) return;
    if (!(gReg[0x15001c] >> 16 & 1) || !clockRuns(0x139060) || !clockRuns(0x139064) || gReg[0x150000] & 1 || gReg[0x150008] & 1) ++gClosed;
}
static uint32_t load(uint64_t at)
{
    note("r %llx", static_cast<unsigned long long>(at));
    access(at);
    return gReg[at];
}
static void store(uint64_t at, uint32_t value)
{
    note("w %llx %x", static_cast<unsigned long long>(at), value);
    if (at == kSda + 4 || at == kScl + 4) return;
    ++gWrites;
    access(at);
    const bool cuts = (at == 0x139068 && !(value & 1) && gReg[at] & 1) || ((at == 0x150000 || at == 0x150008) && value & 1);
    if (cuts && (gReg[kMux] & 9) != 9) ++gCut;
    if (at == 0x139070 && !(gFault & Rate)) value &= ~1u;    // the new rate is taken at once
    if (at == 0x139060 || at == 0x139064 || at == 0x139068) {
        const bool stuck = (at == 0x139060 && gFault & Aux) || (at == 0x139064 && gFault & CommonAux);
        value = (value & 0x7fffffff) | (value & 1 && !stuck ? 0 : 1u << 31);
        if (at == 0x139060 && value & 1 && gReg[0x139070] & 1) value |= 1u << 30;   // for the story below: switched on while the rate was still changing
    }
    if (at == kMux) {
        if (gFault & ToPhy && !(value & 9)) value |= 8;
        if (gFault & ToUsb2 && (gReg[at] & 9) != 9) value = (value & ~9u) | (gReg[at] & 9);
    }
    gReg[at] = value;
    if (at == 0x150018) gReg[0x15001c] = value & 1 ? 0 : 1u << 16;
    if (at == kPhyAt + 0x1c00 || at == kPhyAt + 0x1c44) gReg[kPhyAt + 0x1c14] = gFault & Ready ? 1u << 6 : 0;
    if (at == kSda || at == kScl) wires();
}
struct Registers {
    uint64_t base = 0;
    bool open(uint64_t physical, uint32_t) { base = physical; return true; }
    uint32_t read(uint32_t offset) const { return load(base + offset); }
    void write(uint32_t offset, uint32_t value) const { store(base + offset, value); }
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
const char *usb3Supplies(void);
const char *usb3Supplies(void) { note("supplies"); return nullptr; }
const char *usb3Start(bool other);
void usb3Words(void);
void usb3Stop(void);
void usb3Quiet(void);
uint32_t usb3Link(void);
#define printf say
#include "../../package/usb/Tb321fuUsb3.cpp"
#undef printf

// ---- the stories ----
static void check(bool good, const char *what)
{
    ++gChecks;
    if (good) return;
    ++gBad;
    printf("  BAD: %s\n", what);
}
static void tablet(bool bootPhy, bool powered, bool side, bool rateSet)   // as macOS finds it
{
    gReg.clear();
    gReg[0x139060] = gReg[0x139064] = gReg[0x139068] = bootPhy ? 1 : 1u << 31;
    gReg[0x139074] = rateSet ? 1 : 0x203;
    gReg[0x150018] = powered ? 0 : 0x801;
    gReg[0x15001c] = powered ? 1u << 16 : 0;
    gReg[kSda] = gReg[kScl] = 0xc8;
    gReg[kSide] = side;
    gReg[kMux] = 9;                                          // the console chose the USB 2 half's clock
    wires();
}
static const char *enter(bool other = false)                 // as coreToHost() does it
{
    const char *why = usb3Start(other);
    if (why) usb3Quiet();
    usb3Words();
    return why;
}
static bool is(const char *why, const char *text) { return why && !strcmp(why, text); }
static bool quietNow(void) { return gReg[0x139068] >> 31 && !(gReg[0x139068] & 1) && (gReg[kMux] & 0x109) == 9; }

static void healthy(void)                                    // all that works must go on exactly as before: every access, delay and word of the log
{
    for (unsigned k = 0; k < 16; ++k) for (const bool other : {false, true}) {
        tablet(k & 1, k & 1 || k & 2, k & 4, k & 8);
        for (unsigned round = 0; round < 3; ++round) {
            check(!enter(other), "starts");
            check((gReg[kMux] & 0x109) == 0 && gReg[kPhyAt] == 1 && gReg[kPhyAt + 0x10] == (((k & 4) != 0) != other ? 3u : 2u), "runs on the PHY, on the plug's side");
            check(gChip.words[0x40] == (((k & 4) != 0) != other ? 0xd0 : 0xc0), "signal chip on");
            (void)usb3Link();
            usb3Stop();
            usb3Stop();
            check(quietNow() && gChip.words[0x40] == 0x80, "all off again");
            usb3Quiet();
        }
        tablet(k & 1, k & 1 || k & 2, k & 4, k & 8);
        usb3Quiet();                                         // USB 2 only
        check(quietNow(), "the boot loader's PHY is off");
    }
    printf("  %u accesses, delays and log lines, fingerprint %016llx\n", gCount, static_cast<unsigned long long>(gHash));
    check(gCount == 1335592 && gHash == 0xcdb62389fdbdeaa9ull, "the same accesses as before the fixes of 2027-01-02");
}
static void rate(void)
{
    tablet(false, false, false, false);
    gFault = Rate;
    check(is(enter(), "the PHY's own clock did not take its rate"), "says why");
    check(!gClosed, "the PHY was not touched without its clocks");
    for (unsigned i = 0; i < 3; ++i) {
        check(is(enter(), "the PHY's own clock did not take its rate"), "still changing: says so again");
        check(!(gReg[0x139060] >> 30 & 1), "the clock was not switched on while its rate was changing");
    }
    gFault = None;
    gReg[0x139070] &= ~1u;
    gReg[0x139060] &= ~(1u << 30);
    check(!enter(), "works once the rate has changed");
    usb3Stop();
    check(quietNow(), "all off again");
}
static void clocks(unsigned fault)
{
    for (const bool rateSet : {false, true}) {
        tablet(false, false, false, rateSet);
        gFault = fault;
        check(is(enter(), "the PHY's own clocks did not start"), "says why");
        check(!gClosed, "the PHY was not touched without its clocks");
        check(!(gReg[0x139060] & 1) && !(gReg[0x139064] & 1) && gReg[0x150018] & 1 && !(gReg[0x150000] & 1) && !(gReg[0x150008] & 1), "clocks, power and resets are back");
        gFault = None;
        check(!enter(), "works the next time");
        usb3Stop();
    }
}
static void aux(void) { clocks(Aux); }
static void commonAux(void) { clocks(CommonAux); }
static void goesBack(unsigned fault, const char *words)      // the start fails, the controller changes back: all off, and the next start works
{
    tablet(false, false, false, true);
    gFault = fault;
    check(is(enter(), words), "says why");
    check(quietNow() && gReg[0x150018] & 1, "all off again");
    gFault = None;
    check(!enter(), "works the next time");
    usb3Stop();
    check(quietNow(), "all off again");
}
static void noChange(void) { goesBack(ToPhy, "the clock did not change over"); }
static void notReady(void) { goesBack(Ready, "the PHY did not get ready"); }
static void kept(void)                                       // the controller still runs on the PHY: nobody may touch that PHY any more
{
    check(!gCut, "the clock was not cut under the controller");
    check(gReg[0x139068] == 1 && !(gReg[0x150018] & 1) && clockRuns(0x139060) && clockRuns(0x139064), "the PHY runs on");
    check(gSaid.find("the clock did not change back") != std::string::npos, "the log has it");
    check(gChip.words[0x40] == 0x80, "the signal chip sleeps: the drive sees no fast lines");
    const unsigned writes = gWrites;
    gFault = None;
    for (const bool other : {false, true}) check(is(enter(other), "the PHY of the last time is still on"), "the next start goes on with USB 2");
    usb3Stop();
    check(gWrites == writes, "and writes nothing");
    check(!gCut && gReg[0x139068] == 1, "the PHY still runs");
}
static void staysAfterChange(void)
{
    tablet(false, false, false, true);
    gFault = ToPhy | ToUsb2;
    check(is(enter(), "the clock did not change over"), "says why");
    kept();
}
static void staysAfterStart(void)
{
    tablet(false, false, false, true);
    gFault = Ready | ToUsb2;
    check(is(enter(), "the PHY did not get ready"), "says why");
    kept();
}
static void staysAfterStop(void)
{
    tablet(false, false, false, true);
    check(!enter(), "starts");
    gFault = ToUsb2;
    usb3Stop();
    kept();
}

int main()
{
    static const struct { const char *name; void (*run)(void); } kStories[] = {
        {"healthy: nothing changed", healthy}, {"the rate does not change", rate}, {"the first clock does not start", aux}, {"the second clock does not start", commonAux},
        {"no change to the PHY's clock", noChange}, {"the PHY does not get ready", notReady}, {"no change, and no way back", staysAfterChange},
        {"not ready, and no way back", staysAfterStart}, {"no way back at the stop", staysAfterStop}};
    unsigned bad = 0;
    for (const auto &story : kStories) {
        printf("%s\n", story.name);
        fflush(stdout);
        const pid_t child = fork();
        if (!child) {
            story.run();
            check(!gClosed, "never touched the closed PHY");
            check(!gCut, "never cut the clock under the controller");
            printf("  %u checks, %u bad\n", gChecks, gBad);
            fflush(stdout);
            _exit(gBad != 0);
        }
        int status = 1;
        if (child < 0 || waitpid(child, &status, 0) != child || status) ++bad;
    }
    printf("%zu stories, %u bad\n", sizeof(kStories) / sizeof(*kStories), bad);
    return bad != 0;
}
