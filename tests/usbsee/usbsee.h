// SPDX-License-Identifier: BSD-2-Clause-Patent
// usbsee: what a set of USB devices means in plain words. Knows nothing of macOS, so it can be tested with made-up hubs (usbhub-test.cpp).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct Seen {
    uint32_t location = 0;                // macOS: the bus in the top byte, then one digit a hub port
    unsigned speed = 0;                   // 1: 12, 2: 1.5, 3: 480 Mbit/s, 4: 5, 5: 10, 6: 20 Gbit/s
    unsigned cls = 0, protocol = 0, vendor = 0, product = 0;
    int milliamps = -1;                   // asked for in the first configuration; -1: not known
    bool self = false, refused = false, configured = false;   // has its own supply; macOS had not enough current for it; is in use
    std::string name, drivers, kinds;     // kinds: "keyboard, mouse"
    uint64_t events = 0, reports = 0;     // so far: what macOS's event server got, what a driver outside the kernel was handed
    bool input() const { return !kinds.empty(); }
    bool hub() const { return cls == 9; }
};

// The device's own words: the 18 bytes of its device descriptor and its first configuration.
inline bool seenDescriptors(Seen &s, const uint8_t *device, size_t deviceBytes, const uint8_t *config, size_t configBytes)
{
    if (deviceBytes >= 18 && device[0] >= 18 && device[1] == 1) {
        s.cls = device[4];
        s.protocol = device[6];
        s.vendor = device[8] | device[9] << 8;
        s.product = device[10] | device[11] << 8;
    } else if (deviceBytes) return false;
    if (configBytes < 9 || config[0] < 9 || config[1] != 2) return false;
    s.self = config[7] & 0x40;
    s.milliamps = config[8] * (s.speed >= 4 ? 8 : 2);
    return true;
}

inline unsigned seenDepth(uint32_t location)                   // hubs between it and the socket
{
    unsigned n = 0;
    for (int shift = 20; shift >= 0; shift -= 4) n += (location >> shift & 15) != 0;
    return n ? n - 1 : 0;
}
inline uint32_t seenParent(uint32_t location)                  // the hub it hangs on, 0: the socket
{
    if (!seenDepth(location)) return 0;
    for (int shift = 0; shift <= 20; shift += 4) if (location >> shift & 15) return location & ~(15u << shift);
    return 0;
}
inline std::string seenPlace(uint32_t location)                // "1.4.2"
{
    std::string text;
    for (int shift = 20; shift >= 0; shift -= 4) if (const unsigned port = location >> shift & 15) text += (text.empty() ? "" : ".") + std::to_string(port);
    return text;
}
inline const Seen *seenAt(const std::vector<Seen> &all, uint32_t location)
{
    for (const Seen &s : all) if (s.location == location) return &s;
    return nullptr;
}
inline std::string seenLine(const Seen &s)
{
    static const char *const speeds[] = {"speed unknown", "12 Mbit/s", "1.5 Mbit/s", "480 Mbit/s", "5 Gbit/s", "10 Gbit/s", "20 Gbit/s"};
    std::string t = seenPlace(s.location) + "  " + (s.hub() ? "hub" : s.input() ? s.kinds : "device") + " \"" + s.name + "\", " + speeds[s.speed < 7 ? s.speed : 0];
    if (s.hub() && s.speed == 3) t += s.protocol == 2 ? ", a translator for every port" : s.protocol == 1 ? ", one translator for all slow devices" : "";
    if (s.milliamps >= 0) t += (s.self ? ", own supply" : ", power from the tablet") + std::string(", asks for ") + std::to_string(s.milliamps) + " mA";
    if (s.refused) t += ", NOT ENOUGH CURRENT for it";
    t += s.drivers.empty() ? ", NO DRIVER" : ", driver " + s.drivers;
    return t;
}
// A USB 3 hub is two hubs in one case: this is the other half, or null.
inline const Seen *seenTwin(const std::vector<Seen> &all, const Seen &hub)
{
    for (const Seen &s : all)
        if (s.hub() && s.vendor == hub.vendor && (s.speed >= 4) != (hub.speed >= 4) && seenDepth(s.location) == seenDepth(hub.location)) return &s;
    return nullptr;
}
// What is worth saying about the whole; one sentence each. "BAD" begins a fault, "note" does not.
inline std::vector<std::string> seenFindings(const std::vector<Seen> &all)
{
    std::vector<std::string> out;
    if (all.empty()) return {"BAD macOS sees no USB device at all"};
    for (const Seen &s : all) {
        const std::string who = seenPlace(s.location) + " \"" + s.name + "\"";
        unsigned below = 0;
        int asked = 0;
        for (const Seen &c : all) if (seenParent(c.location) == s.location && c.location != s.location) { ++below; asked += c.milliamps > 0 && !c.self ? c.milliamps : 0; }
        if (const uint32_t up = seenParent(s.location)) if (!seenAt(all, up)) out.push_back("BAD " + who + ": the hub it hangs on is missing");
        if (s.refused) out.push_back("BAD " + who + " got no current: use a hub with its own supply");
        if (s.drivers.empty()) out.push_back("BAD " + who + ": no driver of macOS took it");
        if (!s.hub()) continue;
        const Seen *twin = s.speed >= 3 ? seenTwin(all, s) : nullptr;
        unsigned beside = 0;
        if (twin) for (const Seen &c : all) beside += seenParent(c.location) == twin->location;
        if (!below && !beside) out.push_back("note " + who + ": nothing behind this hub");
        if (s.speed >= 4 && !twin) out.push_back("BAD " + who + ": only the USB 3 half of the hub is there, keyboards and mice need the other one");
        if (s.speed < 3) out.push_back("note " + who + ": the hub runs at 12 Mbit/s only");
        if (!s.self && asked > 400) out.push_back("note " + who + ": what hangs on it asks for " + std::to_string(asked) + " mA, a hub without its own supply may give 400 (USB 2) or 750 (USB 3)");
    }
    return out;
}
