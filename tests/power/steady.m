// steady.m [seconds [ms of rest between bursts of 12 rounds]] - does the GPU compute the same under full load every time? One heavy job of whole and broken numbers, half and full precision,
// texture-cache and group memory, over and over; every round is compared with the first. For a new clock speed.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
int main(int c, char **v) { @autoreleasepool { double secs = c > 1 ? atof(v[1]) : 45; int rest = c > 2 ? atoi(v[2]) : 0; id<MTLDevice> d = MTLCreateSystemDefaultDevice(); NSError *e = nil;
    id<MTLLibrary> l = [d newLibraryWithSource:@"#include <metal_stdlib>\nusing namespace metal;\nkernel void k(device const uint4*s[[buffer(0)]],device uint4*o[[buffer(1)]],threadgroup float4*g[[threadgroup(0)]],uint i[[thread_position_in_grid]],uint t[[thread_index_in_threadgroup]]){uint4 a=i+uint4(1,2,3,4);float4 f=float4(a&1023)*0.001f;half4 h=half4(f);for(uint n=0;n<200;n++){a=a*1664525u+s[(i+n*977)&65535];f=fma(f,0.999f,float4(a>>20)*1e-4f);h=h*0.99h+half4(f*0.01f);f=sqrt(abs(f))+0.1f;}g[t]=f;threadgroup_barrier(mem_flags::mem_threadgroup);f+=g[(t+7)&63];o[i]=a^as_type<uint4>(f)^uint4(as_type<ushort4>(h));}" options:nil error:&e];
    if (!l) { puts(e.description.UTF8String); return 1; } id<MTLComputePipelineState> p = [d newComputePipelineStateWithFunction:[l newFunctionWithName:@"k"] error:&e]; id<MTLCommandQueue> q = [d newCommandQueue];
    enum { N = 1 << 20 }; id<MTLBuffer> s = [d newBufferWithLength:65536 * 16 options:0]; uint32_t *w = s.contents, x = 7; for (int i = 0; i < 65536 * 4; ++i) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; w[i] = x; }
    id<MTLBuffer> o[3]; id<MTLCommandBuffer> run[3] = {0}; for (int i = 0; i < 3; ++i) o[i] = [d newBufferWithLength:N * 16 options:0]; void *want = 0; unsigned rounds = 0, bad = 0; double busy = 0;
    for (NSDate *b = NSDate.date; -b.timeIntervalSinceNow < secs || rounds < 3; ++rounds) { @autoreleasepool { int n = rounds % 3; if (rest && rounds && rounds % 12 == 0) usleep(rest * 1000);
        if (run[n]) { [run[n] waitUntilCompleted]; busy += run[n].GPUEndTime - run[n].GPUStartTime; if (run[n].error) { ++bad; puts(run[n].error.description.UTF8String); }
            if (!want) { want = malloc(N * 16); memcpy(want, o[n].contents, N * 16); } else if (memcmp(want, o[n].contents, N * 16)) ++bad; }
        id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> en = [cb computeCommandEncoder]; [en setComputePipelineState:p]; [en setBuffer:s offset:0 atIndex:0]; [en setBuffer:o[n] offset:0 atIndex:1]; [en setThreadgroupMemoryLength:1024 atIndex:0];
        [en dispatchThreads:MTLSizeMake(N, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [en endEncoding]; [cb commit]; run[n] = cb; } }
    const uint32_t *r = want; printf("%u rounds, %u wrong, %.2f ms each, first %08x %08x\n", rounds, bad, busy / (rounds - 3) * 1e3, r[0], r[1]); return bad != 0; } }
