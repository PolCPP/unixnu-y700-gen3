// bright.c - the brightness slider from the shell. bright = say where it is, bright 0..1 = move it, bright auto|manual = automatic brightness.
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) { void *h = dlopen("/System/Library/PrivateFrameworks/DisplayServices.framework/DisplayServices", RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
    int (*get)(CGDirectDisplayID, float *) = dlsym(h, "DisplayServicesGetBrightness"), (*set)(CGDirectDisplayID, float) = dlsym(h, "DisplayServicesSetBrightness");
    int (*en)(CGDirectDisplayID, bool) = dlsym(h, "DisplayServicesEnableAmbientLightCompensation"), (*on)(CGDirectDisplayID, bool *) = dlsym(h, "DisplayServicesAmbientLightCompensationEnabled");
    float b = -1; bool a = false; const CGDirectDisplayID d = CGMainDisplayID(); if (c > 1 && (v[1][0] == 97 || v[1][0] == 109)) printf("switch %d\n", en(d, v[1][0] == 97)); else if (c > 1) printf("set %d\n", set(d, atof(v[1]))); const int r = get(d, &b); if (on) on(d, &a); printf("%.4f %s\n", b, a ? "auto" : "manual"); return r; }
