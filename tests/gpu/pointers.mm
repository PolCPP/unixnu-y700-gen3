// SPDX-License-Identifier: MIT
// pointers.mm - pointers kept in variables, copied in structs and handed to functions (patch 0041): the memory afterwards must be the same as on an Apple M3.
//   ./pointers [-v]    exit code 0 if all are right. Each kernel runs with small buffers and with one of more than 128 MB, which the driver translates differently,
// and each program as the compiler optimises it and as written (plain*.mtlb: the same source without optimisation; there the fault was; without these files that half is left out)
#import <Metal/Metal.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
constexpr unsigned kM = 16384, kStart = 8192, kU = 4096, kUStart = 1024; // the sums in ptr/*.inc hold for these sizes
struct Kernels { const char *name, *source; std::map<std::string, uint64_t> right; };
static const std::vector<Kernels> kAll = {
#ifdef MIXED // both kinds of memory through one variable (patch 0047): mixed.inc, "wide" with 16 threads in a group
#include "ptr/mixed.inc"
#else
#include "ptr/pointers.inc"
#endif
};
int main(int c, char **v) { @autoreleasepool { const bool talk = c > 1 && !strcmp(v[1], "-v"); id<MTLDevice> d = MTLCreateSystemDefaultDevice(); if (!d) return 3; printf("%s\n", d.name.UTF8String); id<MTLCommandQueue> q = [d newCommandQueue];
    uint32_t s = 1; const auto next = [&] { s = s * 1664525u + 1013904223u; return s >> 16; }; std::vector<uint32_t> first[4], u(kU), k = {5, 3, 2, 1}; for (auto &m : first) { m.resize(kM * 16); for (auto &w : m) w = next() | 0x3f000000u; } for (auto &w : u) w = next() & 7u;
    const size_t bytes = kM * 64, far = kStart * 64 + (130u << 20); id<MTLBuffer> m[4], huge = [d newBufferWithLength:far options:0], ub = [d newBufferWithBytes:u.data() length:kU * 4 options:0], kb = [d newBufferWithBytes:k.data() length:16 options:0], at = [d newBufferWithLength:16 options:0]; for (auto &b : m) b = [d newBufferWithLength:bytes options:0]; if (!huge) { printf("no memory\n"); return 3; }
    int bad = 0, all = 0; for (const Kernels &f : kAll) for (int plain = 0; plain < 2; plain++) { NSError *e = nil; MTLCompileOptions *o = [MTLCompileOptions new]; o.languageVersion = MTLLanguageVersion3_1; NSData *file = plain ? [NSData dataWithContentsOfFile:[NSString stringWithFormat:@"plain%s.mtlb", f.name]] : nil; if (plain && !file) continue; id<MTLLibrary> l = file ? [d newLibraryWithData:dispatch_data_create(file.bytes, file.length, nil, DISPATCH_DATA_DESTRUCTOR_DEFAULT) error:&e] : [d newLibraryWithSource:@(f.source) options:o error:&e]; if (!l) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; } int wrong[2] = {0, 0}, none = 0, n = 0;
        for (const auto &[name, right] : f.right) { id<MTLComputePipelineState> p = [d newComputePipelineStateWithFunction:[l newFunctionWithName:@(name.c_str())] error:&e]; if (!p) { none++; if (talk) printf("    PIPELINE %s: %.200s\n", name.c_str(), e.localizedDescription.UTF8String); continue; } n++;
            for (int big = 0; big < 2; big++) { id<MTLBuffer> b[4] = {big ? huge : m[0], m[1], m[2], m[3]}; for (int j = 0; j < 4; j++) memcpy(b[j].contents, first[j].data(), bytes); memset(at.contents, 0, 16); memcpy(ub.contents, u.data(), kU * 4);
                const uint64_t g[2] = {b[2].gpuAddress + kStart * 64, b[3].gpuAddress + kStart * 64}; id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> x = [cb computeCommandEncoder]; [x setComputePipelineState:p]; [x setBuffer:b[0] offset:kStart * 64 atIndex:0]; [x setBuffer:b[1] offset:kStart * 64 atIndex:1]; [x setBuffer:ub offset:kUStart * 4 atIndex:2]; [x setBuffer:kb offset:0 atIndex:3]; [x setBytes:g length:16 atIndex:4]; [x setBuffer:at offset:0 atIndex:5]; [x setThreadgroupMemoryLength:16384 atIndex:0];
                [x useResource:b[2] usage:MTLResourceUsageRead | MTLResourceUsageWrite]; [x useResource:b[3] usage:MTLResourceUsageRead | MTLResourceUsageWrite]; const int threads = strstr(f.name, "wide") ? 16 : 1; [x dispatchThreads:MTLSizeMake(threads, 1, 1) threadsPerThreadgroup:MTLSizeMake(threads, 1, 1)]; [x endEncoding]; [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s %s: %s\n", f.name, name.c_str(), cb.error.localizedDescription.UTF8String); return 1; }
                uint64_t h = 1469598103934665603ull; const auto add = [&](const void *t, size_t words) { for (size_t i = 0; i < words; i++) h = (h ^ ((const uint32_t *)t)[i]) * 1099511628211ull; }; for (auto &y : b) add(y.contents, bytes / 4); add(at.contents, 4); all++; if (h != right) { wrong[big]++; if (talk) printf("    %s %s%s: %016llx, right %016llx\n", f.name, name.c_str(), big ? ", big buffer" : "", (unsigned long long)h, (unsigned long long)right); } } }
        const bool ok = !wrong[0] && !wrong[1] && none * (strncmp(f.name, "mix", 3) ? 8 : n + 1) <= n; bad += !ok; printf("%-4s %-12s %s %d kernels, wrong %d with small buffers, %d with a big one, refused %d\n", f.name, plain ? "as written" : "optimised", ok ? " ok  " : "WRONG", n, wrong[0], wrong[1], none); fflush(stdout); }
    printf("RESULT %s: %d runs\n", bad ? "WRONG" : "ok", all); return bad ? 1 : 0; } }
