// SPDX-License-Identifier: BSD-2-Clause-Patent
// Turns the picture with the tablet while nobody is logged in: the login window's part of Turn Screen (../turn-screen/main.swift), which is an agent of the
// user's session. Runs in the login window's session (LaunchAgents/org.unixnu.tb321fu.loginturn.plist). Once somebody is logged in it does nothing:
// no clock runs, it only waits to hear that they are gone. Reads kern.tb321fu_motion (0, 90, 180, 270; anything else: not known).
#include <CoreGraphics/CoreGraphics.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <dlfcn.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

enum { kUnknown = -1, kTries = 12, kAgain = 3 };
static int g_last = kUnknown, g_kept = kUnknown, g_failed, g_again, g_hadUser;
static CFAbsoluteTime g_notBefore;
static CFRunLoopTimerRef g_clock;
static char **g_argv;

static bool known(int way) { return way == 0 || way == 90 || way == 180 || way == 270; }

// The way to turn to now, or kUnknown. A turn only on a change; lying flat since the start it is the last session's way, once.
static int step(int held, int kept, int *last)
{
    const int way = known(held) ? held : *last == kUnknown && known(kept) ? kept : kUnknown;
    if (way == kUnknown || way == *last) return kUnknown;
    return *last = way;
}
static bool isUser(const char *name) { return *name && strcmp(name, "loginwindow") && strcmp(name, "root"); }

static void say(const char *what, int number)
{
    char at[32];
    const time_t now = time(NULL);
    strftime(at, sizeof at, "%F %T", localtime(&now));
    fprintf(stderr, "%s login turn: %s %d\n", at, what, number);
}
static int held(void)
{
    int way = kUnknown;
    size_t size = sizeof way;
    return sysctlbyname("kern.tb321fu_motion", &way, &size, NULL, 0) ? kUnknown : way;
}
static bool somebody(void)
{
    CFStringRef user = SCDynamicStoreCopyConsoleUser(NULL, NULL, NULL);
    char name[256] = "";
    if (user) {
        CFStringGetCString(user, name, sizeof name, kCFStringEncodingUTF8);
        CFRelease(user);
    }
    return isUser(name);
}

// The first "Rotation" in what the window server keeps about the displays.
static int rotationIn(CFTypeRef thing)
{
    int way = kUnknown;
    if (CFGetTypeID(thing) == CFArrayGetTypeID()) {
        for (CFIndex i = 0; way == kUnknown && i < CFArrayGetCount(thing); ++i) way = rotationIn(CFArrayGetValueAtIndex(thing, i));
    } else if (CFGetTypeID(thing) == CFDictionaryGetTypeID()) {
        CFTypeRef number = CFDictionaryGetValue(thing, CFSTR("Rotation"));
        if (number && CFGetTypeID(number) == CFNumberGetTypeID()) {
            CFNumberGetValue(number, kCFNumberIntType, &way);
            return known(way) ? way : kUnknown;
        }
        static const CFStringRef inner[] = {CFSTR("DisplaySets"), CFSTR("Configs"), CFSTR("DisplayConfig")};
        for (int i = 0; way == kUnknown && i < 3; ++i) if ((number = CFDictionaryGetValue(thing, inner[i]))) way = rotationIn(number);
    }
    return way;
}
static int rotationOf(const char *path)
{
    int way = kUnknown;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFReadStreamRef in = url ? CFReadStreamCreateWithFile(NULL, url) : NULL;
    if (in && CFReadStreamOpen(in)) {
        CFPropertyListRef list = CFPropertyListCreateWithStream(NULL, in, 0, kCFPropertyListImmutable, NULL, NULL);
        if (list) {
            way = rotationIn(list);
            CFRelease(list);
        }
        CFReadStreamClose(in);
    }
    if (in) CFRelease(in);
    if (url) CFRelease(url);
    return way;
}
static int lastSession(const char *pattern)
{
    glob_t all = {0};
    const char *newest = NULL;
    time_t when = 0;
    if (!glob(pattern, 0, NULL, &all)) {
        for (size_t i = 0; i < all.gl_pathc; ++i) {
            struct stat s;
            if (!stat(all.gl_pathv[i], &s) && (!newest || s.st_mtime > when)) newest = all.gl_pathv[i], when = s.st_mtime;
        }
    }
    const int way = newest ? rotationOf(newest) : kUnknown;
    globfree(&all);
    return way;
}
#define KEPT "/Users/*/Library/Preferences/ByHost/com.apple.windowserver.displays.*.plist"

// What MonitorPanel's -[MPDisplay setOrientation:] calls as well.
static int turn(int way)
{
    static int (*set)(CGDirectDisplayID, int);
    if (!set) {
        void *library = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
        *(void **)&set = library ? dlsym(library, "SLSSetDisplayRotation") : NULL;
    }
    const CGDirectDisplayID display = CGMainDisplayID();
    return !set ? -1 : !display ? -2 : set(display, way);
}
static void tick(CFRunLoopTimerRef clock, void *info)
{
    (void)clock, (void)info;
    if (CFAbsoluteTimeGetCurrent() < g_notBefore) return;
    const int before = g_last, way = step(held(), g_kept, &g_last);
    if (way == kUnknown) return;
    const int error = turn(way);
    if (!error) {
        g_failed = 0;
        say("turned to", way);
        return;
    }
    g_last = before;
    g_notBefore = CFAbsoluteTimeGetCurrent() + 5;
    if (!g_failed++) say("the window server refused, error", error);
    if (g_failed >= kTries) {
        say("given up after tries", g_failed);
        exit(0);
    }
}
// Somebody else turned the picture back, as the login window may when it is late: a few times it is turned again, no more.
static void changed(CGDirectDisplayID display, CGDisplayChangeSummaryFlags flags, void *info)
{
    (void)display, (void)info;
    if ((flags & kCGDisplayBeginConfigurationFlag) || !g_clock || g_last == kUnknown || (int)CGDisplayRotation(CGMainDisplayID()) == g_last ||
        g_again >= kAgain) return;
    ++g_again;
    g_kept = g_last;
    g_last = kUnknown;
}
static void look(SCDynamicStoreRef store, CFArrayRef keys, void *info)
{
    (void)store, (void)keys, (void)info;
    const bool user = somebody();
    if (user && g_clock) {
        CFRunLoopTimerInvalidate(g_clock);
        CFRelease(g_clock);
        g_clock = NULL;
        say("somebody is logged in, resting", 0);
    }
    g_hadUser |= user;
    if (user || g_clock) return;
    if (g_hadUser) {                                         // logged out: the window server is another one, so begin afresh
        execv(g_argv[0], g_argv);
        exit(0);
    }
    g_kept = lastSession(KEPT);
    say("at the login window, held", held());
    say("the last session's way", g_kept);
    g_clock = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0.4, 0, 0, tick, NULL);
    CFRunLoopTimerSetTolerance(g_clock, 0.1);
    CFRunLoopAddTimer(CFRunLoopGetMain(), g_clock, kCFRunLoopCommonModes);
}

int main(int count, char **argv)
{
    g_argv = argv;
    if (count > 1 && !strcmp(argv[1], "--look")) {
        printf("held %d, last session %d, somebody logged in %d, picture %.0f\n", held(), lastSession(KEPT), somebody(), CGDisplayRotation(CGMainDisplayID()));
        return 0;
    }
    int there = 0;
    size_t size = sizeof there;
    if (sysctlbyname("kern.tb321fu_motion", &there, &size, NULL, 0)) return 0;   // another kernel
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("tb321fu-loginturn"), look, NULL);
    CFStringRef key = SCDynamicStoreKeyCreateConsoleUser(NULL);
    CFArrayRef keys = CFArrayCreate(NULL, (const void **)&key, 1, &kCFTypeArrayCallBacks);
    CFRunLoopSourceRef source = store && SCDynamicStoreSetNotificationKeys(store, keys, NULL) ? SCDynamicStoreCreateRunLoopSource(NULL, store, 0) : NULL;
    if (!source) {
        say("no word from the system about who is logged in, error", SCError());
        return 0;
    }
    CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
    CGDisplayRegisterReconfigurationCallback(changed, NULL);
    look(store, NULL, NULL);
    CFRunLoopRun();
    return 0;
}
