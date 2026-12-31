// first.m: what the first job after a pause costs. first [ROUNDS]; pauses of 0, 20, 100, 400 and 1500 ms in a mixed order, the same every time. No drawing, no window, no root.
// Each round: 30 jobs that keep the graphics awake, the pause, then one timed job. FIRST lines: what program and graphics needed, median and quartiles in us.
#import <Metal/Metal.h>
#include <time.h>
#include <unistd.h>
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e3; }
static int cmp(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return x < y ? -1 : x > y; }
int main(int argc, char **argv)
{
    @autoreleasepool {
        const int rounds = argc > 1 ? atoi(argv[1]) : 12, pauses[5] = {0, 20, 100, 400, 1500};
        if (rounds < 4 || rounds > 200) return puts("first [4 to 200 rounds]"), 1;
        id<MTLDevice> d = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> q = [d newCommandQueue];
        NSError *e = nil;
        id<MTLLibrary> l = [d newLibraryWithSource:@"#include <metal_stdlib>\nusing namespace metal;\nkernel void work(device float *b [[buffer(0)]], uint i [[thread_position_in_grid]]) { float x = i; for (int k = 0; k < 64; k++) x = fma(x, 0.999f, 1.0f); b[i & 1023] = x; }" options:nil error:&e];
        id<MTLComputePipelineState> p = !l ? nil : [d newComputePipelineStateWithFunction:[l newFunctionWithName:@"work"] error:&e];
        id<MTLBuffer> b = [d newBufferWithLength:4096 options:0];
        if (!p || !b) return puts("no pipeline"), 1;
        const int sizes[2] = {64, 262144};
        static double wait[2][5][200], gpu[2][5][200];
        double (^job)(int, double *) = ^(int n, double *g) {
            id<MTLCommandBuffer> c = [q commandBuffer];
            id<MTLComputeCommandEncoder> x = [c computeCommandEncoder];
            [x setComputePipelineState:p];
            [x setBuffer:b offset:0 atIndex:0];
            [x dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
            [x endEncoding];
            const double t = now();
            [c commit];
            [c waitUntilCompleted];
            *g = (c.GPUEndTime - c.GPUStartTime) * 1e6;
            return now() - t;
        };
        srandom(1);
        for (int r = 0; r < rounds; r++) {
            int order[10];
            for (int k = 0; k < 10; k++) { int z = random() % (k + 1); order[k] = order[z]; order[z] = k; }
            for (int k = 0; k < 10; k++) @autoreleasepool {
                const int s = order[k] / 5, w = order[k] % 5;
                double g;
                for (int n = 0; n < 30; n++) @autoreleasepool { job(64, &g); }
                if (pauses[w]) usleep(pauses[w] * 1000);
                wait[s][w][r] = job(sizes[s], &gpu[s][w][r]);
            }
        }
        for (int s = 0; s < 2; s++) for (int w = 0; w < 5; w++) {
            double *a = wait[s][w], *g = gpu[s][w];
            qsort(a, rounds, 8, cmp);
            qsort(g, rounds, 8, cmp);
            printf("FIRST %-5s after %4d ms: wait q1 %.0f med %.0f q3 %.0f | gpu q1 %.0f med %.0f q3 %.0f\n", s ? "large" : "small", pauses[w], a[rounds / 4], a[rounds / 2], a[rounds * 3 / 4],
                   g[rounds / 4], g[rounds / 2], g[rounds * 3 / 4]);
        }
    }
    return 0;
}
