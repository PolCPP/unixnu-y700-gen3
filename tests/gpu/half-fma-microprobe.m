// SPDX-License-Identifier: BSD-2-Clause-Patent
// Narrow synthetic GPU check: compare same executable in fresh processes,
// default half FMA and NM_AIR_HALF_FMA=2; do not infer daily-use performance.
#import <Metal/Metal.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { N = 16384, CHECK_N = 32768, STEPS = 16, REPS = 7 };

static NSString *source =
@"#include <metal_stdlib>\nusing namespace metal;\n"
"kernel void check_fma(device const half *a [[buffer(0)]],"
" device half *o [[buffer(1)]],uint i [[thread_position_in_grid]])"
"{ o[i]=fma(a[i*3],a[i*3+1],a[i*3+2]); }\n"
"kernel void bench_fma(device const half *a [[buffer(0)]],"
" device half *o [[buffer(1)]],uint i [[thread_position_in_grid]])"
"{ half x=a[i*3],y=a[i*3+1],z=a[i*3+2];"
" for(uint j=0;j<16;j++) z=fma(x,y,z); o[i]=z; }\n"
"kernel void bench_contract(device const half *a [[buffer(0)]],"
" device half *o [[buffer(1)]],uint i [[thread_position_in_grid]])"
"{ half x=a[i*3],y=a[i*3+1],z=a[i*3+2];"
" for(uint j=0;j<16;j++) z=x*y+z; o[i]=z; }\n";

static uint64_t rng(uint64_t *s) {
    *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; return *s;
}
static uint16_t bits(_Float16 x) {
    uint16_t b; memcpy(&b,&x,2); return b;
}
static _Float16 half(uint16_t b) {
    _Float16 x; memcpy(&x,&b,2); return x;
}
static double wall(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC_RAW,&t);
    return (double)t.tv_sec + (double)t.tv_nsec*1e-9;
}
static id<MTLComputePipelineState> pipeline(id<MTLDevice>d,id<MTLLibrary>l,
                                            NSString *name) {
    NSError *err=nil;
    id<MTLFunction>f=[l newFunctionWithName:name];
    id<MTLComputePipelineState>p=[d newComputePipelineStateWithFunction:f error:&err];
    if (!p) { fprintf(stderr,"pipeline %s: %s\n",name.UTF8String,
                      err.localizedDescription.UTF8String ?: "unknown"); }
    return p;
}
static int dispatch(id<MTLCommandQueue>q,id<MTLComputePipelineState>p,
                    id<MTLBuffer>a,id<MTLBuffer>out,NSUInteger count,
                    double *wallUs,double *gpuUs) {
    @autoreleasepool {
        id<MTLCommandBuffer>cb=[q commandBuffer];
        id<MTLComputeCommandEncoder>c=[cb computeCommandEncoder];
        if(!cb || !c || !p || !a || !out) return 1;
        [c setComputePipelineState:p];
        [c setBuffer:a offset:0 atIndex:0];
        [c setBuffer:out offset:0 atIndex:1];
        [c dispatchThreadgroups:MTLSizeMake(count/64,1,1)
          threadsPerThreadgroup:MTLSizeMake(64,1,1)];
        [c endEncoding];
        const double start=wall();
        [cb commit]; [cb waitUntilCompleted];
        const double end=wall();
        if(cb.status!=MTLCommandBufferStatusCompleted || cb.error) {
            fprintf(stderr,"command status=%ld %s\n",(long)cb.status,
                    cb.error.localizedDescription.UTF8String ?: "unknown");
            return 1;
        }
        *wallUs=(end-start)*1e6;
        const double g0=cb.GPUStartTime,g1=cb.GPUEndTime;
        *gpuUs=(isfinite(g0)&&isfinite(g1)&&g0>0&&g1>g0)?(g1-g0)*1e6:-1;
        return 0;
    }
}
static int cmp(const void *a,const void *b) {
    double x=*(const double*)a,y=*(const double*)b; return (x>y)-(x<y);
}
static void stats(const char *label,const double*v) {
    double work[REPS]; int k=0;
    for(int i=0;i<REPS;i++) if(v[i]>=0) work[k++]=v[i];
    if(!k) { printf("%s unavailable (0/%d)\n",label,REPS); return; }
    qsort(work,k,sizeof(double),cmp);
    printf("%s us min=%.3f median=%.3f max=%.3f valid=%d/%d\n",
           label,work[0],work[k/2],work[k-1],k,REPS);
}

int main(void) { @autoreleasepool {
    const char *mode=getenv("NM_AIR_HALF_FMA");
    printf("half FMA mode=%s, explicit arithmetic only; N=%d STEPS=%d REPS=%d\n",
           mode?mode:"unset (production default)",N,STEPS,REPS);
    id<MTLDevice>d=MTLCreateSystemDefaultDevice();
    if(!d){fputs("no Metal device\n",stderr);return 1;}
    id<MTLCommandQueue>q=[d newCommandQueue];
    id<MTLLibrary>libs[2];
    id<MTLComputePipelineState>checks[2];
    for(int m=0;m<2;m++) {
        MTLCompileOptions*opt=[MTLCompileOptions new];
        opt.mathMode=m?MTLMathModeFast:MTLMathModeSafe;
        NSError*err=nil;
        libs[m]=[d newLibraryWithSource:source options:opt error:&err];
        if(!libs[m]){fprintf(stderr,"compile %s\n",
                          err.localizedDescription.UTF8String ?: "unknown");return 1;}
        checks[m]=pipeline(d,libs[m],@"check_fma");
        if(!checks[m]) return 1;
    }
    id<MTLComputePipelineState>perf[2]={
        pipeline(d,libs[1],@"bench_fma"),pipeline(d,libs[1],@"bench_contract")};
    if(!q||!perf[0]||!perf[1])return 1;

    id<MTLBuffer>checkIn=[d newBufferWithLength:CHECK_N*6 options:MTLResourceStorageModeShared];
    id<MTLBuffer>checkOut=[d newBufferWithLength:CHECK_N*2 options:MTLResourceStorageModeShared];
    id<MTLBuffer>benchIn=[d newBufferWithLength:N*6 options:MTLResourceStorageModeShared];
    id<MTLBuffer>benchOut[2]={[d newBufferWithLength:N*2 options:MTLResourceStorageModeShared],
                             [d newBufferWithLength:N*2 options:MTLResourceStorageModeShared]};
    if(!checkIn||!checkOut||!benchIn||!benchOut[0]||!benchOut[1])return 1;
    uint16_t*x=checkIn.contents;
    uint64_t seed=88172645463325252ull;
    // Same xorshift and exponent range as the author's fresh.m, but 32x fewer triples.
    for(unsigned i=0;i<CHECK_N*3;i++){
        uint64_t s=rng(&seed);x[i]=(uint16_t)((s&0x83ff)|((8+(s>>20)%14)<<10));
    }
    // Two proven double-rounding boundaries from halftest.
    x[0]=0x5b9e;x[1]=0xa65e;x[2]=0x5b9e;
    x[3]=0x5f41;x[4]=0x929e;x[5]=0x5f41;
    double w,g;
    for(int m=0;m<2;m++){
        if(dispatch(q,checks[m],checkIn,checkOut,CHECK_N,&w,&g))return 1;
        uint16_t*y=checkOut.contents;
        unsigned compared=0,mismatch=0,maxStep=0;
        for(unsigned i=0;i<CHECK_N;i++) {
            uint16_t expect=bits((_Float16)((double)half(x[3*i])*half(x[3*i+1])+half(x[3*i+2])));
            // Exclude subnormal/zero results; flushing is a separate contract.
            if(!(expect&0x7c00)) continue;
            compared++;
            if(y[i]!=expect){
                mismatch++;
                int e=(expect&0x8000)?-(expect&0x7fff):(expect&0x7fff);
                int v=(y[i]&0x8000)?-(y[i]&0x7fff):(y[i]&0x7fff);
                unsigned diff=(unsigned)abs(e-v);
                if(diff>maxStep)maxStep=diff;
            }
        }
        printf("correctness %s compared=%u wrong=%u max_steps=%u vector_outputs=%04x,%04x expected=5b6d,5f3f\n",
               m?"fast":"safe",compared,mismatch,maxStep,y[0],y[1]);
    }

    // Small, bounded operands avoid overflow in a dependent 16-FMA chain.
    x=benchIn.contents;
    seed=88172645463325252ull;
    for(unsigned i=0;i<N*3;i++){
        uint64_t s=rng(&seed);x[i]=(uint16_t)((s&0x83ff)|((11+(s>>20)%5)<<10));
    }
    for(int kind=0;kind<2;kind++)
        if(dispatch(q,perf[kind],benchIn,benchOut[kind],N,&w,&g))return 1;
    // Each pipeline precompiled and warmed; alternate dispatch order each round.
    // CPU wall covers commit+wait; GPU timestamp reported only if valid.
    double wallUs[2][REPS],gpuUs[2][REPS];
    for(int rep=0;rep<REPS;rep++)for(int j=0;j<2;j++){
        int kind=(rep+j)&1;
        if(dispatch(q,perf[kind],benchIn,benchOut[kind],N,
                    &wallUs[kind][rep],&gpuUs[kind][rep]))return 1;
    }
    for(int kind=0;kind<2;kind++){
        const char*name=kind?"contract fast x*y+z":"explicit fma fast";
        uint16_t*y=benchOut[kind].contents; uint64_t checksum=0;
        for(unsigned i=0;i<N;i++)checksum+=y[i];
        printf("%s checksum=%llu, dependent shader steps/dispatch=%u\n",
               name,(unsigned long long)checksum,N*STEPS);
        stats("commit_wait_wall",wallUs[kind]);stats("gpu_start_end",gpuUs[kind]);
        printf("samples_wall_us");for(int j=0;j<REPS;j++)printf(" %.3f",wallUs[kind][j]);puts("");
        printf("samples_gpu_us");for(int j=0;j<REPS;j++)printf(" %.3f",gpuUs[kind][j]);puts("");
    }
    return 0; // mode2 may intentionally differ, so report correctness separately.
} }
