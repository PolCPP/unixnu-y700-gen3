// SPDX-License-Identifier: MIT
// big.mm - buffers of more than 128 MB with kernels that keep many values over a barrier: right answers (whole numbers, calculated here, too) for several group sizes, and the time.
//   ./big      exit code 0 if all are right. NATIVE_METAL_DISABLE_CS_TPG_SPEC=1 gives the driver's way before patch 0037 for comparing the times
#import <Metal/Metal.h>
#include <algorithm>
#include <cstring>
#include <vector>
typedef uint32_t U;
static const char *kSource = R"(#include <metal_stdlib>
using namespace metal;
struct P { device uint4 *more; };
kernel void many(device const uint4 *a [[buffer(0)]], device uint4 *o [[buffer(1)]], constant P &p [[buffer(2)]], constant uint2 &w [[buffer(3)]], threadgroup uint4 *t [[threadgroup(0)]],
                 uint3 at [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]], uint3 n [[threads_per_threadgroup]], uint3 g [[threads_per_grid]]) {
    const uint i = at.y * g.x + at.x; device const uint4 *b = a + (i & 1 ? w.x : 0) + (i % 512) * 24; uint4 v[24];
    #pragma unroll
    for (int k = 0; k < 24; ++k) v[k] = b[k];
    t[l] = v[0] + v[5];
    threadgroup_barrier(mem_flags::mem_threadgroup);
    uint4 s = t[l ^ 1] + n.x * 65536 + n.y;
    for (uint r = 0; r < w.y; ++r) {
        #pragma unroll
        for (int k = 0; k < 24; ++k) s = s * 3 + (v[k] ^ v[23 - k].wzyx);
    }
    o[i] = s; p.more[i] = s + 1;
})";
int main() { @autoreleasepool { id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); if (!dev) return 3; NSError *e = nil; printf("%s\n", dev.name.UTF8String); id<MTLLibrary> lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; }
    id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"many"] error:&e]; if (!p) { printf("PIPELINE %s\n", e.localizedDescription.UTF8String); return 3; }
    const U far = (140u << 20) / 16, W = 512, H = 256, n = W * H; id<MTLCommandQueue> q = [dev newCommandQueue]; int bad = 0;
    id<MTLBuffer> a = [dev newBufferWithLength:144u << 20 options:0], o = [dev newBufferWithLength:n * 16 options:0], m = [dev newBufferWithLength:n * 16 options:0], arg = [dev newBufferWithLength:8 options:0]; *(uint64_t *)arg.contents = m.gpuAddress; U *av = (U *)a.contents; for (U s = 0; s < 2; s++) for (U i = 0; i < 512 * 24 * 4; i++) av[(size_t)s * far * 4 + i] = i * 2654435761u + s * 77777u;
    const MTLSize sizes[] = {{8, 8, 1}, {64, 1, 1}, {16, 16, 1}, {32, 4, 1}, {4, 2, 1}, {128, 2, 1}, {16, 4, 1}, {32, 8, 1}, {8, 4, 1}, {8, 8, 1}}; double times[10]; // the ninth is beyond the driver's limit of eight: right, but slower
    for (U k = 0; k < 10; k++) { const MTLSize z = sizes[k]; const U w[2] = {far, 32}; if (z.width * z.height > p.maxTotalThreadsPerThreadgroup) { printf("%2u x %2u: too many threads for this pipeline (%u)\n", (U)z.width, (U)z.height, (U)p.maxTotalThreadsPerThreadgroup); times[k] = 0; continue; } double best = 1e9; U wrong = 0;
        for (U again = 0; again < 3; again++) { memset(o.contents, 0, n * 16); memset(m.contents, 0, n * 16); id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> x = [cb computeCommandEncoder]; [x setComputePipelineState:p]; [x setBuffer:a offset:0 atIndex:0]; [x setBuffer:o offset:0 atIndex:1]; [x setBuffer:arg offset:0 atIndex:2]; [x setBytes:w length:8 atIndex:3]; [x setThreadgroupMemoryLength:z.width * z.height * 16 atIndex:0]; [x useResource:m usage:MTLResourceUsageWrite]; [x dispatchThreads:MTLSizeMake(W, H, 1) threadsPerThreadgroup:z]; [x endEncoding]; [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s\n", cb.error.localizedDescription.UTF8String); return 3; } best = std::min(best, (cb.GPUEndTime - cb.GPUStartTime) * 1e3); }
        std::vector<U> value(1024 * 4), first(1024 * 4); auto in = [&](U c, U j, U d) { return av[((size_t)(c & 1 ? far : 0) + (c % 512) * 24 + j) * 4 + d]; };
        for (U i = 0; i < n; i++) { const U x = i % W, y = i / W, lx = x % z.width, ly = y % z.height, l = ly * (U)z.width + lx, l2 = l ^ 1, x2 = x - lx + l2 % (U)z.width, y2 = y - ly + l2 / (U)z.width, i2 = y2 * W + x2; for (U d = 0; d < 4; d++) { U s = in(i2, 0, d) + in(i2, 5, d) + (U)z.width * 65536 + (U)z.height; for (U r = 0; r < w[1]; r++) for (U j = 0; j < 24; j++) s = s * 3 + (in(i, j, d) ^ in(i, 23 - j, 3 - d)); wrong += ((U *)o.contents)[i * 4 + d] != s || ((U *)m.contents)[i * 4 + d] != s + 1; } }
        bad += wrong != 0; times[k] = best; printf("groups of %3u x %2u: %s %u of %u wrong, %.2f ms\n", (U)z.width, (U)z.height, wrong ? "WRONG" : " ok ", wrong, n * 4, best); }
    printf("RESULT %s: %d wrong\n", bad ? "WRONG" : "ok", bad); return bad ? 1 : 0; } }
