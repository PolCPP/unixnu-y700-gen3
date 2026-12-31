// ways.h - which way the rays of a test really went. Our driver answers nmRayWays; Apple's does not know it. Every line that a test prints and
// that begins with "ok ", "BAD" or "RESULT" is told so at its end: [chip], [software], or [chip+software] when some rays of the same job had
// structures without nodes for the instruction. The last line counts them. Included before everything else, it takes the place of printf.
#pragma once
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
@protocol NMRayWays - (NSUInteger)nmRayWays; - (void)nmSetRayNodes:(NSInteger)nodes; - (double)nmRayLongestJob; @end
static long waysCount[3]; // by the chip alone, in part, in software
static NSUInteger ways_bits() { static id<MTLDevice> d = MTLCreateSystemDefaultDevice(); return [(id)d respondsToSelector:@selector(nmRayWays)] ? [(id<NMRayWays>)d nmRayWays] : 64u; }
static double ways_longest() { static id<MTLDevice> d = MTLCreateSystemDefaultDevice(); return [(id)d respondsToSelector:@selector(nmRayLongestJob)] ? [(id<NMRayWays>)d nmRayLongestJob] : 0; } // ms, of one GPU job
static const char *ways_name(NSUInteger b) { return b & 64u ? "the Mac's" : !b ? "no rays" : b == 1u ? "chip" : b & 1u ? "chip+software" : "software"; }
static const char *ways_take() { const NSUInteger b = ways_bits(); if (b && !(b & 64u)) ++waysCount[b == 1u ? 0 : b & 1u ? 1 : 2]; return ways_name(b); }
__attribute__((format(printf, 1, 2))) static int ways_printf(const char *f, ...) {
    va_list a, b; va_start(a, f); va_copy(b, a); std::string s(vsnprintf(nullptr, 0, f, a), ' '); va_end(a); vsnprintf(s.data(), s.size() + 1, f, b); va_end(b);
    const size_t at_ = s.find("RESULT"); const bool end = at_ != std::string::npos && (!at_ || s[at_ - 1] == 10), line = !s.compare(0, 3, "ok ") || !s.compare(0, 3, "BAD") || s.find(": ok ") != std::string::npos || s.find(": BAD") != std::string::npos || s.find(" ok     ") != std::string::npos;
    if (end || line) { const size_t n = s.find_last_not_of('\n') + 1; std::string more; if (line && !end) more = std::string(" [") + ways_take() + "]";
        else { const char *e = getenv("NATIVE_METAL_RAY_HARDWARE"); more = " [NATIVE_METAL_RAY_HARDWARE=" + std::string(e ? e : "(not set)") + ": lines by the chip " + std::to_string(waysCount[0]) + ", in part " + std::to_string(waysCount[1]) + ", in software " + std::to_string(waysCount[2]) + "]"; }
        if (s.find('\n') != std::string::npos || end) s.insert(n, more); else s += more; }
    return (int)fwrite(s.data(), 1, s.size(), stdout);
}
#define printf ways_printf
