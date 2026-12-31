// SPDX-License-Identifier: MIT
// apps - who gets ray tracing (RayApps.h of the driver itself): the variable, the system's programs, the user's list, helpers. No GPU, and it reads and changes no preferences.
#include <climits>
#include "RayApps.h"
#include <cstdio>
int main() { @autoreleasepool { int n = 0, bad = 0; const char *names[] = {"no", "yes", "asks the list"};
    const char *A = "/Applications/A.app/Contents/MacOS/A";
    const struct { const char *variable; unsigned user; const char *path; NMRayAnswer want; } first[] = {
        {nullptr, 501, A, NMRayAskList}, {"1", 501, A, NMRayYes}, {"0", 501, A, NMRayNo}, {"", 501, A, NMRayNo}, {"yes", 501, A, NMRayNo}, {"11", 501, A, NMRayNo},
        {"1", 501, "/usr/bin/x", NMRayYes}, {"1", 501, "/Users/u/tool", NMRayYes},
        {nullptr, 0, A, NMRayNo}, {nullptr, 88, A, NMRayNo}, {nullptr, 92, A, NMRayNo}, {nullptr, 499, A, NMRayNo}, {nullptr, 500, A, NMRayAskList},
        {nullptr, 88, "/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/Resources/WindowServer", NMRayNo},
        {nullptr, 501, "/System/Library/CoreServices/Finder.app/Contents/MacOS/Finder", NMRayNo}, {nullptr, 501, "/System/Library/CoreServices/loginwindow.app/Contents/MacOS/loginwindow", NMRayNo},
        {nullptr, 501, "/System/Applications/Chess.app/Contents/MacOS/Chess", NMRayNo}, {nullptr, 501, "/System/Cryptexes/App/System/Applications/Safari.app/Contents/MacOS/Safari", NMRayNo},
        {nullptr, 501, "/private/preboot/Cryptexes/OS/System/Library/Frameworks/WebKit.framework/Versions/A/XPCServices/com.apple.WebKit.GPU.xpc/Contents/MacOS/com.apple.WebKit.GPU", NMRayNo},
        {nullptr, 501, "/Applications/Browser.app/Contents/Frameworks/WebKit.framework/XPCServices/com.apple.WebKit.GPU.xpc/Contents/MacOS/com.apple.WebKit.GPU", NMRayNo},
        {nullptr, 501, "/usr/libexec/x", NMRayNo}, {nullptr, 501, "/bin/zsh", NMRayNo}, {nullptr, 501, "/sbin/x", NMRayNo}, {nullptr, 501, "/Library/Apple/A.app/Contents/MacOS/A", NMRayNo},
        {nullptr, 501, "/Users/u/tool", NMRayNo}, {nullptr, 501, "", NMRayNo}, {nullptr, 501, "/usr/local/bin/x", NMRayNo},
        {nullptr, 501, "/System/Volumes/Data/Applications/A.app/Contents/MacOS/A", NMRayAskList}, {nullptr, 501, "/System/Volumes/Data/usr/x.app/A", NMRayNo},
        {nullptr, 501, "/Users/u/Games/My Game.app/Contents/MacOS/G", NMRayAskList}, {nullptr, 501, "/private/var/folders/x/T/AppTranslocation/1/d/A.app/Contents/MacOS/A", NMRayAskList},
        {nullptr, 501, "/Applications/A.app/Contents/Frameworks/B.app/Contents/MacOS/B", NMRayAskList}, {nullptr, 501, "/Applications/A.app/Contents/XPCServices/S.xpc/Contents/MacOS/S", NMRayAskList}};
    for (auto &x : first) { const NMRayAnswer got = nm_ray_without_list(x.variable, x.user, x.path); ++n; bad += got != x.want; printf("%s %-9s user %3u %-60.60s %s\n", got == x.want ? "ok " : "BAD", x.variable ?: "(not set)", x.user, x.path, names[got]); }
    const struct { std::string_view path, want; } outer[] = {{A, "/Applications/A.app"}, {"/Applications/A.app/Contents/Frameworks/B.app/Contents/MacOS/B", "/Applications/A.app"}, {"/a/b.apple/c", ""}, {"/a/b.app", ""}};
    for (auto &x : outer) { ++n; const bool good = nm_ray_outer_app(x.path) == x.want; bad += !good; printf("%s app of %s\n", good ? "ok " : "BAD", x.path.data()); }
    NSArray *l = @[@"org.a.One", @"com.b.two"];
    const struct { const char *what; id list; NSString *own, *outer; bool helper, want; } second[] = {
        {"on the list", l, @"org.a.One", nil, false, true}, {"in other letters", l, @"ORG.a.one", nil, false, true}, {"not on it", l, @"org.a.Three", nil, false, false}, {"a longer name", l, @"org.a.OneMore", nil, false, false},
        {"named like a helper, but an app", l, @"org.a.One.beta", nil, false, false}, {"no name", l, nil, nil, false, false}, {"helper of a listed app", l, @"x.y", @"org.a.One", true, true}, {"helper of another", l, @"org.a.One.helper", @"org.z", true, false},
        {"helper that cannot read its app", l, @"org.a.One.helper.gpu", nil, true, true}, {"the same of another app", l, @"org.a.Oned.helper", nil, true, false}, {"empty list", @[], @"org.a.One", nil, false, false}, {"no list", nil, @"org.a.One", nil, false, false},
        {"one word instead of a list", @"org.a.One", @"org.a.One", nil, false, true}, {"a number", @5, @"org.a.One", nil, false, false}, {"numbers in it", @[@5, @"", @"org.a.One"], @"org.a.One", nil, false, true}, {"an empty entry", @[@""], @"org.a.One", nil, true, false}, {"a dictionary", @{@"org.a.One": @1}, @"org.a.One", nil, false, false}};
    for (auto &x : second) { ++n; const bool got = nm_ray_listed(x.list, x.own, x.outer, x.helper); bad += got != x.want; printf("%s %s: %s\n", got == x.want ? "ok " : "BAD", x.what, got ? "yes" : "no"); }
    printf("RESULT: %d questions, %d wrong\n", n, bad); return bad != 0; } }
