// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host test for hubs, keyboards and mice: our own rules (package/usb/Tb321fuUsb.h) and the words of tests/usbsee against made-up bus trees.
// Apple's hub and keyboard drivers are not in here and are not tested by it.
#include <cstdio>
#include "../../package/usb/Tb321fuUsb.h"
#include "../usbsee/usbsee.h"
static int bad, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++bad; std::printf("line %d: %s\n", __LINE__, #x); } } while (0)

// ---- the core's words, on a made-up register file ----
static void words()
{
    HostWord w[kHostWords];
    CHECK(usbHostWords(0x3136302a, w) == 1);                            // 1.60: the last two are not for it
    CHECK(usbHostWords(0x3137302a, w) == 3 && usbHostWords(0x3139302a, w) == 3);
    uint32_t reg[3] = {0x0200c010 | 1u << 14, 0x0004018a | 1u << 26 | 5u << 21, 0x00000400}, was[3], kept[3];
    for (unsigned i = 0; i < 3; ++i) { was[i] = reg[i]; kept[i] = reg[i] & w[i].mask; }
    for (unsigned twice = 0; twice < 2; ++twice) for (unsigned i = 0; i < 3; ++i) reg[i] = (reg[i] & ~w[i].mask) | w[i].value;
    CHECK(!(reg[0] & 1u << 14) && (reg[0] & 1u << 17) && (reg[1] >> 21 & 7) == 1 && (reg[1] & 1u << 26) && (reg[2] & 1u << 16));
    reg[1] &= ~(1u << 26);                                              // Tb321fuUsb3.cpp changes its own bit of this word in between
    for (unsigned i = 0; i < 3; ++i) { CHECK(!(w[i].value & ~w[i].mask)); reg[i] = (reg[i] & ~w[i].mask) | kept[i]; }
    CHECK(reg[0] == was[0] && reg[1] == (was[1] & ~(1u << 26)) && reg[2] == was[2]);
}

// ---- sockets ----
constexpr uint32_t at(unsigned partner, bool gives, unsigned mode = 5) { return partner << 29 | 1u << 19 | (gives ? 1u << 20 : 0) | mode << 16; }
static void sockets()
{
    CHECK(socketWantsHost(at(2, true)) && socketWantsHost(at(4, true)));
    CHECK(socketWantsHost(at(2, false, 3)) && socketWantsHost(at(4, false, 3)));   // a hub with its own supply
    CHECK(!socketWantsHost(at(1, false, 3)) && !socketWantsHost(at(1, true)) && !socketWantsHost(at(3, true)) && !socketWantsHost(at(5, true)) && !socketWantsHost(at(6, true)));
    CHECK(!socketWantsHost(at(2, true) & ~(1u << 19)));
    CHECK(!socketWantsHost(0x202b5a46) && socketWantsHost(0x403d5a46) && socketWantsHost(0x403b1246));   // said by the tablet: a Mac, the drive, a Mac with roles swapped
    CHECK(hostSocket(at(2, true), 0, false) == 1 && hostSocket(0, at(2, true), false) == 0 && hostSocket(0, at(2, true), true) == 2);
    CHECK(hostSocket(at(2, true), at(2, true), true) == 1 && hostSocket(at(1, false), at(2, true), true) == 2 && hostSocket(0, 0, true) == 0);
}

// ---- one session, as worker() in Tb321fuUsbWake.cpp lives it: every half second a look at port and sockets ----
struct Session {
    HostStay stay;
    HostCare care;
    unsigned afresh = 0;
    bool host = true;
    // connected: the port's word; device: macOS has one; socket: what the type-C manager says
    void run(double seconds, bool connected, bool device, uint32_t socket)
    {
        for (int half = 1; half <= seconds * 2 && host; ++half) {
            const bool gone = !connected && half % 5 == 0 && hostSocket(socket, 0, false) != 1;
            if (care.step(500, connected, device)) { ++afresh; stay = HostStay(); continue; }
            if (stay.step(500, connected, !gone)) host = false;
        }
    }
};
static void sessions()
{
    { Session s; s.run(3600, true, true, at(2, true)); CHECK(s.host && !s.afresh); }                                  // an hour of typing
    { Session s; s.run(60, true, true, at(2, true)); s.run(6, false, false, 0); CHECK(!s.host); }                      // pulled out in the middle of a transfer
    { Session s; s.run(60, true, true, at(2, true)); s.run(2, false, false, 0); s.run(9, true, false, at(2, true)); s.run(60, true, true, at(2, true)); CHECK(s.host && !s.afresh); }
    // a charger is plugged into the hub: power goes the other way, the hub drops off for 2 s and comes back
    { Session s; s.run(60, true, true, at(2, true)); s.run(2, false, false, at(2, false, 3)); s.run(60, true, true, at(2, false, 3)); CHECK(s.host && !s.afresh); }
    { Session s; s.run(600, true, false, at(2, true)); CHECK(s.host && s.afresh == 3); }                               // never answers: three times, then left alone
    { Session s; s.run(11, true, false, at(2, true)); CHECK(s.afresh == 1); s.run(30, true, true, at(2, true)); s.run(100, true, false, at(2, true)); CHECK(s.afresh == 4); }
    // the root port never carries a suspend, but resets, power and test words pass: a hub's own ports are not touched, their words go through transfers
    CHECK(usbPortWrite(kPortBase, 1u << 16 | 3u << 5 | 1u << 9) == 1u << 9 && usbPortWrite(kPortBase, 1u << 4 | 1u << 9) == (1u << 4 | 1u << 9));
    CHECK(usbPortWrite(kPortBase + 16, 1u << 31 | 1u << 9) == (1u << 31 | 1u << 9));
}

// ---- made-up buses, from descriptor bytes ----
static Seen make(uint32_t location, unsigned speed, uint8_t cls, uint8_t protocol, uint16_t vendor, uint8_t attributes, uint8_t power, const char *name, const char *kinds = "")
{
    const uint8_t d[18] = {18, 1, static_cast<uint8_t>(speed >= 4 ? 0x20 : 0), static_cast<uint8_t>(speed >= 4 ? 3 : 2), cls, 0, protocol, 64,
                           static_cast<uint8_t>(vendor), static_cast<uint8_t>(vendor >> 8), 0x34, 0x12, 0, 1, 1, 2, 0, 1};
    const uint8_t c[9] = {9, 2, 25, 0, 1, 1, 0, attributes, power};
    Seen s;
    s.location = location;
    s.speed = speed;
    CHECK(seenDescriptors(s, d, sizeof d, c, sizeof c));
    CHECK(s.cls == cls && s.vendor == vendor && s.product == 0x1234);
    s.name = name;
    s.kinds = kinds;
    s.drivers = "x";
    s.configured = true;
    return s;
}
static bool says(const std::vector<Seen> &all, const char *what)
{
    for (const std::string &f : seenFindings(all)) if (f.find(what) != std::string::npos) return true;
    return false;
}
static unsigned faults(const std::vector<Seen> &all)
{
    unsigned n = 0;
    for (const std::string &f : seenFindings(all)) n += f.compare(0, 3, "BAD") == 0;
    return n;
}
static void trees()
{
    const Seen single = make(0x00100000, 3, 9, 1, 0x05e3, 0xe0, 50, "4 port hub"), multi = make(0x00100000, 3, 9, 2, 0x0424, 0xc0, 1, "7 port hub");
    const Seen keyboard = make(0x00110000, 2, 0, 0, 0x413c, 0xa0, 50, "keys", "keyboard"), mouse = make(0x00140000, 2, 0, 0, 0x046d, 0xa0, 49, "mouse", "mouse");
    CHECK(seenPlace(0x00142000) == "1.4.2" && seenParent(0x00142000) == 0x00140000 && seenParent(0x00100000) == 0 && seenDepth(0x00142000) == 2 && seenParent(0x01110000) == 0x01100000);
    CHECK(single.milliamps == 100 && !(single.self && multi.milliamps != 2));
    // low speed keyboard and mouse behind a high speed hub with one translator, then with one a port
    CHECK(faults({single, keyboard, mouse}) == 0 && faults({multi, keyboard, mouse}) == 0);
    CHECK(seenLine(single).find("one translator for all") != std::string::npos && seenLine(multi).find("for every port") != std::string::npos);
    CHECK(seenLine(keyboard).find("1.1  keyboard \"keys\", 1.5 Mbit/s, power from the tablet, asks for 100 mA") == 0);
    // seven ports, all taken
    std::vector<Seen> seven{multi};
    for (uint32_t port = 1; port <= 7; ++port) seven.push_back(make(0x00100000 | port << 16, port & 1 ? 1 : 2, 0, 0, 0x1000, 0xa0, 50, "d", "mouse"));
    CHECK(faults(seven) == 0 && !says(seven, "asks for"));              // its own supply
    seven[0] = make(0x00100000, 3, 9, 1, 0x05e3, 0xa0, 50, "7 port hub");
    CHECK(faults(seven) == 0 && says(seven, "asks for 700 mA"));
    // a hub behind a hub (many "7 port" hubs are that), a low speed keyboard at its end; then the middle one is pulled out
    const Seen inner = make(0x00140000, 3, 9, 1, 0x05e3, 0xe0, 50, "inner"), far = make(0x00142000, 2, 0, 0, 0x413c, 0xa0, 50, "keys", "keyboard");
    CHECK(faults({single, inner, far}) == 0 && seenDepth(far.location) == 2);
    CHECK(faults({single, far}) == 1 && says({single, far}, "hub it hangs on is missing"));
    // the deepest place USB allows: five hubs, then a device
    std::vector<Seen> deep;
    for (unsigned n = 0; n < 5; ++n) deep.push_back(make(0x00111110u & ~((1u << (20 - 4 * n)) - 1), 3, 9, 1, 0x05e3, 0xe0, 50, "h"));
    deep.push_back(make(0x00111111, 2, 0, 0, 1, 0xa0, 50, "k", "keyboard"));
    CHECK(faults(deep) == 0 && seenDepth(0x00111111) == 5);
    // a USB 3 hub is two hubs: both halves, the mouse on the slow one, a drive on the fast one
    const Seen slow = make(0x00100000, 3, 9, 2, 0x2109, 0xe0, 0, "hub 2"), fast = make(0x00200000, 4, 9, 3, 0x2109, 0xe0, 0, "hub 3");
    const Seen mouse3 = make(0x00130000, 1, 0, 0, 0x046d, 0xa0, 49, "m", "mouse"), drive = make(0x00210000, 4, 0, 0, 0x0781, 0x80, 112, "drive");
    CHECK(drive.milliamps == 896 && seenTwin({slow, fast}, slow)->location == fast.location && seenTwin({slow, fast}, fast)->location == slow.location);
    CHECK(faults({slow, fast, mouse3, drive}) == 0 && !says({slow, fast, mouse3}, "nothing behind") && says({slow, fast}, "nothing behind"));
    CHECK(faults({fast, drive}) == 1 && says({fast, drive}, "only the USB 3 half") && faults({slow, mouse3}) == 0);
    // what can go wrong with one device
    Seen poor = keyboard;
    poor.drivers.clear();
    poor.refused = true;
    CHECK(faults({single, poor}) == 2 && says({single, poor}, "no driver") && says({single, poor}, "got no current") && faults({}) == 1);
    CHECK(says({make(0x00100000, 1, 9, 0, 1, 0xe0, 50, "old")}, "12 Mbit/s only"));
    // broken descriptors are refused, not believed
    Seen broken;
    const uint8_t zero[18] = {}, shortened[4] = {9, 2, 25, 0};
    CHECK(!seenDescriptors(broken, zero, 18, zero, 9) && !seenDescriptors(broken, nullptr, 0, shortened, 4) && broken.milliamps == -1);
}

int main()
{
    words();
    sockets();
    sessions();
    trees();
    std::printf("hubs, sockets, sessions, words: %d checks, %d wrong\n", checks, bad);
    return bad != 0;
}
