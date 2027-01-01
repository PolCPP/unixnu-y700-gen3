// SPDX-License-Identifier: MIT
// hang.mm - does a program learn that the GPU was restarted because of its own job? No window.
// ./hang MS            a job of about MS milliseconds between good ones, as a kernel, as a fragment function and last in a command buffer with more jobs.
//                      From 2000 on it has to end with MTLCommandBufferErrorTimeout and everything around it has to be right; below 200 nothing may fail.
// ./hang check SEC     good jobs for SEC seconds, each one checked: the other program, whose jobs must not suffer
#import <Metal/Metal.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>
using U = uint32_t; static id<MTLDevice> dev; static id<MTLCommandQueue> q; static id<MTLLibrary> lib; static int runs, bad; static bool dry;
static const char *kSource = R"(
#include <metal_stdlib>
using namespace metal;
static uint turn(uint x, uint n) { for (uint i = 0; i < n; i++) x = (x ^ (x >> 7)) * 1664525u + 1013904223u; return x; }
kernel void work(device uint *o [[buffer(0)]], constant uint &n [[buffer(1)]], uint i [[thread_position_in_grid]]) { o[i] = turn(i, n); }
struct V { float4 p [[position]]; };
vertex V all(uint i [[vertex_id]]) { return {float4(i & 1 ? 3 : -1, i & 2 ? 3 : -1, 0.5, 1)}; }
fragment uint slow(V v [[stage_in]], constant uint &n [[buffer(0)]]) { return turn(uint(v.p.x) + 64 * uint(v.p.y), n); }
)";
static U turn(U x, U n) { for (U i = 0; i < n; i++) x = (x ^ (x >> 7)) * 1664525u + 1013904223u; return x; }
static id<MTLComputePipelineState> kernel; static id<MTLRenderPipelineState> drawn;
static void say(const char *what, bool ok, const std::string &why) { runs++; bad += !ok; printf("%-34s %s %s\n", what, ok ? "ok   " : "WRONG", why.c_str()); }
static id<MTLBuffer> job(id<MTLCommandBuffer> cb, U threads, U n) { id<MTLBuffer> b = [dev newBufferWithLength:threads * 4 options:0]; memset(b.contents, 0xee, b.length); id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder]; [e setComputePipelineState:kernel]; [e setBuffer:b offset:0 atIndex:0]; [e setBytes:&n length:4 atIndex:1]; [e dispatchThreads:MTLSizeMake(threads, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; return b; }
static id<MTLBuffer> picture(id<MTLCommandBuffer> cb, U n) { MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR32Uint width:64 height:64 mipmapped:NO]; d.usage = MTLTextureUsageRenderTarget; d.storageMode = MTLStorageModePrivate; id<MTLTexture> t = [dev newTextureWithDescriptor:d];
    MTLRenderPassDescriptor *r = [MTLRenderPassDescriptor new]; r.colorAttachments[0].texture = t; r.colorAttachments[0].loadAction = MTLLoadActionClear; r.colorAttachments[0].storeAction = MTLStoreActionStore; id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:r]; [e setRenderPipelineState:drawn]; [e setFragmentBytes:&n length:4 atIndex:0]; [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; [e endEncoding];
    id<MTLBuffer> b = [dev newBufferWithLength:64 * 64 * 4 options:0]; id<MTLBlitCommandEncoder> z = [cb blitCommandEncoder]; [z copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(64, 64, 1) toBuffer:b destinationOffset:0 destinationBytesPerRow:256 destinationBytesPerImage:16384]; [z endEncoding]; return b; }
static long wrong(id<MTLBuffer> b, U n) { long w = 0; if (!dry) for (U i = 0; i < b.length / 4; i++) w += ((U *)b.contents)[i] != turn(i, n); return w; }
static std::string told(id<MTLCommandBuffer> cb) { char s[300]; snprintf(s, sizeof s, "status %d, %s %ld: %s", (int)cb.status, cb.error ? cb.error.domain.UTF8String : "no error", (long)cb.error.code, cb.error ? cb.error.localizedDescription.UTF8String : ""); return s; }
static void step(const char *name, int how, U n, bool hangs) { @autoreleasepool { const U small = 50; id<MTLSharedEvent> ev = [dev newSharedEvent]; std::vector<id<MTLCommandBuffer>> cbs; std::vector<id<MTLBuffer>> good; __block int handlers = 0; id<MTLBuffer> slow = nil;
    for (int k = 0; k < 5; k++) { id<MTLCommandBuffer> cb = [q commandBuffer]; cbs.push_back(cb); [cb addCompletedHandler:^(id<MTLCommandBuffer>) { __sync_fetch_and_add(&handlers, 1); }]; if (k != 2) { good.push_back(job(cb, 4096, small)); } else { if (how == 2) job(cb, 4096, small); slow = how == 1 ? picture(cb, n) : job(cb, 64, n); if (how == 2) job(cb, 4096, small); [cb encodeSignalEvent:ev value:7]; } [cb commit]; }
    for (auto cb : cbs) [cb waitUntilCompleted]; for (int i = 0; i < 100 && handlers < 5; i++) usleep(10000); const std::string n0 = name; bool fine = true; for (int k = 0; k < 5; k++) if (k != 2) fine &= cbs[k].status == MTLCommandBufferStatusCompleted && !cbs[k].error; long w = 0; for (auto b : good) w += wrong(b, small);
    say((n0 + ", the jobs around it").c_str(), fine && !w, fine ? std::to_string(w) + " of 16384 wrong" : told(cbs[3])); id<MTLCommandBuffer> cb = cbs[2]; const bool err = cb.status == MTLCommandBufferStatusError && cb.error && [cb.error.domain isEqualToString:MTLCommandBufferErrorDomain] && cb.error.code == MTLCommandBufferErrorTimeout, clean = cb.status == MTLCommandBufferStatusCompleted && !cb.error && !wrong(slow, n);
    say((n0 + ", the long job").c_str(), hangs ? err : clean, told(cb) + (hangs || clean ? "" : ", or its numbers are wrong")); printf("    it ran %.0f ms\n", (cb.GPUEndTime - cb.GPUStartTime) * 1e3); say((n0 + ", handlers and event").c_str(), handlers == 5 && ev.signaledValue == 7, std::to_string(handlers) + " of 5 handlers, event " + std::to_string(ev.signaledValue)); } }
int main(int c, char **v) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); dry = getenv("DRY") != nullptr; const bool check = c > 2 && !strcmp(v[1], "check"); const int ms = check || c < 2 ? 30 : atoi(v[1]), sec = check ? atoi(v[2]) : 0; alarm(sec + 55); dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT WRONG no device"); return 1; } printf("device %s\n", dev.name.UTF8String); q = [dev newCommandQueue]; NSError *e = nil;
    const char *file = getenv("LIB"); lib = file ? [dev newLibraryWithURL:[NSURL fileURLWithPath:@(file)] error:&e] : [dev newLibraryWithSource:@(kSource) options:nil error:&e]; kernel = lib ? [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"work"] error:&e] : nil; MTLRenderPipelineDescriptor *p = [MTLRenderPipelineDescriptor new]; p.vertexFunction = [lib newFunctionWithName:@"all"]; p.fragmentFunction = [lib newFunctionWithName:@"slow"]; p.colorAttachments[0].pixelFormat = MTLPixelFormatR32Uint; drawn = lib ? [dev newRenderPipelineStateWithDescriptor:p error:&e] : nil; if (!kernel || !drawn) { printf("RESULT WRONG pipeline %s\n", e.localizedDescription.UTF8String); return 1; }
    if (check) { const double end = CFAbsoluteTimeGetCurrent() + sec; long jobs = 0, w = 0, lost = 0; double longest = 0; while (CFAbsoluteTimeGetCurrent() < end) @autoreleasepool { id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLBuffer> b = job(cb, 4096, 50); const double a = CFAbsoluteTimeGetCurrent(); [cb commit]; [cb waitUntilCompleted]; longest = fmax(longest, CFAbsoluteTimeGetCurrent() - a); jobs++; lost += cb.error != nil; w += wrong(b, 50) != 0; usleep(5000); } printf("%ld jobs of another program: %ld with an error, %ld with wrong numbers, longest wait %.0f ms\nRESULT %s\n", jobs, lost, w, longest * 1e3, lost || w || !jobs ? "WRONG" : "ok"); return lost || w || !jobs; }
    U per = 1000; if (!dry) for (U n = 20000;; n *= 3) { id<MTLCommandBuffer> cb = [q commandBuffer]; job(cb, 64, n); [cb commit]; [cb waitUntilCompleted]; const double t = (cb.GPUEndTime - cb.GPUStartTime) * 1e3; if (t > 10) { per = n / t; printf("%u turns take %.1f ms\n", n, t); break; } if (n > 1u << 29) break; } // how long a turn takes here
    const U n = per * ms; const bool hangs = dry ? getenv("MOCKHANG") != nullptr : ms >= 2000; const char *only = getenv("HOW"); // 0 1 2
    if (!only || *only == '0') step("kernel", 0, n, hangs); if (!only || *only == '1') step("fragment", 1, n, hangs); if (!only || *only == '2') step("one of three jobs", 2, n, hangs); printf("RESULT %s %d of %d\n", bad ? "WRONG" : "ok", runs - bad, runs); return bad; } }
