// SPDX-License-Identifier: BSD-2-Clause-Patent
// One compute job of a chosen length, and a second program that looks whether its own results stay right. No window, no picture.
//   xcrun -sdk macosx clang -arch arm64 -mmacosx-version-min=14.0 -O2 -fobjc-arc -framework Foundation -framework Metal -o longjob longjob.m
//   longjob run MS       one single dispatch of about MS milliseconds; says how long it took and whether its results are right
//   longjob check S      for S seconds small jobs of about 2 ms, each compared with the processor's own results; says how many were wrong and the longest wait
// More than 200 ms only with LONGJOB_LONG=1 in the environment: there is no preemption on the tablet, the picture stands still meanwhile.
// Ends with 0: all right; 1: wrong results or an error (for `run` above the limit that is what is expected); 2: it could not start.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <time.h>
#include <unistd.h>

static NSString *const kSource = @"#include <metal_stdlib>\nusing namespace metal;\n"
    "kernel void work(device uint *out [[buffer(0)]], constant uint2 &p [[buffer(1)]], uint id [[thread_position_in_grid]]) {\n"
    "    uint x = id * 2654435761u + p.y;\n"
    "    for (uint i = 0; i < p.x; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; x += i; }\n"
    "    out[id] = x;\n}\n";
enum { kThreads = 16384, kGroup = 64 };

static uint32_t expected(uint32_t id, uint32_t rounds, uint32_t seed)
{
    uint32_t x = id * 2654435761u + seed;
    for (uint32_t i = 0; i < rounds; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; x += i; }
    return x;
}
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e6; }

static id<MTLDevice> device;
static id<MTLCommandQueue> queue;
static id<MTLComputePipelineState> pipeline;
static id<MTLBuffer> buffer;

struct Result { double ms, gpu; bool error; unsigned wrong, looked; };
// `every`: how many threads lie between two that are compared.
static struct Result job(uint32_t rounds, uint32_t seed, unsigned every)
{
    struct Result r = {0};
    @autoreleasepool {
        memset(buffer.contents, 0, kThreads * 4);
        const uint32_t p[2] = {rounds, seed};
        id<MTLCommandBuffer> commands = [queue commandBuffer];
        id<MTLComputeCommandEncoder> encoder = [commands computeCommandEncoder];
        [encoder setComputePipelineState:pipeline];
        [encoder setBuffer:buffer offset:0 atIndex:0];
        [encoder setBytes:p length:sizeof(p) atIndex:1];
        [encoder dispatchThreadgroups:MTLSizeMake(kThreads / kGroup, 1, 1) threadsPerThreadgroup:MTLSizeMake(kGroup, 1, 1)];
        [encoder endEncoding];
        const double began = now();
        [commands commit];
        [commands waitUntilCompleted];
        r.ms = now() - began;
        r.gpu = (commands.GPUEndTime - commands.GPUStartTime) * 1000;
        r.error = commands.status != MTLCommandBufferStatusCompleted;
        if (r.error) printf("longjob: status %ld, %s\n", (long)commands.status, commands.error.localizedDescription.UTF8String ?: "no words");
        const uint32_t *out = buffer.contents;
        for (unsigned id = 0; id < kThreads; id += every, r.looked++) r.wrong += out[id] != expected(id, rounds, seed);
    }
    return r;
}

// Rounds for a job of `ms`, from jobs that grow to at most about 20 ms. 0: it does not work.
static uint32_t roundsFor(double ms)
{
    uint32_t rounds = 1000;
    double each = 0;
    for (int n = 0; n < 24; n++) {
        const struct Result r = job(rounds, 7, 4099);
        if (r.error || r.wrong) { printf("longjob: a small job of %u rounds failed, %u of %u wrong\n", rounds, r.wrong, r.looked); return 0; }
        const double took = r.gpu > 0.01 ? r.gpu : r.ms;
        each = took / rounds;
        if (took >= 8) break;
        rounds = took < 2 ? rounds * 3 : (uint32_t)(rounds * 12 / took);
    }
    for (int n = 0; n < 3; n++) {                              // again, now that the clock had time to rise; the fastest counts
        const struct Result r = job(rounds, 8, 4099);
        const double took = (r.gpu > 0.01 ? r.gpu : r.ms) / rounds;
        if (!r.error && took < each) each = took;
    }
    const double wanted = ms / each;
    return wanted < 1 ? 1 : wanted > 4e9 ? 4000000000u : (uint32_t)wanted;
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IOLBF, 0);
        const bool run = argc == 3 && !strcmp(argv[1], "run"), check = argc == 3 && !strcmp(argv[1], "check");
        const double amount = argc == 3 ? atof(argv[2]) : 0;
        if ((!run && !check) || amount <= 0 || amount > (run ? 10000 : 600)) { printf("longjob run MS | check SECONDS\n"); return 2; }
        const char *may = getenv("LONGJOB_LONG");
        if (run && amount > 200 && !(may && !strcmp(may, "1"))) { printf("longjob: more than 200 ms only with LONGJOB_LONG=1\n"); return 2; }
        NSError *error = nil;
        device = MTLCreateSystemDefaultDevice();
        queue = [device newCommandQueue];
        id<MTLLibrary> library = [device newLibraryWithSource:kSource options:nil error:&error];
        id<MTLFunction> function = [library newFunctionWithName:@"work"];
        pipeline = function ? [device newComputePipelineStateWithFunction:function error:&error] : nil;
        buffer = [device newBufferWithLength:kThreads * 4 options:MTLResourceStorageModeShared];
        if (!queue || !pipeline || !buffer || pipeline.maxTotalThreadsPerThreadgroup < kGroup) {
            printf("longjob: no start, device %s, %s\n", device.name.UTF8String ?: "none", error.localizedDescription.UTF8String ?: "no words");
            return 2;
        }
        const uint32_t rounds = roundsFor(run ? amount : 2);
        if (!rounds) return 1;
        if (run) {
            printf("longjob: %s, pid %d, one dispatch of %u threads, %u rounds, wanted %.0f ms\n", device.name.UTF8String, getpid(), kThreads, rounds, amount);
            const struct Result r = job(rounds, 9, 1021);
            printf("longjob: %.0f ms waited, %.0f ms on the graphics, %u of %u results wrong%s: %s\n", r.ms, r.gpu, r.wrong, r.looked, r.error ? ", error" : "",
                   r.wrong || r.error ? "LOST" : "right");
            return r.wrong || r.error;
        }
        unsigned jobs = 0, bad = 0;
        double longest = 0;
        const double began = now();
        printf("longjob: check, pid %d, %u rounds, %.0f s\n", getpid(), rounds, amount);
        while (now() - began < amount * 1000) {
            const struct Result r = job(rounds, 100 + jobs, 61);
            if (r.ms > longest) longest = r.ms;
            if (r.ms > 300) printf("longjob: check, a wait of %.0f ms after %.1f s\n", r.ms, (now() - began) / 1000);
            if ((r.error || r.wrong) && bad++ < 5) printf("longjob: check, job %u: %u of %u WRONG%s\n", jobs, r.wrong, r.looked, r.error ? ", error" : "");
            jobs++;
            usleep(5000);
        }
        printf("longjob: check, %u jobs, %u bad, longest wait %.0f ms: %s\n", jobs, bad, longest, bad ? "BAD" : "right");
        return bad != 0;
    }
}
