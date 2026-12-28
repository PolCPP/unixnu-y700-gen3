// SPDX-License-Identifier: BSD-2-Clause-Patent
// The screen's electronics over a sleep: the panel (Novatek NT36523, two DSI links in C-PHY video mode) lies down, the picture feed stops, the
// display's clocks stop, and at last its power domain goes off. Awake again everything gets back the words it had: none is computed here.
//
// Only registers and delays, no system calls: Tb321fuScreen.cpp runs it on the boot core alone, tests/screenrest.cpp on a computer. After, all
// BSD-2-Clause-Patent: the OPPO Pad Mini port's Opd2515DispCold.cpp (store, halt, off, rebuild), UniXNU-sheng's ShengDisplayStandby.cpp (panel commands
// on a pair of links) and breezeczz's UniXNU-caihong, PadDpuPower.cpp and PadDpuDsiPhy.h (this chip's clocks and link). Offsets: the device tree and
// what Linux publishes of dispcc-sm8550.c, dpu_10_0_sm8650.h, dsi.xml and dsi_phy_7nm.xml. The panel's words: its entry in the device tree.
//
// The includer gives rd(at), wr(at, value), gccRd(at), gccWr(at, value) and wait(us); at counts from 0x0ae00000, and in GCC from 0x00127000.
#pragma once
#include <stdint.h>

namespace screen_rest {

constexpr uint32_t kMdp = 0x1000, kCtl = 0x16000, kIntf[2] = {0x36000, 0x37000}, kVbif = 0xb0000, kCc = 0x100000;
constexpr uint32_t kDsi[2] = {0x94000, 0x96000}, kPhy[2] = {0x95000, 0x97000}, kPll = 0x500;

enum Kind : uint8_t { kClock, kLink, kHost, kPlain, kTop, kPort, kFeed, kControl };
struct Block { const char *name; uint32_t at; uint16_t words; Kind kind; };
// Only what a published driver reads: the gaps between the blocks answer to nobody, and one read there stops the whole tablet (2026-12-27: "top"
// from +380 to +3a8, which Linux leaves out on this chip: MDP_PERIPH_TOP0). The packers (6a000, 6b000) have only their dither left.
constexpr Block kBlocks[] = {
    {"pll0", kCc, 15, kClock}, {"pll1", kCc + 0x1000, 15, kClock}, {"branches", kCc + 0x8004, 3, kClock}, {"lut", kCc + 0x8018, 1, kClock},
    {"branches2", kCc + 0x8024, 7, kClock}, {"ahb", kCc + 0x80a4, 1, kClock}, {"pclk0", kCc + 0x80a8, 5, kClock}, {"pclk1", kCc + 0x80c0, 5, kClock},
    {"mdp", kCc + 0x80d8, 2, kClock}, {"vsync", kCc + 0x80f0, 2, kClock}, {"byte0", kCc + 0x8108, 2, kClock}, {"byte0div", kCc + 0x8120, 1, kClock},
    {"byte1", kCc + 0x8124, 2, kClock}, {"byte1div", kCc + 0x813c, 1, kClock}, {"esc0", kCc + 0x8140, 2, kClock}, {"esc1", kCc + 0x8158, 2, kClock},
    {"ahbsource", kCc + 0x82e8, 2, kClock}, {"domain", kCc + 0x9000, 2, kClock}, {"mdp1", kCc + 0xa004, 1, kClock}, {"lut1", kCc + 0xa010, 1, kClock},
    {"vsync1", kCc + 0xa01c, 2, kClock}, {"domain2", kCc + 0xb000, 2, kClock}, {"always", kCc + 0xc004, 3, kClock}, {"xo", kCc + 0xe054, 1, kClock},
    {"sleep", kCc + 0xe074, 1, kClock}, {"misc", kCc + 0xf000, 1, kClock},
    {"phy0", kPhy[0], 0x1b4 / 4, kLink}, {"lanes0", kPhy[0] + 0x200, 0x280 / 4, kLink}, {"linkpll0", kPhy[0] + kPll, 0x280 / 4, kLink},
    {"phy1", kPhy[1], 0x1b4 / 4, kLink}, {"lanes1", kPhy[1] + 0x200, 0x280 / 4, kLink}, {"linkpll1", kPhy[1] + kPll, 0x280 / 4, kLink},
    {"dsi0", kDsi[0], 0x3a0 / 4, kHost}, {"dsi1", kDsi[1], 0x3a0 / 4, kHost},
    {"mdss", 0x144, 1, kPlain}, {"mdss", 0x150, 2, kPlain}, {"vbif", kVbif, 0x5d0 / 4, kPort}, {"top", kMdp, 0x380 / 4, kTop}, {"top2", kMdp + 0x3a8, 0xec / 4, kTop},
    {"pipe0", 0x5000, 0x344 / 4, kPlain}, {"scale0", 0x5a00, 0x9c / 4, kPlain}, {"colour0", 0x6a00, 0x100 / 4, kPlain},
    {"pipe1", 0x7000, 0x344 / 4, kPlain}, {"scale1", 0x7a00, 0x9c / 4, kPlain}, {"colour1", 0x8a00, 0x100 / 4, kPlain},
    {"mixer0", 0x45000, 0x400 / 4, kPlain}, {"mixer1", 0x46000, 0x400 / 4, kPlain},
    {"dither0", 0x6a0e0, 8, kPlain}, {"dither1", 0x6b0e0, 8, kPlain}, {"merge", 0x4f000, 2, kPlain},
    {"dsc", 0x81000, 2, kPlain}, {"dsc0", 0x81100, 0x9c / 4, kPlain}, {"dsc1", 0x81200, 0x9c / 4, kPlain}, {"dsc0c", 0x81f00, 4, kPlain}, {"dsc1c", 0x81f80, 4, kPlain},
    {"intf1", kIntf[0], 0x300 / 4, kFeed}, {"intf2", kIntf[1], 0x300 / 4, kFeed}, {"ctl", kCtl, 0x200 / 4, kControl}};

constexpr uint32_t count() { uint32_t n = 0; for (const Block &b : kBlocks) n += b.words; return n; }
constexpr uint32_t kWords = count();

uint32_t *gWas;                    // kWords, from the includer
volatile uint32_t *gPacket;        // 64 bytes the display can read, uncached, and where it finds them
uint32_t gPacketAt;
uint32_t gKeep;                    // for a search: 16 the power domain stays on, 32 the clock of the way to the memory too; 64 the port's clocks are held while it halts
uint32_t gLevel;                   // how far down it is now: 0 up, 1 panel and feed, 2 clocks, 3 power
uint32_t gStores;
const char *gStep = "", *gFailed = "";
uint32_t gFailedAt, gFailedWord;

inline bool fail(const char *what, uint32_t at = 0, uint32_t word = 0) { if (!gFailed[0]) { gFailed = what; gFailedAt = at; gFailedWord = word; } return false; }
inline uint32_t was(uint32_t at)
{
    const uint32_t *w = gWas;
    for (const Block &b : kBlocks) {
        if (at >= b.at && at < b.at + 4u * b.words) return w[(at - b.at) / 4];
        w += b.words;
    }
    return 0;
}
inline void put(uint32_t at, uint32_t value) { ++gStores; wr(at, value); }
inline void back(uint32_t at) { put(at, was(at)); }
inline bool until(uint32_t at, uint32_t mask, uint32_t want, uint32_t step, uint32_t limit, const char *what)
{
    for (uint32_t us = 0;; us += step) {
        const uint32_t v = rd(at);
        if ((v & mask) == want) return true;
        if (us >= limit) return fail(what, at, v);
        wait(step);
    }
}
inline void store()
{
    uint32_t *w = gWas;
    for (const Block &b : kBlocks) for (uint32_t i = 0; i < b.words; ++i) *w++ = rd(b.at + 4 * i);
}

// ---- the panel: one packet at a time, in low power, to both links; the second link first (msm_dsi_manager_cmd_xfer_trigger) ----
constexpr uint32_t kControlWord = 0x4, kState = 0x8, kDmaControl = 0x3c, kDmaAt = 0x48, kDmaBytes = 0x4c, kGo = 0x90, kInterrupts = 0x110, kReset = 0x118,
                   kHostClock = 0x11c;
constexpr uint32_t kOn = 1, kVideo = 2, kCommands = 4, kMasks = 0x02220202, kDone = 1, kFrameDone = 1u << 16;
constexpr uint32_t kLowPower = 1u << 26, kFromMemory = 1u << 28, kBroadcast = 1u << 31;

inline void clearDone(uint32_t dsi) { put(dsi + kInterrupts, (rd(dsi + kInterrupts) & kMasks) | kDone | kFrameDone); }
inline bool send(uint32_t bytes, bool feeding)
{
    for (const uint32_t dsi : kDsi) {
        put(dsi + kDmaControl, (rd(dsi + kDmaControl) & ~kBroadcast) | kFromMemory | kLowPower);
        const uint32_t now = rd(dsi + kControlWord), want = feeding ? now | kOn | kCommands : (was(dsi + kControlWord) & ~kVideo) | kOn | kCommands;
        if (now != want) put(dsi + kControlWord, want);
        clearDone(dsi);
    }
    // While pictures are sent the packet has to begin right after one.
    for (unsigned n = 0; feeding && n < 200 && !(rd(kDsi[0] + kInterrupts) & kFrameDone); ++n) wait(100);
    for (int i = 1; i >= 0; --i) {
        put(kDsi[i] + kDmaAt, gPacketAt);
        put(kDsi[i] + kDmaBytes, bytes);
        put(kDsi[i] + kGo, 1);
    }
    for (const uint32_t dsi : kDsi) if (!until(dsi + kInterrupts, kDone, kDone, 20, 50000, "a panel command was not sent")) return false;
    for (const uint32_t dsi : kDsi) clearDone(dsi);
    return true;
}
inline bool sendShort(uint8_t command, bool feeding) { gPacket[0] = command | 0x05u << 16 | 0x80u << 24; return send(4, feeding); }
inline bool sendPair(uint8_t page, uint8_t value, bool feeding)
{
    gPacket[0] = 2 | 0x39u << 16 | 0xc0u << 24;                  // two bytes, a long write, the last packet
    gPacket[1] = page | uint32_t(value) << 8 | 0xffff0000u;
    return send(8, feeding);
}
inline bool lock(bool open, bool feeding)
{
    static const uint8_t key[2][5][2] = {{{0xff, 0x10}, {0xfb, 0x01}, {0xf0, 0x55}, {0xf1, 0xaa}, {0xf2, 0x66}}, {{0xff, 0x10}, {0xfb, 0x01}, {0xf0, 0xaa}, {0xf1, 0x55}, {0xf2, 0x99}}};
    for (const uint8_t *k : key[open]) if (!sendPair(k[0], k[1], feeding)) return false;
    return true;
}
inline void hostReset()
{
    for (const uint32_t dsi : kDsi) {
        put(dsi + kControlWord, was(dsi + kControlWord) & ~7u);
        put(dsi + kHostClock, was(dsi + kHostClock) ? was(dsi + kHostClock) : 0x23f);
        put(dsi + kReset, 1);
        wait(100);
        put(dsi + kReset, 0);
    }
}
inline bool panelDown()
{
    gStep = "panel to sleep";
    if (!lock(true, true) || !sendShort(0x28, true)) return false;
    wait(20000);
    if (!sendShort(0x10, true)) return false;
    wait(80000);
    if (!lock(false, true)) return false;
    gStep = "feed off";
    for (const uint32_t intf : kIntf) put(intf, 0);
    for (const uint32_t intf : kIntf) if (!until(intf + 0x26c, 1, 0, 100, 40000, "the feed did not stop")) return false;
    hostReset();
    return true;
}
inline bool panelUp()
{
    gStep = "panel awake";
    for (const uint32_t dsi : kDsi) {
        back(dsi + kHostClock);
        back(dsi + 0xac);
        put(dsi + kControlWord, (was(dsi + kControlWord) & ~kVideo) | kOn | kCommands);
    }
    wait(200);
    bool good = lock(true, false) && sendShort(0x11, false);
    wait(105000);
    good = sendShort(0x29, false) && lock(false, false) && good;
    // The feed starts even without the panel's answer: the other half of the system waits for it.
    gStep = "feed on";
    for (const uint32_t dsi : kDsi) put(dsi + kControlWord, was(dsi + kControlWord) & ~7u);
    wait(50);
    for (const uint32_t dsi : kDsi) {
        back(dsi + kDmaControl);
        clearDone(dsi);
        back(dsi + kControlWord);
    }
    for (const uint32_t intf : kIntf) back(intf);
    for (const uint32_t intf : kIntf) good = until(intf + 0x26c, 1, 1, 100, 40000, "the feed did not start") && good;
    return good;
}

// ---- the clocks ----
constexpr uint32_t kStopped = 1u << 31;
constexpr uint32_t kGates[] = {0x8004, 0x8008, 0x802c, 0x8034, 0x8028, 0x8030, 0x8038, 0x803c, 0xa01c, 0x8024, 0xa010, 0x8018, 0xa004, 0x800c};   // the leaves first
inline bool ran(uint32_t branch) { return (was(kCc + branch) & 1) != 0; }
inline bool branchOff(uint32_t branch)
{
    if (!(rd(kCc + branch) & 1)) return true;
    put(kCc + branch, rd(kCc + branch) & ~1u);
    return until(kCc + branch, kStopped, kStopped, 2, 1000, "a clock did not stop");
}
inline bool branchOn(uint32_t branch)
{
    if (!ran(branch)) return true;
    put(kCc + branch, was(kCc + branch) & ~kStopped);
    if (was(kCc + branch) & kStopped) return true;                 // it stood still before, too: a020 is on, and its domain (b000) is off
    return until(kCc + branch, kStopped, 0, 2, 1000, "a clock did not start");
}
inline bool clocksDown()
{
    gStep = "clocks off";
    for (const uint32_t g : kGates) if (!branchOff(g)) return false;
    return true;
}
inline bool clocksUp()
{
    gStep = "clocks on";
    bool good = true;
    for (unsigned n = sizeof kGates / sizeof kGates[0]; n--;) good = branchOn(kGates[n]) && good;
    return good;
}

// ---- the power ----
constexpr uint32_t kPclk[2] = {0x80a8, 0x80c0}, kByte[2] = {0x8108, 0x8124}, kByteDiv[2] = {0x8120, 0x813c}, kEsc[2] = {0x8140, 0x8158}, kMdpSource = 0x80d8,
                   kVsyncSource = 0x80f0, kAhbSource = 0x82e8, kAhb = 0x80a4, kAhb1 = 0xa020, kDomains[2] = {0x9000, 0xb000}, kMemoryPath = 0x0c;
inline bool park(uint32_t source)                                  // on the crystal
{
    const uint32_t s = kCc + source;
    if (!(rd(s + 4) & 0x71f)) return true;
    put(s, rd(s) | 2);
    if (!until(s, kStopped, 0, 2, 1000, "a clock source did not run")) return false;
    put(s + 4, rd(s + 4) & ~0x371fu);
    put(s, rd(s) | 1);
    if (!until(s, 1, 0, 2, 1000, "a clock source did not park")) return false;
    put(s, rd(s) & ~2u);
    return true;
}
inline bool unpark(uint32_t source, bool fraction = false)
{
    const uint32_t s = kCc + source;
    if (fraction) for (uint32_t k = 8; k <= 16; k += 4) back(s + k);
    back(s + 4);
    put(s, rd(s) | 1);
    return until(s, 1, 0, 2, 2000, "a clock source did not switch");
}
constexpr uint32_t kLocked = 1u << 31, kOutput = 1, kNotReset = 4;
inline bool pllRan(unsigned n) { return (was(kCc + 0x1000 * n + 4) & 1) && (was(kCc + 0x1000 * n) & kOutput); }
inline void pllDown(unsigned n)
{
    const uint32_t p = kCc + 0x1000 * n;
    put(p, rd(p) & ~kOutput);
    wait(1);
    put(p + 0x18, rd(p + 0x18) & ~7u);
    put(p + 4, 0);
}
inline bool pllUp(unsigned n)
{
    const uint32_t p = kCc + 0x1000 * n;
    if (!pllRan(n)) return true;
    static const uint8_t word[] = {0x10, 0x14, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x1c};
    for (const uint8_t w : word) back(p + w);
    put(p + 0x18, was(p + 0x18) & ~7u);
    put(p, rd(p) & ~kOutput);
    put(p + 4, 0);
    put(p, rd(p) | kNotReset);
    put(p + 4, 1);
    if (!until(p, kLocked, kLocked, 2, 4000, "the display's PLL did not lock")) return false;
    back(p + 0x18);
    put(p, rd(p) | kOutput);
    return true;
}
inline void linkDown()
{
    for (const uint32_t phy : kPhy) put(phy + 0x14, rd(phy + 0x14) & ~0x20u);
    for (const uint32_t phy : kPhy) put(phy + 0x3c, 0);
    for (const uint32_t phy : kPhy) {
        put(phy + 0x1c, 0);
        put(phy + kPll + 0x28, 0);
        put(phy + 0x24, rd(phy + 0x24) & ~0x20u);
    }
    wait(1);
    for (const uint32_t phy : kPhy) {
        for (uint32_t lane = 0; lane < 5; ++lane) put(phy + 0x214 + 0x80 * lane, 0);
        put(phy + 0x1ac, 0);
        wait(2);
        put(phy + 0x24, rd(phy + 0x24) & ~0x1fu);
        put(phy + 0xa0, 0);
        put(phy + 0x24, 0);
    }
}
// The words of the link in the order in which Linux writes them (dsi_7nm_phy_enable, dsi_pll_commit, dsi_pll_config_hzindep_reg).
constexpr uint16_t kPhyEarly[] = {0x114, 0x034, 0x038, 0x018, 0x020, 0x110, 0x030, 0x10c, 0x0ec, 0x0f0, 0x104, 0x108, 0x0f4, 0x0f8, 0x0fc, 0x100};
constexpr uint16_t kPhyLate[] = {0x0a0, 0x0b0, 0x028, 0x02c, 0x040, 0x0b4, 0x0b8, 0x0bc, 0x0c0, 0x0c4, 0x0c8, 0x0cc, 0x0d0, 0x0d4, 0x0d8, 0x0dc, 0x0e0, 0x0e4, 0x0e8};
constexpr uint16_t kPllWords[] = {0x0bc, 0x0e0, 0x0e4, 0x0e8, 0x0ec, 0x158, 0x194, 0x250, 0x248, 0x258, 0x240, 0x018, 0x004, 0x010, 0x020, 0x024, 0x044, 0x068,
                                  0x078, 0x0a8, 0x0b8, 0x0c8, 0x160, 0x168, 0x170, 0x178, 0x190, 0x090, 0x094, 0x260, 0x150, 0x154, 0x0ac, 0x198, 0x230, 0x27c};
inline bool linkUp()
{
    gStep = "link";
    for (const uint32_t dsi : kDsi) {
        put(dsi + 0x12c, 1u << 24 | 1);
        wait(1000);
        put(dsi + 0x12c, 0);
        wait(100);
    }
    for (const uint32_t phy : kPhy) {
        put(phy + 0x1ac, 1);
        wait(500);
        if (!until(phy + 0x140, 1, 1, 5, 2000, "the link's reference did not come up")) return false;
        put(phy + 0x24, 0x60);
        put(phy + 0x3c, 0);
        put(phy + 0x1c, 0);
        for (const uint16_t w : kPhyEarly) back(phy + w);
        put(phy + 0x24, 0x7f);
        for (const uint16_t w : kPhyLate) back(phy + w);
        back(phy + 0x10);
        put(phy + 0x14, was(phy + 0x14) & ~0x30u);
        for (uint32_t lane = 0; lane < 5; ++lane) for (uint32_t w = 0; w < 0x1c; w += 4) back(phy + 0x200 + 0x80 * lane + w);
    }
    gStep = "link's PLL";
    for (const uint32_t phy : kPhy) back(phy + kPll + 0x28);
    wait(1);
    for (const uint32_t phy : kPhy) {
        const bool leads = was(phy + 0x3c) & 1;
        for (const uint16_t w : kPllWords) if (leads || w == 0x260) back(phy + kPll + w);
        if (!leads) continue;
        put(phy + 0x3c, 1);
        if (!until(phy + kPll + 0x1b0, 1, 1, 100, 10000, "the link's PLL did not lock")) return false;
    }
    for (const uint32_t phy : kPhy) {
        put(phy + 0x128, 1);
        wait(1);
        put(phy + 0x128, 0);
        wait(1);
        back(phy + 0x30);
        back(phy + 0x24);
        back(phy + 0x14);
        put(phy + 0x1c, 1);
    }
    return true;
}
inline bool powerDown()
{
    gStep = "memory port";
    if (gKeep & 64) put(kVbif + 4, rd(kVbif + 4) | 1);
    put(kVbif + 0x208, 1);
    for (unsigned n = 0; n < 40 && !(rd(kVbif + 0x20c) & 1); ++n) wait(100);        // nothing is read any more; no answer is no reason to stop
    gStep = "link off";
    for (const uint32_t dsi : kDsi) { put(dsi + kControlWord, 0); put(dsi + kHostClock, 0); }
    if (!clocksDown()) return false;
    for (unsigned n = 0; n < 2; ++n) if (!park(kPclk[n]) || !park(kByte[n]) || !park(kEsc[n])) return false;
    linkDown();
    gStep = "sources off";
    if (!park(kMdpSource) || !park(kVsyncSource)) return false;
    if (!(gKeep & 32)) gccWr(kMemoryPath, gccRd(kMemoryPath) & ~1u);
    if (!park(kAhbSource)) return false;
    if (!branchOff(kAhb1) || !branchOff(kAhb)) return false;
    gStep = "power off";
    for (unsigned n = 2; n--;) {
        const uint32_t d = kCc + kDomains[n];
        if (was(d) & 1 || gKeep & 16) continue;                   // it was off
        if (rd(d) & 2) { put(d, rd(d) & ~2u); wait(1); }
        put(d, rd(d) | 1);
        if (!until(d + 4, 1u << 15, 1u << 15, 2, 5000, "the power did not go off")) return false;
    }
    for (unsigned n = 0; n < 2; ++n) if (pllRan(n)) pllDown(n);
    return true;
}
inline bool restored(Kind kind, uint32_t o)
{
    switch (kind) {
    case kPlain: return true;
    case kTop: return o == 0x004 || o == 0x028 || (o >= 0x060 && o < 0x070) || o == 0x124 || o == 0x2f4 || o == 0x2f8 || o == 0x350 || o == 0x3f0 || (o >= 0x410 && o < 0x490);
    case kPort: return (o >= 0x004 && o < 0x190) || o >= 0x550;   // not the errors' and the halt's words
    case kFeed: return !(o == 0 || o == 0xac || o == 0xb0 || (o >= 0x1c0 && o <= 0x1c8) || o == 0x26c || o == 0x278 || o == 0x298 || (o >= 0x2ac && o <= 0x2b4));
    case kControl: return o <= 0x014 || (o >= 0x040 && o < 0x0c0) || (o >= 0x0e4 && o <= 0x0fc) || (o >= 0x12c && o <= 0x134);
    default: return false;
    }
}
// The host's settings; not its states, triggers and counters.
constexpr uint16_t kHostWords[] = {0x010, 0x014, 0x018, 0x01c, 0x020, 0x024, 0x028, 0x02c, 0x030, 0x034, 0x038, 0x03c, 0x040, 0x044, 0x050, 0x054, 0x058, 0x05c, 0x060, 0x064,
    0x07c, 0x080, 0x084, 0x088, 0x08c, 0x0ac, 0x0b0, 0x0b8, 0x0bc, 0x0c4, 0x0c8, 0x0cc, 0x10c, 0x124, 0x130, 0x144, 0x160, 0x164, 0x168, 0x16c, 0x170, 0x174, 0x178, 0x194,
    0x19c, 0x1a0, 0x1a4, 0x1a8, 0x1ac, 0x1b0, 0x1b4, 0x1b8, 0x1bc, 0x1c0, 0x1cc, 0x1d0, 0x1d4, 0x1e8, 0x1f0, 0x1f8, 0x1fc, 0x200, 0x2a0, 0x2a4, 0x2a8, 0x2ac, 0x2b0, 0x2b4,
    0x2b8, 0x2bc, 0x2c0, 0x2c8, 0x2d0, 0x2d4, 0x2d8, 0x310, 0x330, 0x390};
inline bool powerUp()
{
    gStep = "power on";
    gccWr(kMemoryPath, gccRd(kMemoryPath) | 1);
    for (unsigned n = 0; n < 500 && gccRd(kMemoryPath) >> 31; ++n) wait(2);
    static const uint16_t always[] = {0xe054, 0xe074, 0xc008, 0xc00c, 0xc004, 0xf000};
    for (const uint16_t a : always) if (rd(kCc + a) != was(kCc + a)) back(kCc + a);
    for (const uint32_t domain : kDomains) {
        const uint32_t d = kCc + domain;
        if (was(d) & 1) continue;
        put(d, was(d) & ~(kStopped | 3u));
        if (!until(d + 4, 1u << 16, 1u << 16, 2, 5000, "the power did not come on")) return false;
        wait(10);
        if (was(d) & 2) put(d, was(d) & ~kStopped);
    }
    if (!pllUp(0) || !pllUp(1) || !unpark(kAhbSource) || !branchOn(kAhb) || !branchOn(kAhb1)) return false;
    if (!unpark(kMdpSource) || !unpark(kVsyncSource)) return false;
    static const uint32_t core[] = {0x800c, 0xa004, 0x8018, 0xa010, 0x8024, 0xa01c};
    for (const uint32_t b : core) if (!branchOn(b)) return false;
    for (unsigned n = 0; n < 2; ++n) if (!unpark(kEsc[n])) return false;
    if (!branchOn(0x8038) || !branchOn(0x803c) || !linkUp()) return false;
    gStep = "link's clocks";
    for (unsigned n = 0; n < 2; ++n) {
        if (!unpark(kByte[n]) || !unpark(kPclk[n], true)) return false;
        back(kCc + kByteDiv[n]);
    }
    static const uint32_t leaf[] = {0x8028, 0x8030, 0x802c, 0x8034, 0x8004, 0x8008};
    for (const uint32_t b : leaf) if (!branchOn(b)) return false;
    gStep = "host";
    for (const uint32_t dsi : kDsi) {
        put(dsi + kControlWord, 0);
        for (const uint16_t w : kHostWords) back(dsi + w);
        put(dsi + 0x15c, 0);                                      // no test picture
        put(dsi + kInterrupts, was(dsi + kInterrupts) & kMasks);  // with the power come some that nobody takes
    }
    hostReset();
    for (const uint32_t phy : kPhy) { put(phy + 0x1c, 0); wait(1); put(phy + 0x1c, 1); }
    gStep = "picture";
    put(kVbif + 0x208, 0);
    const uint32_t *w = gWas;
    for (const Block &b : kBlocks) {
        for (uint32_t i = 0; b.kind >= kPlain && i < b.words; ++i)
            if (restored(b.kind, b.at - (b.kind == kTop ? kMdp : b.at) + 4 * i) && rd(b.at + 4 * i) != w[i]) put(b.at + 4 * i, w[i]);
        w += b.words;
    }
    const uint32_t packers = was(kCtl + 0xe8), merge = was(kCtl + 0xe4), feeds = was(kCtl + 0xf4);
    if (packers) put(kCtl + 0x104, packers);
    if (merge) put(kCtl + 0x100, merge);
    put(kCtl + 0x110, feeds);
    put(kCtl + 0x18, 3u | 3u << 6 | 1u << 17 | (packers ? 1u << 22 : 0) | (merge ? 1u << 23 : 0) | 1u << 31);
    return true;
}

// Both links send pictures and nothing else is under way: else the stored words are no working setting.
inline bool works()
{
    if ((rd(kCc + 0x9000 + 4) & 3u << 15) != 1u << 16 || rd(kCc + kAhb) & kStopped || rd(kCc + 0x800c) & kStopped) return fail("the display is off", kCc + 0x9004, rd(kCc + 0x9004));
    for (const uint32_t dsi : kDsi) if ((rd(dsi + kControlWord) & 3) != 3) return fail("a link sends no pictures", dsi + 4, rd(dsi + 4));
    for (const uint32_t intf : kIntf) if (!(rd(intf) & 1)) return fail("a feed is off", intf, rd(intf));
    return true;
}
inline bool up()
{
    bool good = true;
    if (gLevel == 3) good = powerUp();
    else if (gLevel == 2) good = clocksUp();
    if (!good) return false;                                       // gLevel stays: the registers may be out of reach
    good = panelUp();
    gLevel = 0;
    return good;
}
// To that level, or back to where it was. The caller has the words' room and the packet's page ready.
inline bool down(uint32_t level)
{
    gStep = "", gFailed = "", gStores = 0;
    if (!level || gLevel || !works()) return false;
    store();
    gLevel = 1;
    bool good = panelDown();
    if (good && level >= 2) {
        gLevel = level >= 3 ? 3 : 2;
        good = level >= 3 ? powerDown() : clocksDown();
    }
    if (good) gStep = "at rest";
    else (void)up();
    return good;
}
}   // namespace screen_rest
