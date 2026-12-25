// surfclear.m - window drawing buffers (write-combined IOSurfaces) made until they fill GIB, one block of each page cleared with the instruction memset uses.
// A page the kernel maps as device memory faults there. cc -fobjc-arc -framework IOSurface -framework Foundation surfclear.m ; ./surfclear GIB
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#include <setjmp.h>
#include <signal.h>
#include <time.h>
static sigjmp_buf back; static void hit(int s) { (void)s; siglongjmp(back, 1); }
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
int main(int c, char **v) { @autoreleasepool {
    const size_t mb = 8, n = (size_t)((c > 1 ? atof(v[1]) : 4) * 1024 / mb), size = mb << 20; signal(SIGBUS, hit); signal(SIGSEGV, hit);
    NSMutableArray *all = [NSMutableArray new]; size_t bad = 0, wrong = 0, made = 0; double slow = 0, t0 = now();
    for (size_t i = 0; i < n; ++i) {
        IOSurfaceRef s = IOSurfaceCreate((__bridge CFDictionaryRef)@{(id)kIOSurfaceWidth: @1024, (id)kIOSurfaceHeight: @(size / 4096), (id)kIOSurfaceBytesPerElement: @4,
            (id)kIOSurfaceBytesPerRow: @4096, (id)kIOSurfaceAllocSize: @(size), (id)kIOSurfacePixelFormat: @((unsigned)'BGRA'), (id)kIOSurfaceCacheMode: @(kIOSurfaceMapWriteCombineCache)});
        if (!s) break; ++made; [all addObject:CFBridgingRelease(s)]; IOSurfaceLock(s, 0, NULL); uint8_t *p = IOSurfaceGetBaseAddress(s);
        for (size_t o = 0; o < size; o += 4096) { const double a = now(); if (sigsetjmp(back, 1)) { ++bad; continue; } __asm__ volatile("dc zva, %0" :: "r"(p + o) : "memory"); const double b = now() - a; if (b > slow) slow = b;
            *(volatile uint64_t *)(p + o + 2048) = i ^ o; if (*(volatile uint64_t *)(p + o + 2048) != (i ^ o)) ++wrong; }
        IOSurfaceUnlock(s, 0, NULL); }
    printf("%s: %zu buffers of %zu MB, pages that fault %zu of %zu, wrong %zu, %.1f s\n", bad || wrong ? "BAD" : "ALL RIGHT", made, mb, bad, made * (size / 4096), wrong, now() - t0); return bad || wrong; } }
