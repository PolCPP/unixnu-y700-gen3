// SPDX-License-Identifier: BSD-2-Clause-Patent
// login-turn.c on a computer, with a made-up sensor, user and display: nothing on this computer turns.
#include <CoreGraphics/CoreGraphics.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <dlfcn.h>
#include <glob.h>
#include <sys/sysctl.h>
#include <unistd.h>
static int f_held = -1, f_picture, f_calls, f_error, f_begun, f_ticks;
static const char *f_user = "";
static int fakeSysctl(const char *name, void *value, size_t *size, void *n, size_t s)
{
    (void)name, (void)size, (void)n, (void)s;
    ++f_ticks;
    *(int *)value = f_held;
    return 0;
}
static CFStringRef fakeUser(SCDynamicStoreRef s, uid_t *u, gid_t *g) { (void)s, (void)u, (void)g; return *f_user ? CFStringCreateWithCString(NULL, f_user, kCFStringEncodingUTF8) : NULL; }
static int fakeSet(CGDirectDisplayID d, int way) { (void)d; ++f_calls; if (!f_error) f_picture = way; return f_error; }
static void *fakeSym(void *l, const char *n) { (void)l, (void)n; return (void *)fakeSet; }
static double fakePicture(CGDirectDisplayID d) { (void)d; return f_picture; }
static int fakeExec(const char *p, char **a) { (void)p, (void)a; ++f_begun; return -1; }
static void fakeExit(int code);
#define sysctlbyname fakeSysctl
#define SCDynamicStoreCopyConsoleUser fakeUser
#define dlsym fakeSym
#define CGDisplayRotation fakePicture
#define execv fakeExec
#define exit fakeExit
#define main tool
#include "login-turn.c"
#undef main
#undef exit
static int f_ended;
static void fakeExit(int code) { (void)code; ++f_ended; CFRunLoopStop(CFRunLoopGetMain()); }
#define MUST(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static void run(double s) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, s, false); }

int main(int count, char **argv)
{
    int last = kUnknown;
    MUST(count == 2);
    MUST(step(kUnknown, kUnknown, &last) == kUnknown && last == kUnknown);
    MUST(step(270, 90, &last) == 270 && step(270, 90, &last) == kUnknown && step(kUnknown, 90, &last) == kUnknown && step(45, 90, &last) == kUnknown);
    MUST(step(0, 90, &last) == 0 && step(180, 90, &last) == 180 && last == 180);
    last = kUnknown;                                         // flat at the start, then taken up
    MUST(step(kUnknown, 270, &last) == 270 && step(kUnknown, 270, &last) == kUnknown && step(270, 270, &last) == kUnknown && step(0, 270, &last) == 0);
    MUST(isUser("anna") && !isUser("") && !isUser("loginwindow") && !isUser("root"));
    char path[1024];                                         // the files are made by build.sh
    snprintf(path, sizeof path, "%s/turned.plist", argv[1]); MUST(rotationOf(path) == 270);
    snprintf(path, sizeof path, "%s/odd.plist", argv[1]); MUST(rotationOf(path) == kUnknown);
    snprintf(path, sizeof path, "%s/broken.plist", argv[1]); MUST(rotationOf(path) == kUnknown);
    snprintf(path, sizeof path, "%s/none*.plist", argv[1]); MUST(lastSession(path) == kUnknown);
    snprintf(path, sizeof path, "%s/t*.plist", argv[1]); MUST(lastSession(path) == 270);
    freopen("/dev/null", "w", stderr);
    g_argv = argv;
    f_user = "loginwindow"; f_held = 270;
    look(NULL, NULL, NULL); run(0.6); MUST(f_picture == 270 && f_calls == 1);
    run(1.0); MUST(f_calls == 1);                            // nothing moves: nothing is asked of the window server
    f_held = -1; run(0.6); MUST(f_calls == 1);               // laid flat
    f_held = 0; run(0.6); MUST(f_picture == 0 && f_calls == 2);
    for (int n = 0; n < 6; ++n) f_picture = 90, changed(0, 0, NULL), run(0.6);
    MUST(f_calls == 2 + kAgain && f_picture == 90);          // turned back by somebody: three times and no more
    f_held = 180; run(0.6); MUST(f_picture == 180);
    f_user = "anna"; look(NULL, NULL, NULL); f_held = 0;
    const int calls = f_calls, ticks = f_ticks;
    look(NULL, NULL, NULL); run(1.2); MUST(f_calls == calls && f_ticks == ticks && !g_clock && !f_ended);   // at rest: not even the sensor is read
    f_user = ""; look(NULL, NULL, NULL); MUST(f_begun == 1 && f_ended == 1);
    g_hadUser = 0; g_last = kUnknown; f_ended = 0; f_error = 1000; const int before = f_calls;
    if (!g_clock) look(NULL, NULL, NULL);
    for (int n = 0; n < 20 && !f_ended; ++n) run(0.5), g_notBefore = 0;
    MUST(f_ended == 1 && f_calls - before == kTries);
    puts("login turn: ok");
    return 0;
}
