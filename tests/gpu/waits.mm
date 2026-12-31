// SPDX-License-Identifier: MIT
// waits.mm - command buffers whose GPU work is fine must not end with an error. ./waits   RESULT line at the end, exit code 0 if nothing is wrong
// The fault (patch 0027): the time left for waiting was read from the stack of a function that had returned. It shows only when a command buffer is not done
// yet at the moment its waiting begins, so each round puts small render passes behind a longer dispatch, and other work of the same threads in between.
#import <Metal/Metal.h>
#include <atomic>
#include <cstdio>
#include <cstring>
int main() { @autoreleasepool {
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT no Metal device"); return 2; } printf("%s\n", dev.name.UTF8String); NSError *e = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:@"#include <metal_stdlib>\nusing namespace metal;\nkernel void busy(device uint *o [[buffer(0)]], constant uint &n [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint x = i | 1; for (uint k = 0; k < n; k++) x = x * 1664525u + 1013904223u; o[i] = x; }\nvertex float4 v(uint i [[vertex_id]]) { return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0.5, 1); }\nfragment float4 f() { return 1; }" options:nil error:&e];
    if (!lib) { printf("BUILD %s\nRESULT WRONG\n", e.localizedDescription.UTF8String); return 1; } id<MTLComputePipelineState> k = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"busy"] error:&e];
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new]; d.vertexFunction = [lib newFunctionWithName:@"v"]; d.fragmentFunction = [lib newFunctionWithName:@"f"]; d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm; id<MTLRenderPipelineState> r = [dev newRenderPipelineStateWithDescriptor:d error:&e]; if (!k || !r) { puts("RESULT WRONG: pipelines"); return 1; }
    MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1200 height:700 mipmapped:NO]; t.usage = MTLTextureUsageRenderTarget; t.storageMode = MTLStorageModePrivate; id<MTLTexture> x = [dev newTextureWithDescriptor:t]; id<MTLBuffer> b = [dev newBufferWithLength:1 << 18 options:0];
    id<MTLCommandQueue> q[3]; for (auto &i : q) i = [dev newCommandQueue]; static std::atomic<int> wrong, all; __block int code = 0; dispatch_group_t g = dispatch_group_create(); const CFAbsoluteTime began = CFAbsoluteTimeGetCurrent(); uint32_t n = 1000;
    { double s = 0; while (s < 0.02 && n < 4000000) { n *= 2; id<MTLCommandBuffer> c = [q[0] commandBuffer]; id<MTLComputeCommandEncoder> en = [c computeCommandEncoder]; [en setComputePipelineState:k]; [en setBuffer:b offset:0 atIndex:0]; [en setBytes:&n length:4 atIndex:1]; [en dispatchThreads:MTLSizeMake(65536, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [en endEncoding]; [c commit]; [c waitUntilCompleted]; s = c.GPUEndTime - c.GPUStartTime; } printf("the longer dispatch: %u rounds, %.1f ms\n", n, s * 1000); }
    void (^finish)(id<MTLCommandBuffer>) = ^(id<MTLCommandBuffer> c) { all++; if (c.error) { if (!wrong++) code = (int)c.error.code; } dispatch_group_leave(g); };
    for (int round = 0; round < 60 && CFAbsoluteTimeGetCurrent() - began < 25; round++) @autoreleasepool { for (int w = 0; w < 3; w++) { // three queues, so that waiting begins in different places
        id<MTLCommandBuffer> c = [q[w] commandBuffer]; if (w == 0) { id<MTLComputeCommandEncoder> en = [c computeCommandEncoder]; [en setComputePipelineState:k]; [en setBuffer:b offset:0 atIndex:0]; [en setBytes:&n length:4 atIndex:1]; [en dispatchThreads:MTLSizeMake(65536, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [en endEncoding]; }
        else { MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor new]; p.colorAttachments[0].texture = x; p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].storeAction = MTLStoreActionStore; id<MTLRenderCommandEncoder> en = [c renderCommandEncoderWithDescriptor:p]; [en setRenderPipelineState:r]; for (int i = 0; i < 4; i++) [en drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; [en endEncoding]; }
        dispatch_group_enter(g); [c addCompletedHandler:finish]; [c commit]; }
        if (round % 8 == 7) dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC)); }
    const bool ended = dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC)) == 0;
    printf("RESULT %s: %d of %d command buffers ended with an error%s%s, %.1f s\n", wrong || !ended ? "WRONG" : "ok", (int)wrong, (int)all, wrong ? " (first code " : "", wrong ? [NSString stringWithFormat:@"%d)", code].UTF8String : "", CFAbsoluteTimeGetCurrent() - began); return wrong || !ended; } }
