// loops.m - are loops that the driver widens or reads another way still right? Every length and shape is computed on the GPU and here.
// clang -O2 -fobjc-arc -framework Metal -framework Foundation loops.m -o loops
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
typedef uint32_t U;
enum { T = 2048, N = 1 << 18 };
static U in[N];
// The body of each shape, the same text for both: i the thread, n the turn, a and b what is carried along, C the turns.
#define SHAPES(X) \
 X(plain,  for(U n=0;n<C;n++){a+=s[(i*C+n)&M];}) \
 X(near,   for(U n=0;n<C;n++){a=a*3+s[(i+n)&M];}) \
 X(down,   for(U n=C;n>0;n--){a=a*5+s[(i*64+n)&M];}) \
 X(steps,  for(U n=0;n<C*3;n+=3){a=(a^s[(i*7+n)&M])*0x01000193u;}) \
 X(choice, for(U n=0;n<C;n++){U v=s[(i*C+n)&M]; if(v&1)a+=v;else b^=v+n;}) \
 X(swap,   for(U n=0;n<C;n++){U t=a+s[(i*9+n)&M];a=b;b=t*7;}) \
 X(leave,  for(U n=0;n<C;n++){U v=s[(i*C+n)&M]; if((v&1023)==5)break; a+=v; b=n;}) \
 X(skip,   for(U n=0;n<C;n++){U v=s[(i*C+n)&M]; if(v&2)continue; a=a*3+v;}) \
 X(chase,  U p=i; for(U n=0;n<C;n++){p=s[p&M]+n;a+=p;} b=p;) \
 X(nest,   for(U n=0;n<C;n++){for(U k=0;k<3;k++)a=a*3+s[(i*31+n*4+k)&M];b+=a;}) \
 X(late,   U n=0; do{a+=s[(i*C+n)&M];n++;}while(n<C); b=n;) \
 X(half_,  for(U n=0;n<C/2;n++){a+=s[(i*C+n)&M];} for(U n=C/2;n<C;n++){b=b*3+s[(i*C+n)&M];}) \
 X(writes, for(U n=0;n<C;n++){a+=s[(i*C+n)&M];o[i*2]=a;b+=o[i*2];})
static const U counts[] = {2, 31, 33, 40, 48, 63, 64, 65, 72, 96, 100, 127, 128, 255, 256, 257};
enum { K = sizeof counts / sizeof *counts, M = N - 1 };
#define X(name, ...) static void name##_(const U *s, U *o, U i, U C) { U a = i, b = 1; __VA_ARGS__ o[i * 2] = a; o[i * 2 + 1] = b; }
SHAPES(X)
#undef X
#define X(name, ...) {#name, #__VA_ARGS__, name##_},
static const struct { const char *name, *text; void (*here)(const U *, U *, U, U); } shape[] = {SHAPES(X)};
int main(void) { @autoreleasepool {
    id<MTLDevice> d = MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> q = [d newCommandQueue]; NSError *e = nil;
    U x = 12345; for (U i = 0; i < N; ++i) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; in[i] = x; }
    const int shapes = sizeof shape / sizeof *shape; unsigned bad = 0, done = 0;
    NSMutableString *src = [NSMutableString stringWithString:@"#include <metal_stdlib>\nusing namespace metal;\ntypedef uint U;\n#define M 262143\n"];
    for (int j = 0; j < shapes; ++j) for (int k = 0; k < K; ++k) for (int c = 0; c < 2; ++c)
        [src appendFormat:@"kernel void %s_%u_%d(%s U*s[[buffer(0)]],device U*o[[buffer(1)]],U i[[thread_position_in_grid]]){const U C=%u;U a=i,b=1;%s o[i*2]=a;o[i*2+1]=b;}\n", shape[j].name, counts[k], c, c ? "constant" : "device const", counts[k], shape[j].text];
    id<MTLLibrary> l = [d newLibraryWithSource:src options:nil error:&e]; if (!l) { printf("shaders: %s\n", e.description.UTF8String); return 1; }
    id<MTLBuffer> s = [d newBufferWithBytes:in length:sizeof in options:0], o = [d newBufferWithLength:T * 8 options:0]; U *want = malloc(T * 8);
    for (int j = 0; j < shapes; ++j) { unsigned wrong = 0; for (int k = 0; k < K; ++k) for (int c = 0; c < 2; ++c) { @autoreleasepool {
        NSString *name = [NSString stringWithFormat:@"%s_%u_%d", shape[j].name, counts[k], c];
        id<MTLComputePipelineState> p = [d newComputePipelineStateWithFunction:[l newFunctionWithName:name] error:&e];
        if (!p) { printf("%s: no pipeline %s\n", name.UTF8String, e.description.UTF8String); ++bad; continue; }
        memset(o.contents, 0, T * 8); memset(want, 0, T * 8);
        id<MTLCommandBuffer> b = [q commandBuffer]; id<MTLComputeCommandEncoder> n = [b computeCommandEncoder];
        [n setComputePipelineState:p]; [n setBuffer:s offset:0 atIndex:0]; [n setBuffer:o offset:0 atIndex:1];
        [n dispatchThreads:MTLSizeMake(T, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [n endEncoding]; [b commit]; [b waitUntilCompleted];
        for (U i = 0; i < T; ++i) shape[j].here(in, want, i, counts[k]);
        const U *got = o.contents; U off = 0, first = 0; for (U i = 0; i < T * 2; ++i) if (got[i] != want[i]) { if (!off++) first = i; }
        ++done; if (off || b.error) { ++wrong; printf("  %s: %u of %u wrong, first %u is %08x not %08x %s\n", name.UTF8String, off, T * 2, first, got[first], want[first], b.error ? b.error.description.UTF8String : ""); }
    } } printf("%-7s %u wrong of %d\n", shape[j].name, wrong, K * 2); bad += wrong; }
    printf("%u wrong of %u\n", bad, done); return bad != 0; } }
