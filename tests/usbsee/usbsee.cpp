// SPDX-License-Identifier: BSD-2-Clause-Patent
// usbsee [seconds]: watches the USB port of the tablet and says in plain words what comes, what goes and whether keys and movements arrive.
// Reads only: macOS's registry and each device's configuration words. Never opens a device, never sees WHICH key was pressed: it reads
// macOS's own counters of input events. No serial numbers are shown. Needs no permission.
//   xcrun clang++ -std=c++17 -O2 -Wall -Wextra -target arm64-apple-macos14 usbsee.cpp -framework IOKit -framework CoreFoundation -o usbsee
#include "usbsee.h"
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <map>
#include <sys/sysctl.h>
#include <unistd.h>

static uint64_t number(CFTypeRef value, uint64_t otherwise = 0)
{
    int64_t n = 0;
    return value && CFGetTypeID(value) == CFNumberGetTypeID() && CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt64Type, &n) ? static_cast<uint64_t>(n) : otherwise;
}
static uint64_t number(io_registry_entry_t e, CFStringRef key, uint64_t otherwise = 0)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(e, key, nullptr, 0);
    const uint64_t n = number(v, otherwise);
    if (v) CFRelease(v);
    return n;
}
static std::string text(io_registry_entry_t e, CFStringRef key)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(e, key, nullptr, 0);
    char s[128] = "";
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) (void)CFStringGetCString(static_cast<CFStringRef>(v), s, sizeof s, kCFStringEncodingUTF8);
    if (v) CFRelease(v);
    return s;
}
static void add(std::string &list, const std::string &word)
{
    if (!word.empty() && (", " + list + ",").find(", " + word + ",") == std::string::npos) list += (list.empty() ? "" : ", ") + word;
}
static void configuration(io_service_t device, Seen &s)
{
    IOCFPlugInInterface **plug = nullptr;
    SInt32 score = 0;
    if (IOCreatePlugInInterfaceForService(device, kIOUSBDeviceUserClientTypeID, kIOCFPlugInInterfaceID, &plug, &score) || !plug) return;
    IOUSBDeviceInterface **usb = nullptr;
    (void)(*plug)->QueryInterface(plug, CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID), reinterpret_cast<LPVOID *>(&usb));
    IODestroyPlugInInterface(plug);
    if (!usb) return;
    IOUSBConfigurationDescriptorPtr c = nullptr;
    if (!(*usb)->GetConfigurationDescriptorPtr(usb, 0, &c) && c) (void)seenDescriptors(s, nullptr, 0, reinterpret_cast<const uint8_t *>(c), 9);
    (*usb)->Release(usb);
}
// Everything below a device up to the next device: drivers, kinds of input, counters.
static void below(io_registry_entry_t parent, Seen &s)
{
    io_iterator_t children = 0;
    if (IORegistryEntryGetChildIterator(parent, kIOServicePlane, &children)) return;
    while (io_registry_entry_t e = IOIteratorNext(children)) {
        io_name_t cls = "";
        (void)IOObjectGetClass(e, cls);
        if (!IOObjectConformsTo(e, "IOUSBHostDevice")) {
            if (!IOObjectConformsTo(e, "IOUserClient") && !IOObjectConformsTo(e, "IOUSBHostInterface")) {
                const std::string user = text(e, CFSTR("IOUserClass"));
                if (IOObjectConformsTo(parent, "IOUSBHostInterface") || IOObjectConformsTo(parent, "IOUSBHostDevice")) add(s.drivers, user.empty() ? cls : user);
            }
            if (IOObjectConformsTo(e, "IOHIDDevice")) {
                const uint64_t page = number(e, CFSTR("PrimaryUsagePage")), use = number(e, CFSTR("PrimaryUsage"));
                add(s.kinds, page == 1 && (use == 6 || use == 7) ? "keyboard" : page == 1 && (use == 1 || use == 2) ? "mouse" : page == 13 ? "touch" : page == 12 ? "media keys" : "other input");
            }
            const bool listener = IOObjectConformsTo(e, "IOHIDEventServiceUserClient");   // macOS's event server, one a service
            if (listener || IOObjectConformsTo(e, "IOHIDInterface")) {
                CFTypeRef d = IORegistryEntryCreateCFProperty(e, CFSTR("DebugState"), nullptr, 0);
                if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) {
                    CFDictionaryRef state = static_cast<CFDictionaryRef>(d);
                    if (listener) s.events += number(CFDictionaryGetValue(state, CFSTR("EnqueueEventCount")));
                    else s.reports += number(CFDictionaryGetValue(state, CFSTR("ReportAvailableCalls")));
                }
                if (d) CFRelease(d);
            }
            below(e, s);
        }
        IOObjectRelease(e);
    }
    IOObjectRelease(children);
}
static std::vector<std::pair<uint64_t, Seen>> look()
{
    static std::map<uint64_t, Seen> asked;                      // the configuration words do not change
    std::vector<std::pair<uint64_t, Seen>> all;
    io_iterator_t found = 0;
    if (IOServiceGetMatchingServices(MACH_PORT_NULL, IOServiceMatching("IOUSBHostDevice"), &found)) return all;
    while (io_service_t e = IOIteratorNext(found)) {
        uint64_t id = 0;
        (void)IORegistryEntryGetRegistryEntryID(e, &id);
        Seen s;
        s.speed = static_cast<unsigned>(number(e, CFSTR("USBSpeed")));
        if (!asked.count(id)) { configuration(e, s); asked[id] = s; }
        s = asked[id];
        s.location = static_cast<uint32_t>(number(e, CFSTR("locationID")));
        s.cls = static_cast<unsigned>(number(e, CFSTR("bDeviceClass")));
        s.protocol = static_cast<unsigned>(number(e, CFSTR("bDeviceProtocol")));
        s.vendor = static_cast<unsigned>(number(e, CFSTR("idVendor")));
        s.product = static_cast<unsigned>(number(e, CFSTR("idProduct")));
        s.refused = number(e, CFSTR("kUSBFailedRequestedPower")) != 0;
        s.configured = number(e, CFSTR("kUSBCurrentConfiguration")) != 0;
        s.name = text(e, CFSTR("USB Product Name"));
        if (s.name.empty()) { char n[24]; snprintf(n, sizeof n, "%04x:%04x", s.vendor, s.product); s.name = n; }
        below(e, s);
        all.emplace_back(id, s);
        IOObjectRelease(e);
    }
    IOObjectRelease(found);
    return all;
}
static int value(const char *name)
{
    int v = -1;
    size_t n = sizeof v;
    return sysctlbyname(name, &v, &n, nullptr, 0) ? -1 : v;
}

int main(int count, char **words)
{
    const int seconds = count > 1 ? atoi(words[1]) : 0;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (count > 2 || seconds < 0 || seconds > 3600 || (count > 1 && !seconds)) { puts("usbsee [seconds up to 3600]: what hangs on the USB port, and do keys arrive"); return 2; }
    int mode = value("kern.tb321fu_usb");
    const auto port = [](int m) { return m < 0 ? "this is not the tablet" : m == 0 ? "the port belongs to the console (no accessory)" : "the port belongs to macOS (host mode)"; };
    printf("0 s: %s, by itself: %d\n", port(mode), value("kern.tb321fu_usb_auto"));
    std::map<uint64_t, Seen> known, ever;
    std::map<uint64_t, Seen> first;                             // the counters as the device came
    std::map<uint64_t, bool> spoke;
    unsigned lost = 0;
    for (int half = 0; half <= 2 * seconds; ++half) {
        if (half) usleep(500000);
        const int t = half / 2, now = value("kern.tb321fu_usb");
        if (now != mode) printf("%d s: %s\n", t, port(mode = now));
        std::map<uint64_t, Seen> here;
        for (const auto &[id, s] : look()) {
            here[id] = ever[id] = s;
            const auto old = known.find(id);
            if (old == known.end()) { printf("%d s: came  %s\n", t, seenLine(s).c_str()); first[id] = s; }
            else if (old->second.drivers != s.drivers || old->second.kinds != s.kinds) printf("%d s: now   %s\n", t, seenLine(s).c_str());
            if (s.input() && s.events > first[id].events && !spoke[id]) { spoke[id] = true; printf("%d s: INPUT ARRIVES from %s\n", t, seenLine(s).c_str()); }
        }
        for (const auto &[id, s] : known) if (!here.count(id)) { ++lost; printf("%d s: gone  %s  \"%s\"\n", t, seenPlace(s.location).c_str(), s.name.c_str()); }
        known = here;
    }
    puts("--- what is there now");
    std::vector<Seen> all;
    for (const auto &[id, s] : known) all.push_back(s);
    for (const Seen &s : all) printf("%*s%s\n", 2 * static_cast<int>(seenDepth(s.location)), "", seenLine(s).c_str());
    unsigned bad = 0;
    for (const std::string &f : seenFindings(all)) { bad += f.compare(0, 3, "BAD") == 0; puts(f.c_str()); }
    for (const auto &[id, s] : ever) {
        if (!s.input()) continue;
        const uint64_t events = s.events - first[id].events, reports = s.reports - first[id].reports;
        printf("%s \"%s\" (%s): %llu input events%s\n", seenPlace(s.location).c_str(), s.name.c_str(), s.kinds.c_str(), static_cast<unsigned long long>(events), events ? ": IT WORKS" :
               reports ? ", but the device does send: the driver makes nothing of it" : seconds ? ": NOTHING ARRIVED while watching" : " (not watched: give a number of seconds)");
    }
    printf("RESULT: %zu devices, %u faults, %u went away while watching\n", all.size(), bad, lost);
    return bad ? 1 : 0;
}
