// mode.c - lists the display's modes, or "mode W H PIXELW" sets one for good
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <stdlib.h>
int main(int n, char **v)
{
    CGDirectDisplayID d = CGMainDisplayID();
    const void *k[] = {kCGDisplayShowDuplicateLowResolutionModes}, *t[] = {kCFBooleanTrue};
    CFDictionaryRef o = CFDictionaryCreate(0, k, t, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFArrayRef a = CGDisplayCopyAllDisplayModes(d, o); CGDisplayModeRef now = CGDisplayCopyDisplayMode(d);
    if (!a || !now) { puts("no display"); return 1; }
    printf("now %zu x %zu, pixels %zu x %zu, %.0f Hz\n", CGDisplayModeGetWidth(now), CGDisplayModeGetHeight(now), CGDisplayModeGetPixelWidth(now), CGDisplayModeGetPixelHeight(now), CGDisplayModeGetRefreshRate(now));
    for (CFIndex i = 0; i < CFArrayGetCount(a); ++i) {
        CGDisplayModeRef m = (CGDisplayModeRef)CFArrayGetValueAtIndex(a, i);
        size_t w = CGDisplayModeGetWidth(m), h = CGDisplayModeGetHeight(m), p = CGDisplayModeGetPixelWidth(m);
        if (n < 4) printf("  %zu x %zu pixels %zu x %zu flags %x gui %d\n", w, h, p, CGDisplayModeGetPixelHeight(m), CGDisplayModeGetIOFlags(m), CGDisplayModeIsUsableForDesktopGUI(m));
        else if (w == atoi(v[1]) && h == atoi(v[2]) && p == atoi(v[3])) {
            CGDisplayConfigRef c; CGError e = CGBeginDisplayConfiguration(&c);
            if (!e) e = CGConfigureDisplayWithDisplayMode(c, d, m, 0);
            if (!e) e = CGCompleteDisplayConfiguration(c, kCGConfigurePermanently);
            printf("set: %d\n", e); return e;
        }
    }
    return 0;
}
