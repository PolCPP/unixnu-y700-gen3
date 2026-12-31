// SPDX-License-Identifier: MIT
// lost - jobs with rays that do not come back, and which command buffer gets the error when several are on their way. The first part needs the simulated
// GPU, which can say that a job was lost (soft_lose); on a real one only the second runs.
#import <Metal/Metal.h>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#ifdef main // build/soft/soft_app.h
extern "C" void soft_lose(int);
static const bool simulated = true;
#else
static void soft_lose(int) {}
static const bool simulated = false;
#endif
static NSString *const src = @"#include <metal_stdlib>\n#include <metal_raytracing>\nusing namespace metal; using namespace raytracing;\n"
"kernel void flat(instance_acceleration_structure a [[buffer(0)]], device float *o [[buffer(1)]], uint i [[thread_position_in_grid]]) { intersector<triangle_data, instancing> t; o[i] = t.intersect(ray(float3(0.1f, 0.1f, 0), float3(0, 0, 1), 0.0f, 100.0f), a).distance; }\n";
static const char *why(NSError *e) { return e ? e.localizedDescription.UTF8String : "no error"; }
int main(int argc, char **argv) { @autoreleasepool { int bad = 0; auto say = [&](bool good, NSString *s) { bad += !good; printf("%s %s\n", good ? "ok " : "BAD", s.UTF8String); };
    id<MTLDevice> d = MTLCreateSystemDefaultDevice(); if (![(id)d respondsToSelector:@selector(nmRayWays)]) { puts("LACKS: our driver; what this does is not allowed on others"); return 2; } id<MTLCommandQueue> q = [d newCommandQueue]; NSError *e = nil; id<MTLLibrary> l = [d newLibraryWithSource:src options:nil error:&e]; id<MTLComputePipelineState> p = [d newComputePipelineStateWithFunction:[l newFunctionWithName:@"flat"] error:&e]; if (!p) { printf("RESULT: pipeline: %s\n", why(e)); return 1; }
    const float v[] = {-9, -9, 2, 9, -9, 2, 0, 9, 2}; id<MTLBuffer> vb = [d newBufferWithBytes:v length:sizeof v options:0], x = [d newBufferWithLength:1 << 20 options:0];
    auto build = [&](MTLAccelerationStructureDescriptor *g) { id<MTLAccelerationStructure> a = [d newAccelerationStructureWithDescriptor:g]; id<MTLCommandBuffer> c = [q commandBuffer]; auto b = [c accelerationStructureCommandEncoder]; [b buildAccelerationStructure:a descriptor:g scratchBuffer:x scratchBufferOffset:0]; [b endEncoding]; [c commit]; [c waitUntilCompleted]; return a; };
    auto g = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; g.vertexBuffer = vb; g.vertexStride = 12; g.vertexFormat = MTLAttributeFormatFloat3; g.triangleCount = 1; auto pd = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; pd.geometryDescriptors = @[g]; id<MTLAccelerationStructure> prim = build(pd);
    auto over = [&](id<MTLAccelerationStructure> a) { MTLAccelerationStructureInstanceDescriptor i; memset(&i, 0, sizeof i); i.mask = 255; i.transformationMatrix.columns[0].x = i.transformationMatrix.columns[1].y = i.transformationMatrix.columns[2].z = 1; auto n = [MTLInstanceAccelerationStructureDescriptor descriptor]; n.instancedAccelerationStructures = @[a]; n.instanceCount = 1; n.instanceDescriptorBuffer = [d newBufferWithBytes:&i length:sizeof i options:0]; return build(n); };
    id<MTLAccelerationStructure> one = over(prim), two = over(one); // two: an instance of instances, which the kernel cannot follow: that is an error
    const NSUInteger large = 4096, small = 256; id<MTLBuffer> o = [d newBufferWithLength:large * 4 options:0];
    auto job = [&](id<MTLAccelerationStructure> a, NSUInteger n) { id<MTLCommandBuffer> c = [q commandBuffer]; auto b = [c computeCommandEncoder]; [b setComputePipelineState:p]; [b setAccelerationStructure:a atBufferIndex:0]; [b useResource:prim usage:MTLResourceUsageRead]; [b useResource:one usage:MTLResourceUsageRead]; [b setBuffer:o offset:0 atIndex:1]; [b dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [b endEncoding]; [c commit]; return c; };
    auto failed = [&](id<MTLCommandBuffer> c) { [c waitUntilCompleted]; return c.status != MTLCommandBufferStatusCompleted; };
    for (NSUInteger n : {large, small}) { int right = 0, neighbour = 0, missed = 0; const int rounds = 24; // every fourth command buffer is the bad one, nobody waits in between
        NSMutableArray *all = [NSMutableArray array]; for (int k = 0; k < rounds; ++k) [all addObject:job(k % 4 == 1 ? two : one, n)];
        for (int k = 0; k < rounds; ++k) { const bool f = failed(all[k]); if (f == (k % 4 == 1)) ++right; else if (f) ++neighbour; else ++missed; if (f && k < 2) printf("    the error: %s\n", why([(id<MTLCommandBuffer>)all[k] error])); }
        NSString *s = [NSString stringWithFormat:@"%lu threads each, %d command buffers, 6 of them bad: %d told rightly, %d got the error of another, %d bad ones without", (unsigned long)n, rounds, right, neighbour, missed]; if (n == large) say(right == rounds, s); else printf("    %s (small jobs share the look at the end)\n", s.UTF8String); }
    if (simulated) { say(!failed(job(one, large)), @"a good job"); int errors = 0; for (int k = 0; k < 2; ++k) { soft_lose(1); id<MTLCommandBuffer> c = job(one, large); errors += failed(c); if (!k) printf("    lost: %s\n", why(c.error)); } soft_lose(0); say(errors == 2, @"two lost jobs give two errors"); say(!failed(job(one, large)), @"rays still work after two");
        soft_lose(1); failed(job(one, large)); soft_lose(0); id<MTLCommandBuffer> c = job(one, large), s = job(one, small); say(failed(c) && failed(s), [NSString stringWithFormat:@"after the third no more rays: %s", why(c.error)]);
        id<MTLCommandBuffer> b = [q commandBuffer]; auto f = [b blitCommandEncoder]; [f fillBuffer:o range:NSMakeRange(0, 64) value:7]; [f endEncoding]; [b commit]; say(!failed(b) && ((uint8_t *)o.contents)[5] == 7, @"other work goes on"); }
    printf("RESULT: %d wrong\n", bad); return bad != 0; } }
