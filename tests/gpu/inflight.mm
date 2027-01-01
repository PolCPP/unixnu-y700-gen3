// SPDX-License-Identifier: MIT
// inflight.mm - more jobs at once than can be on their way to the GPU: a Mac waits, and nothing is lost. Every answer is calculated on the processor. No window.
//   ./inflight      SLOWS slow jobs (4 of 250 ms), then many small ones that each continue the numbers of the one before: many command buffers, one command
//                   buffer in many parts (an event after each), and four threads with a queue each. Exit code 0 if all is right.
//   ./inflight few  beside another one: a small job every 16 ms for FEW (12) seconds, as the window server has them: none may be lost; how long the longest waited.
#import <Metal/Metal.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
using U = uint32_t;
static const char *kSource = R"(
#include <metal_stdlib>
using namespace metal;
kernel void work(device uint *o [[buffer(0)]], constant uint2 &a [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint x = o[i]; for (uint k = 0; k < a.y; k++) x = (x ^ (x >> 7)) * 1664525u + a.x; o[i] = x; }
)";
static U slows = 4; static id<MTLDevice> dev; static id<MTLComputePipelineState> pipe_; static int runs, bad; static bool dry;
static U turn(U x, U add, U n) { for (U k = 0; k < n; k++) x = (x ^ (x >> 7)) * 1664525u + add; return x; }
static void put(id<MTLCommandBuffer> cb, id<MTLBuffer> b, U add, U n) { id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder]; [e setComputePipelineState:pipe_]; [e setBuffer:b offset:0 atIndex:0]; U a[2] = {add, n}; [e setBytes:a length:8 atIndex:1]; [e dispatchThreads:MTLSizeMake(64, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; }
struct Said { long errors = 0; std::string first; long wrong = 0, queued = -1; };
static void look(Said &s, NSArray<id<MTLCommandBuffer>> *all, id<MTLBuffer> b, U jobs) {
    for (id<MTLCommandBuffer> cb in all) { [cb waitUntilCompleted]; if (cb.error) { if (!s.errors++) s.first = cb.error.localizedDescription.UTF8String ?: "?"; } }
    for (U i = 0; i < 64 && !dry; i++) { U x = i; for (U k = 1; k <= jobs; k++) x = turn(x, 2 * k + 1, 3); s.wrong += x != ((U *)b.contents)[i]; }
}
static id<MTLBuffer> numbers() { id<MTLBuffer> b = [dev newBufferWithLength:256 options:0]; for (U i = 0; i < 64; i++) ((U *)b.contents)[i] = i; return b; }
static Said many(U slow, U jobs) { Said s; @autoreleasepool { id<MTLCommandQueue> q = [dev newCommandQueueWithMaxCommandBufferCount:jobs + slows + 8]; id<MTLBuffer> b = numbers(), other = numbers(); NSMutableArray *all = [NSMutableArray array];
    for (U k = 0; k < slows; k++) { id<MTLCommandBuffer> cb = [q commandBuffer]; put(cb, other, 7, slow); [cb commit]; [all addObject:cb]; } id<MTLCommandBuffer> last = all.lastObject;
    for (U k = 1; k <= jobs; k++) { id<MTLCommandBuffer> cb = [q commandBuffer]; put(cb, b, 2 * k + 1, 3); [cb commit]; [all addObject:cb]; if (jobs > 180 && last.status < MTLCommandBufferStatusCompleted) s.queued = k; } look(s, all, b, jobs); } return s; }
static Said parts(U slow, U jobs) { Said s; @autoreleasepool { id<MTLCommandQueue> q = [dev newCommandQueue]; id<MTLBuffer> b = numbers(), other = numbers(); id<MTLSharedEvent> ev = [dev newSharedEvent]; id<MTLCommandBuffer> cb = [q commandBuffer]; U at = 0;
    for (U k = 0; k < slows; k++) { put(cb, other, 7, slow); [cb encodeSignalEvent:ev value:++at]; } for (U k = 1; k <= jobs; k++) { put(cb, b, 2 * k + 1, 3); [cb encodeSignalEvent:ev value:++at]; } [cb commit]; look(s, @[cb], b, jobs); } return s; }
static int few() { using C = std::chrono::steady_clock; auto ms = [](C::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }; const double seconds = atof(getenv("FEW") ?: "12"); Said s; double commit = 0, done = 0; U n = 0; @autoreleasepool { id<MTLCommandQueue> q = [dev newCommandQueue]; id<MTLBuffer> b = numbers();
    for (auto start = C::now(); ms(C::now() - start) < seconds * 1e3; usleep(16000)) @autoreleasepool { n++; auto t = C::now(); id<MTLCommandBuffer> cb = [q commandBuffer]; put(cb, b, 2 * n + 1, 3); [cb commit]; commit = std::max(commit, ms(C::now() - t)); [cb waitUntilCompleted]; done = std::max(done, ms(C::now() - t)); if (cb.error && !s.errors++) s.first = cb.error.localizedDescription.UTF8String ?: "?"; }
    look(s, @[], b, n); } printf("a small job now and then: %u jobs, %ld with an error, %ld of 64 numbers wrong; the longest commit %.1f ms, the longest until done %.1f ms%s%s\nRESULT %s\n", n, s.errors, s.wrong, commit, done, s.errors ? ", first: " : "", s.first.c_str(), s.errors || s.wrong ? "WRONG" : "ok"); return s.errors || s.wrong; }
static void say(const char *name, const Said &s) { runs++; const bool ok = !s.errors && !s.wrong; bad += !ok; printf("%-46s %s %ld command buffers with an error, %ld of 64 numbers wrong%s%s\n", name, ok ? "ok   " : "WRONG", s.errors, s.wrong, s.errors ? ", first: " : "", s.first.c_str()); if (s.queued >= 0) printf("    %ld were handed over before the slow ones had ended%s\n", s.queued, s.queued < 180 ? " (under 180 the GPU's ring is not full: says nothing)" : ""); }
int main(int c, char **v) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); alarm(55); dry = getenv("DRY") != nullptr; if (const char *n = getenv("SLOWS")) slows = U(atoi(n)); double load[3] = {}; getloadavg(load, 3); printf("load %.1f\n", load[0]); dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT WRONG no device"); return 1; } printf("device %s\n", dev.name.UTF8String); NSError *e = nil;
    const char *file = getenv("LIB"); id<MTLLibrary> lib = file ? [dev newLibraryWithURL:[NSURL fileURLWithPath:@(file)] error:&e] : [dev newLibraryWithSource:@(kSource) options:nil error:&e]; pipe_ = lib ? [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"work"] error:&e] : nil; if (!pipe_) { printf("RESULT WRONG pipeline %s\n", e.localizedDescription.UTF8String); return 1; }
    if (c > 1 && !strcmp(v[1], "few")) return few();
    U slow = 1000; if (!dry) { id<MTLCommandQueue> q = [dev newCommandQueue]; for (U n = 20000; n < 1u << 29; n *= 3) { id<MTLCommandBuffer> cb = [q commandBuffer]; put(cb, numbers(), 7, n); [cb commit]; [cb waitUntilCompleted]; const double t = cb.GPUEndTime - cb.GPUStartTime; if (t > .01) { slow = U(n / t * .25); printf("%u slow jobs of about 250 ms: %u turns each\n", slows, slow); break; } } }
    say("100 command buffers, fits", many(slow, 100)); say("700 command buffers", many(slow, 700)); say("one command buffer of 100 parts, fits", parts(slow, 100)); say("one command buffer of 600 parts", parts(slow, 600));
    Said t[4]; std::vector<std::thread> th; for (int i = 0; i < 4; i++) th.emplace_back([&t, i, slow] { t[i] = i & 1 ? parts(slow / 4, 300) : many(slow / 4, 300); }); for (auto &x : th) x.join(); for (int i = 0; i < 4; i++) say(("four threads at once, number " + std::to_string(i)).c_str(), t[i]);
    printf("RESULT %s %d of %d\n", bad ? "WRONG" : "ok", runs - bad, runs); return bad != 0; } }
