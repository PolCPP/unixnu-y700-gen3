// SPDX-License-Identifier: MIT
// icb.mm - indirect command buffers. Every answer is calculated on the processor; no reference file, no window. The same program runs on a Mac and on the tablet.
//   ./icb [-v] [off|errors|compute|render|ranges|words|cpucall|apart|first|shader|many|gpurange|range50k|range200k]    RESULT line at the end, exit code 0 if nothing is wrong
//   off: they are on by themselves, and with NATIVE_METAL_INDIRECT_COMMANDS=0, in a process of its own, nothing may be promised.  compute, render: commands encoded on the processor (patch 0029).  ranges: the range is read from a buffer (0030).  words to gpurange: draws encoded by a shader (0030).  range50k, range200k: ranges in many commands (0032).
//   errors: what is not handled must give an error. "off" and "errors" ask nothing of Apple's own driver.
#import <Metal/Metal.h>
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
typedef uint32_t U;
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static int bad, runs; static bool verbose, apple;
static void say(const std::string &name, long wrong, long of, const std::string &more = "") {
    runs++; if (wrong || !of) bad++;
    printf("%-66s %s %ld of %ld%s%s\n", name.c_str(), wrong || !of ? "WRONG" : "ok   ", wrong, of, more.empty() ? "" : "  ", more.c_str());
}
static void note(const char *what, bool yes) { printf("note: %s: %s\n", what, yes ? "yes" : "no"); }
static id<MTLBuffer> B(size_t n) { id<MTLBuffer> b = [dev newBufferWithLength:n options:MTLResourceStorageModeShared]; memset(b.contents, 0, n); return b; }
static bool done(id<MTLCommandBuffer> cb) {
    [cb commit]; [cb waitUntilCompleted]; if (!cb.error) return true;
    bad++; printf("RUN %s\n", cb.error.localizedDescription.UTF8String); return false;
}
static const char *kSource = R"(#include <metal_stdlib>
#include <metal_command_buffer>
using namespace metal;
kernel void put(device uint *o [[buffer(0)]], constant uint &v [[buffer(1)]], uint i [[thread_position_in_grid]]) { o[i] += v * 1000 + i + 1; }
kernel void mix3(device uint *o [[buffer(0)]], constant uint &v [[buffer(1)]], uint i [[thread_position_in_grid]]) { o[i] = o[i] * 3 + v; }
kernel void sums(device uint *o [[buffer(0)]], constant uint &v [[buffer(1)]], threadgroup uint *t [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]], uint n [[threads_per_threadgroup]]) {
    t[l] = i * v; threadgroup_barrier(mem_flags::mem_threadgroup); uint s = 0; for (uint k = 0; k < n; k++) s += t[k]; o[i] = s; }
struct Cell { uint at, value; };
struct Out { float4 p [[position]]; uint a [[flat]]; uint b [[flat]]; };
static float4 corner(uint at, uint c) { float2 k = float2(c == 1 || c == 2 || c == 4, c == 2 || c == 4 || c == 5); float2 p = (float2(at % 8, at / 8) + k) / 4 - 1; return float4(p.x, -p.y, 0.5, 1); }
vertex Out cells(uint v [[vertex_id]], uint i [[instance_id]], constant Cell *c [[buffer(0)]]) { Out o; o.p = corner(c[i].at, v % 6); o.a = c[i].value; o.b = v / 6; return o; }
fragment uint4 one(Out in [[stage_in]], constant uint &f [[buffer(1)]]) { return uint4(in.a, in.b, f, 1); }
fragment uint4 two(Out in [[stage_in]], constant uint &f [[buffer(1)]]) { return uint4(in.a, in.b, f, 2); }
struct In { float2 p [[attribute(0)]]; uint v [[attribute(1)]]; };
vertex Out fed(In in [[stage_in]]) { Out o; o.p = float4(in.p, 0.5, 1); o.a = in.v; o.b = 7; return o; }

struct Icb { command_buffer c; };
struct Do { uint kind, primitive, count, first, instances; int base; uint instance; uint pad; }; // kind 0: reset, 1: draw, 2: 16-bit indices, 3: 32-bit, 4: leave alone
kernel void encode(constant Icb &b [[buffer(0)]], constant Do *d [[buffer(1)]], device ushort *i16 [[buffer(2)]], device uint *i32 [[buffer(3)]], constant uint2 &to [[buffer(4)]], uint i [[thread_position_in_grid]]) {
    render_command r(b.c, to.x + i); Do x = d[i]; primitive_type t = primitive_type(x.primitive);
    if (x.kind == 0) r.reset(); else if (x.kind == 1) r.draw_primitives(t, x.first, x.count, x.instances, x.instance);
    else if (x.kind == 2) r.draw_indexed_primitives(t, x.count, i16 + x.first, x.instances, x.base, x.instance); else if (x.kind == 3) r.draw_indexed_primitives(t, x.count, i32 + x.first, x.instances, x.base, x.instance); }
kernel void cull(constant Icb &b [[buffer(0)]], device ushort *i16 [[buffer(2)]], constant uint2 &to [[buffer(4)]], device atomic_uint *n [[buffer(5)]], uint i [[thread_position_in_grid]]) { // only every third, one behind the other
    if (i % 3) return; uint at = atomic_fetch_add_explicit(n, 1u, memory_order_relaxed); render_command r(b.c, at); r.draw_indexed_primitives(primitive_type::triangle, 6u, i16, 1u, 0, i); }
vertex Out plainfed(In in [[stage_in]]) { Out o; o.p = float4(in.p, 0.5, 1); o.a = in.v; o.b = 9; return o; }
struct Mark { uint at, value; };
vertex Out based(uint v [[vertex_id]], uint i [[instance_id]], uint bv [[base_vertex]], uint bi [[base_instance]], constant Cell *c [[buffer(0)]]) { Out o; o.p = corner(c[i].at, v % 6); o.a = bv * 100 + bi; o.b = v * 100 + i; o.b = (v / 6) * 100 + i; return o; }
)";
static id<MTLLibrary> lib; static id<MTLComputePipelineState> kPut, kMix, kSums; static id<MTLRenderPipelineState> rOne, rTwo, rFed, rBased; static id<MTLComputePipelineState> kEncode, kCull;
static id<MTLComputePipelineState> kernel(NSString *name) {
    MTLComputePipelineDescriptor *d = [MTLComputePipelineDescriptor new]; d.computeFunction = [lib newFunctionWithName:name]; d.supportIndirectCommandBuffers = YES; NSError *e = nil;
    id<MTLComputePipelineState> p = [dev newComputePipelineStateWithDescriptor:d options:0 reflection:nil error:&e]; if (!p) { bad++; printf("PIPELINE %s: %s\n", name.UTF8String, e.localizedDescription.UTF8String); } return p;
}
static id<MTLRenderPipelineState> drawing(NSString *vs, NSString *fs, bool stage) {
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new]; d.vertexFunction = [lib newFunctionWithName:vs]; d.fragmentFunction = [lib newFunctionWithName:fs];
    d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Uint; d.supportIndirectCommandBuffers = YES;
    if (stage) { MTLVertexDescriptor *v = [MTLVertexDescriptor new]; v.attributes[0].format = MTLVertexFormatFloat2; v.attributes[0].bufferIndex = 2; v.attributes[1].format = MTLVertexFormatUInt; v.attributes[1].offset = 8; v.attributes[1].bufferIndex = 2; v.layouts[2].stride = 12; d.vertexDescriptor = v; }
    NSError *e = nil; id<MTLRenderPipelineState> p = [dev newRenderPipelineStateWithDescriptor:d error:&e]; if (!p) { bad++; printf("PIPELINE %s: %s\n", vs.UTF8String, e.localizedDescription.UTF8String); } return p;
}
static bool build() { if (lib) return true; NSError *e = nil; 
#ifdef DRY
    lib = gfx_library(dev, &e);
#else
    lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e];
#endif
     if (!lib) { bad++; printf("BUILD %.900s\n", e.localizedDescription.UTF8String); return false; }
    kPut = kernel(@"put"); kMix = kernel(@"mix3"); kSums = kernel(@"sums"); rOne = drawing(@"cells", @"one", false); rTwo = drawing(@"cells", @"two", false); rFed = drawing(@"fed", @"one", true); return kPut && kMix && kSums && rOne && rTwo && rFed; }
static MTLIndirectCommandBufferDescriptor *shape(MTLIndirectCommandType t, bool pipeline, bool buffers) { // true: inherited
    MTLIndirectCommandBufferDescriptor *d = [MTLIndirectCommandBufferDescriptor new]; d.commandTypes = t; d.inheritPipelineState = pipeline; d.inheritBuffers = buffers; d.maxVertexBufferBindCount = 4; d.maxFragmentBufferBindCount = 4; d.maxKernelBufferBindCount = 4; return d; }
static id<MTLIndirectCommandBuffer> make(MTLIndirectCommandBufferDescriptor *d, NSUInteger n) { id<MTLIndirectCommandBuffer> i = [dev newIndirectCommandBufferWithDescriptor:d maxCommandCount:n options:MTLResourceStorageModeShared]; if (!i || i.size != n) { bad++; puts("ICB not created, or of another size"); return nil; } return i; }
static const MTLIndirectCommandType kGroups = MTLIndirectCommandTypeConcurrentDispatch, kThreads = MTLIndirectCommandTypeConcurrentDispatchThreads;

// ---------------------------------------------------------------- compute: command k works on part k of the output, 64 numbers each
static const int kPart = 64; static id<MTLBuffer> out, val; // val: the numbers 0, 1, 2 ... 256 bytes apart
static void fresh() { out = B(64 * kPart * 4); if (!val) { val = B(64 * 256); for (U i = 0; i < 64; i++) ((U *)val.contents)[i * 64] = i; } }
static void job(id<MTLIndirectCommandBuffer> icb, int slot, int part, int value, id<MTLComputePipelineState> p, bool threads, int size) {
    id<MTLIndirectComputeCommand> c = [icb indirectComputeCommandAtIndex:slot]; if (p) [c setComputePipelineState:p];
    [c setKernelBuffer:out offset:part * kPart * 4 atIndex:0]; [c setKernelBuffer:val offset:value * 256 atIndex:1];
    if (threads) [c concurrentDispatchThreads:MTLSizeMake(size, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)]; else [c concurrentDispatchThreadgroups:MTLSizeMake(size / 16, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)];
}
typedef id<MTLComputeCommandEncoder> CE;
static bool run(std::function<void(CE)> f, std::function<void(id<MTLBlitCommandEncoder>)> before = nullptr) {
    id<MTLCommandBuffer> cb = [q commandBuffer]; if (before) { id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder]; before(b); [b endEncoding]; }
    CE e = [cb computeCommandEncoderWithDispatchType:MTLDispatchTypeConcurrent]; [e useResource:out usage:MTLResourceUsageRead | MTLResourceUsageWrite]; [e useResource:val usage:MTLResourceUsageRead]; f(e); [e endEncoding]; return done(cb);
}
static void compare(const std::string &name, std::function<U(int part, int i)> want) {
    long wrong = 0; std::string first; const U *o = (const U *)out.contents;
    for (int p = 0; p < 64; p++) for (int i = 0; i < kPart; i++) { U w = want(p, i), g = o[p * kPart + i]; if (g != w && !wrong++) { char t[120]; snprintf(t, sizeof t, "first: part %d number %d is %u, not %u", p, i, g, w); first = t; } }
    say(name, wrong, 64 * kPart, first);
}
static U puts1(int v, int i, int size) { return i < size ? U(v * 1000 + i + 1) : 0; }
static void compute() { if (!build()) return; const MTLIndirectCommandType both = kGroups | kThreads;
    fresh(); id<MTLIndirectCommandBuffer> a = make(shape(both, false, false), 32); if (!a) return;
    for (int k = 0; k < 32; k++) job(a, k, k, k + 1, k % 3 ? kPut : kMix, k & 1, k & 1 ? 37 : 48);
    auto own = [](int p, int i) -> U { if (p >= 32) return 0; int size = p & 1 ? 37 : 48; return p % 3 ? puts1(p + 1, i, size) : i < size ? U(p + 1) : 0; };
    run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 32)]; }); compare("own pipelines and buffers, threads and threadgroups", own);
    fresh(); for (int k = 0; k < 32; k++) job(a, k, k, k + 1, k % 3 ? kPut : kMix, k & 1, k & 1 ? 37 : 48);
    run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(3, 6)]; [e executeCommandsInBuffer:a withRange:NSMakeRange(31, 1)]; }); compare("ranges 3+6 and 31+1 only", [&](int p, int i) -> U { return (p >= 3 && p < 9) || p == 31 ? own(p, i) : 0; });
    fresh(); for (int k = 0; k < 8; k++) job(a, k, k, k + 1, kPut, true, 64); [[a indirectComputeCommandAtIndex:2] reset]; [a resetWithRange:NSMakeRange(5, 2)];
    run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 8)]; }); compare("reset of command 2 and of 5+2", [](int p, int i) -> U { return p < 8 && p != 2 && p != 5 && p != 6 ? puts1(p + 1, i, 64) : 0; });
    fresh(); for (int k = 0; k < 4; k++) job(a, k, k, k + 1, kPut, true, 64); run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 4)]; }); job(a, 1, 9, 20, kPut, true, 64);
    run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(1, 1)]; }); compare("encoded again after use", [](int p, int i) -> U { return p < 4 ? puts1(p + 1, i, 64) : p == 9 ? puts1(20, i, 64) : 0; });
    // One after the other: o = o * 3 + k. Without the barrier the order is open.
    fresh(); for (int k = 0; k < 12; k++) { job(a, k, 0, k + 1, kMix, true, 64); [[a indirectComputeCommandAtIndex:k] setBarrier]; }
    U chain = 0; for (int k = 0; k < 12; k++) chain = chain * 3 + k + 1; run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 12)]; }); compare("12 commands in a chain with barriers", [&](int p, int) -> U { return p ? 0 : chain; });
    // Inherited
    id<MTLIndirectCommandBuffer> b = make(shape(both, true, false), 8), c = make(shape(both, false, true), 8), d = make(shape(both, true, true), 8); if (!b || !c || !d) return;
    fresh(); for (int k = 0; k < 8; k++) job(b, k, k, k + 1, nil, true, 40); run([&](CE e) { [e setComputePipelineState:kPut]; [e executeCommandsInBuffer:b withRange:NSMakeRange(0, 8)]; }); compare("inherited pipeline", [](int p, int i) -> U { return p < 8 ? puts1(p + 1, i, 40) : 0; });
    fresh(); [[c indirectComputeCommandAtIndex:0] setComputePipelineState:kPut]; [[c indirectComputeCommandAtIndex:0] concurrentDispatchThreads:MTLSizeMake(64, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)];
    run([&](CE e) { [e setBuffer:out offset:kPart * 4 * 5 atIndex:0]; [e setBuffer:val offset:256 * 9 atIndex:1]; [e executeCommandsInBuffer:c withRange:NSMakeRange(0, 1)]; }); compare("inherited buffers", [](int p, int i) -> U { return p == 5 ? puts1(9, i, 64) : 0; });
    fresh(); [[d indirectComputeCommandAtIndex:0] concurrentDispatchThreadgroups:MTLSizeMake(3, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)];
    run([&](CE e) { [e setComputePipelineState:kPut]; for (int p = 0; p < 6; p++) { [e setBuffer:out offset:kPart * 4 * p atIndex:0]; [e setBuffer:val offset:256 * (p + 2) atIndex:1]; [e executeCommandsInBuffer:d withRange:NSMakeRange(0, 1)]; } });
    compare("both inherited, executed 6 times with other buffers", [](int p, int i) -> U { return p < 6 ? puts1(p + 2, i, 48) : 0; });
    fresh(); for (int k = 0; k < 4; k++) { job(a, k, k, k + 1, kSums, false, 64); [[a indirectComputeCommandAtIndex:k] clearBarrier]; [[a indirectComputeCommandAtIndex:k] setThreadgroupMemoryLength:64 atIndex:0]; }
    run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 4)]; }); compare("threadgroup memory of the command", [](int p, int i) -> U { U s = 0; for (int k = i & ~15; k <= (i | 15); k++) s += k * (p + 1); return p < 4 ? s : 0; });
    // Commands of a blit encoder, in the same command buffer
    id<MTLIndirectCommandBuffer> s = make(shape(both, false, false), 16), t = make(shape(both, false, false), 16); if (!s || !t) return;
    fresh(); for (int k = 0; k < 16; k++) { job(s, k, k, k + 1, kPut, true, 64); job(t, k, k + 16, k + 1, kPut, true, 64); }
    run([&](CE e) { [e executeCommandsInBuffer:t withRange:NSMakeRange(0, 16)]; }, [&](id<MTLBlitCommandEncoder> x) { [x copyIndirectCommandBuffer:s sourceRange:NSMakeRange(2, 5) destination:t destinationIndex:8]; [x resetCommandsInBuffer:t withRange:NSMakeRange(14, 2)]; [x optimizeIndirectCommandBuffer:t withRange:NSMakeRange(0, 16)]; });
    compare("copy 2+5 to 8, reset 14+2, optimize", [](int p, int i) -> U { if (p >= 2 && p < 7) return puts1(p + 1, i, 64); int k = p - 16; return k >= 0 && k < 16 && !(k >= 8 && k < 13) && k < 14 ? puts1(k + 1, i, 64) : 0; });
    fresh(); run([&](CE e) { [e setComputePipelineState:kPut]; [e setBuffer:out offset:0 atIndex:0]; [e setBuffer:val offset:256 atIndex:1]; [e executeCommandsInBuffer:make(shape(both, false, false), 4) withRange:NSMakeRange(0, 4)]; [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 0)];
        [e dispatchThreads:MTLSizeMake(64, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)]; }); compare("empty commands and empty range do nothing", [](int p, int i) -> U { return p ? 0 : puts1(1, i, 64); });
    // Is the encoder's own state there afterwards? Not documented: shown, and asked only of our driver, which promises it.
    fresh(); job(s, 0, 3, 4, kMix, true, 64); run([&](CE e) { [e setComputePipelineState:kPut]; [e setBuffer:out offset:0 atIndex:0]; [e setBuffer:val offset:256 atIndex:1]; [e executeCommandsInBuffer:s withRange:NSMakeRange(0, 1)]; [e dispatchThreads:MTLSizeMake(64, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)]; });
    bool kept = true; for (int i = 0; i < 64; i++) kept &= ((U *)out.contents)[i] == puts1(1, i, 64); note("compute encoder keeps pipeline and buffers after execution", kept); if (!apple) compare("state of the encoder afterwards", [](int p, int i) -> U { return p == 0 ? puts1(1, i, 64) : p == 3 ? 4 : 0; });
}

// ---------------------------------------------------------------- render: 64 x 64 pixels in 8 x 8 places; a pixel holds value, vertex / 6, number of the fragment buffer, function
typedef id<MTLRenderCommandEncoder> RE; struct Px { U v[4]; bool operator==(const Px &o) const { return !memcmp(v, o.v, 16); } };
static id<MTLTexture> target; static id<MTLBuffer> cells, feed, index16, index32; static const U kClear = 99;
static void scene() { if (cells) return; MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Uint width:64 height:64 mipmapped:NO]; t.usage = MTLTextureUsageRenderTarget; t.storageMode = MTLStorageModePrivate; target = [dev newTextureWithDescriptor:t];
    fresh(); cells = B(64 * 256); for (U i = 0; i < 64; i++) for (U k = 0; k < 32; k++) { U *c = (U *)((char *)cells.contents + i * 256) + k * 2; c[0] = (i + k) % 64; c[1] = i * 100 + k; } // 256 bytes for each i: 32 places from i on
    index16 = B(4096); index32 = B(4096); for (U i = 0; i < 600; i++) { ((uint16_t *)index16.contents)[i] = i; ((U *)index32.contents)[i] = i; }
    feed = B(64 * 256); for (U i = 0; i < 64; i++) for (int v = 0; v < 6; v++) { char *p = (char *)feed.contents + i * 256 + v * 12; float x = (i % 8 + (v == 1 || v == 2 || v == 4)) / 4.f - 1, y = 1 - (i / 8 + (v == 2 || v == 4 || v == 5)) / 4.f; memcpy(p, &x, 4); memcpy(p + 4, &y, 4); U n = i + 5000; memcpy(p + 8, &n, 4); } }
static void uses(RE e) { [e useResources:(const id<MTLResource>[]){cells, val, feed, index16, index32} count:5 usage:MTLResourceUsageRead stages:MTLRenderStageVertex | MTLRenderStageFragment]; }
static std::vector<Px> picture(std::function<void(RE)> f, bool parallel = false, std::function<void(id<MTLBlitCommandEncoder>)> before = nullptr) {
    id<MTLCommandBuffer> cb = [q commandBuffer]; if (before) { id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder]; before(b); [b endEncoding]; }
    MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor new]; p.colorAttachments[0].texture = target; p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].storeAction = MTLStoreActionStore; p.colorAttachments[0].clearColor = MTLClearColorMake(kClear, 0, 0, 0);
    if (parallel) { id<MTLParallelRenderCommandEncoder> pe = [cb parallelRenderCommandEncoderWithDescriptor:p]; RE a = [pe renderCommandEncoder], b = [pe renderCommandEncoder]; uses(b); [b setRenderPipelineState:rTwo]; [b setVertexBuffer:cells offset:63 * 256 atIndex:0]; [b setFragmentBuffer:val offset:256 atIndex:1]; [b drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6]; [b endEncoding]; uses(a); f(a); [a endEncoding]; [pe endEncoding]; }
    else { RE e = [cb renderCommandEncoderWithDescriptor:p]; uses(e); f(e); [e endEncoding]; }
    id<MTLBuffer> back = B(64 * 64 * 16); id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder]; [b copyFromTexture:target sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(64, 64, 1) toBuffer:back destinationOffset:0 destinationBytesPerRow:1024 destinationBytesPerImage:65536]; [b endEncoding];
    std::vector<Px> r(4096); if (done(cb)) memcpy(r.data(), back.contents, 65536); return r;
}
static void look(const std::string &name, const std::vector<Px> &got, std::function<Px(int place)> want) {
    long wrong = 0; std::string first; for (int i = 0; i < 4096; i++) { int place = i / 64 / 8 * 8 + i % 64 / 8; Px w = want(place); if (!(got[i] == w) && !wrong++) { char t[200]; const U *g = got[i].v; snprintf(t, sizeof t, "first: place %d is %u %u %u %u, not %u %u %u %u", place, g[0], g[1], g[2], g[3], w.v[0], w.v[1], w.v[2], w.v[3]); first = t; } } say(name, wrong, 4096, first); }
static const Px kNone = {{kClear, 0, 0, 0}}; static const MTLIndirectCommandType kDraw = MTLIndirectCommandTypeDraw, kIndexed = MTLIndirectCommandTypeDrawIndexed; static const MTLPrimitiveType kTri = MTLPrimitiveTypeTriangle;
static void mark(id<MTLIndirectCommandBuffer> i, int slot, int place, int number, id<MTLRenderPipelineState> p) { // one place
    id<MTLIndirectRenderCommand> c = [i indirectRenderCommandAtIndex:slot]; if (p) [c setRenderPipelineState:p]; [c setVertexBuffer:cells offset:place * 256 atIndex:0]; [c setFragmentBuffer:val offset:number * 256 atIndex:1]; [c drawPrimitives:kTri vertexStart:0 vertexCount:6 instanceCount:1 baseInstance:0]; }
static Px at(int place, int number, int function) { return {{U(place * 100), 0, U(number), U(function)}}; }
static void render() { if (!build()) return; scene();
    id<MTLIndirectCommandBuffer> a = make(shape(kDraw | kIndexed, false, false), 64); if (!a) return; for (int k = 0; k < 64; k++) mark(a, k, k, 63 - k, k % 3 ? rOne : rTwo);
    auto full = [](int p) { return at(p, 63 - p, p % 3 ? 1 : 2); };
    look("own pipelines and buffers, 64 commands", picture([&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 64)]; }), full);
    look("ranges 5+7 and 40+20", picture([&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(5, 7)]; [e executeCommandsInBuffer:a withRange:NSMakeRange(40, 20)]; }), [&](int p) { return (p >= 5 && p < 12) || (p >= 40 && p < 60) ? full(p) : kNone; });
    look("in a parallel encoder", picture([&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 60)]; }, true), [&](int p) { return p < 60 ? full(p) : p == 63 ? at(63, 1, 2) : kNone; });
    [[a indirectRenderCommandAtIndex:9] reset]; [a resetWithRange:NSMakeRange(30, 10)]; look("reset of command 9 and of 30+10", picture([&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 64)]; }), [&](int p) { return p == 9 || (p >= 30 && p < 40) ? kNone : full(p); });
    for (int k = 0; k < 20; k++) mark(a, k, 10, k, k & 1 ? rOne : rTwo); look("20 commands on the same place: the last one counts", picture([&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 20)]; }), [&](int p) { return p == 10 ? at(10, 19, 1) : kNone; });
    // Instances, first vertex, indices with offset and base vertex
    [a resetWithRange:NSMakeRange(0, 64)]; for (int k = 0; k < 4; k++) mark(a, k, 0, k + 1, rOne); id<MTLIndirectRenderCommand> c = [a indirectRenderCommandAtIndex:0]; [c drawPrimitives:kTri vertexStart:18 vertexCount:6 instanceCount:4 baseInstance:3];
    [[a indirectRenderCommandAtIndex:1] drawIndexedPrimitives:kTri indexCount:6 indexType:MTLIndexTypeUInt16 indexBuffer:index16 indexBufferOffset:24 instanceCount:3 baseVertex:0 baseInstance:10];
    [[a indirectRenderCommandAtIndex:2] drawIndexedPrimitives:kTri indexCount:6 indexType:MTLIndexTypeUInt32 indexBuffer:index32 indexBufferOffset:72 instanceCount:2 baseVertex:12 baseInstance:16];
    [[a indirectRenderCommandAtIndex:3] drawIndexedPrimitives:kTri indexCount:6 indexType:MTLIndexTypeUInt32 indexBuffer:index32 indexBufferOffset:72 instanceCount:1 baseVertex:-12 baseInstance:20];
    look("instances, first vertex, indices, base vertex and instance", picture([&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 4)]; }), [](int p) -> Px { U u = p; if (p >= 3 && p < 7) return {{u, 3, 1, 1}}; if (p >= 10 && p < 13) return {{u, 2, 2, 1}}; if (p == 16 || p == 17) return {{u, 5, 3, 1}}; if (p == 20) return {{u, 1, 4, 1}}; return kNone; });
    // Inherited
    id<MTLIndirectCommandBuffer> b = make(shape(kDraw, true, false), 16), d = make(shape(kDraw, false, true), 4), f = make(shape(kDraw, true, true), 4), g = make(shape(kDraw, false, false), 16); if (!b || !d || !f || !g) return;
    for (int k = 0; k < 16; k++) mark(b, k, k * 2, k, nil); look("inherited pipeline", picture([&](RE e) { [e setRenderPipelineState:rTwo]; [e executeCommandsInBuffer:b withRange:NSMakeRange(0, 16)]; }), [](int p) { return p < 32 && !(p & 1) ? at(p, p / 2, 2) : kNone; });
    [[d indirectRenderCommandAtIndex:0] setRenderPipelineState:rOne]; [[d indirectRenderCommandAtIndex:0] drawPrimitives:kTri vertexStart:0 vertexCount:6 instanceCount:5 baseInstance:0]; [[f indirectRenderCommandAtIndex:0] drawPrimitives:kTri vertexStart:6 vertexCount:6 instanceCount:1 baseInstance:0];
    look("inherited buffers", picture([&](RE e) { [e setVertexBuffer:cells offset:20 * 256 atIndex:0]; [e setFragmentBuffer:val offset:7 * 256 atIndex:1]; [e executeCommandsInBuffer:d withRange:NSMakeRange(0, 1)]; }), [](int p) -> Px { return p >= 20 && p < 25 ? Px{{U(2000 + p - 20), 0, 7, 1}} : kNone; });
    look("both inherited, executed 8 times with other buffers", picture([&](RE e) { [e setRenderPipelineState:rOne]; for (int k = 0; k < 8; k++) { [e setVertexBuffer:cells offset:k * 7 * 256 atIndex:0]; [e setFragmentBuffer:val offset:k * 256 atIndex:1]; [e executeCommandsInBuffer:f withRange:NSMakeRange(0, 1)]; } }), [](int p) -> Px { return p % 7 == 0 && p < 56 ? Px{{U(p * 100), 1, U(p / 7), 1}} : kNone; });
    // Vertex attributes
    for (int k = 0; k < 16; k++) { id<MTLIndirectRenderCommand> r = [g indirectRenderCommandAtIndex:k]; [r setRenderPipelineState:rFed]; [r setVertexBuffer:feed offset:(k * 3) * 256 atIndex:2]; [r setFragmentBuffer:val offset:k * 256 atIndex:1]; [r drawPrimitives:kTri vertexStart:0 vertexCount:6 instanceCount:1 baseInstance:0]; }
    look("vertex attributes from the command's buffer", picture([&](RE e) { [e executeCommandsInBuffer:g withRange:NSMakeRange(0, 16)]; }), [](int p) -> Px { return p % 3 == 0 && p < 48 ? Px{{U(p + 5000), 7, U(p / 3), 1}} : kNone; });
    // Commands of a blit encoder
    id<MTLIndirectCommandBuffer> s = make(shape(kDraw, false, false), 16); if (!s) return; for (int k = 0; k < 16; k++) { mark(s, k, k, k, rOne); mark(g, k, k + 32, k, rTwo); }
    look("copy 2+5 to 8, reset 14+2, optimize", picture([&](RE e) { [e executeCommandsInBuffer:g withRange:NSMakeRange(0, 16)]; }, false, [&](id<MTLBlitCommandEncoder> x) { [x copyIndirectCommandBuffer:s sourceRange:NSMakeRange(2, 5) destination:g destinationIndex:8]; [x resetCommandsInBuffer:g withRange:NSMakeRange(14, 2)]; [x optimizeIndirectCommandBuffer:g withRange:NSMakeRange(0, 16)]; }),
        [](int p) { if (p >= 2 && p < 7) return at(p, p, 1); int k = p - 32; return k >= 0 && k < 14 && !(k >= 8 && k < 13) ? at(p, k, 2) : kNone; });
    // Ordinary draws before, between and after, each with its whole state
    auto plain = [](RE e, int place) { [e setRenderPipelineState:rTwo]; [e setVertexBuffer:cells offset:place * 256 atIndex:0]; [e setFragmentBuffer:val offset:50 * 256 atIndex:1]; [e drawPrimitives:kTri vertexStart:0 vertexCount:6]; };
    look("between ordinary draws", picture([&](RE e) { plain(e, 60); [e executeCommandsInBuffer:s withRange:NSMakeRange(0, 4)]; plain(e, 61); [e executeCommandsInBuffer:s withRange:NSMakeRange(8, 4)]; plain(e, 62); }), [](int p) { return p >= 60 && p < 63 ? at(p, 50, 2) : p < 4 || (p >= 8 && p < 12) ? at(p, p, 1) : kNone; });
    // Is the encoder's own state there afterwards?
    auto after = picture([&](RE e) { [e setRenderPipelineState:rTwo]; [e setVertexBuffer:cells offset:60 * 256 atIndex:0]; [e setFragmentBuffer:val offset:50 * 256 atIndex:1]; [e executeCommandsInBuffer:s withRange:NSMakeRange(0, 4)]; [e drawPrimitives:kTri vertexStart:0 vertexCount:6]; });
    auto keeps = [](int p) { return p == 60 ? at(p, 50, 2) : p < 4 ? at(p, p, 1) : kNone; }; note("render encoder keeps pipeline and buffers after execution", after[60 / 8 * 8 * 64 + 60 % 8 * 8] == keeps(60)); if (!apple) look("state of the encoder afterwards", after, keeps);
}

// ---------------------------------------------------------------- ranges read from a buffer, some of them written by the GPU just before
static void ranges() { if (!apple) { puts("note: not supported by our driver for dispatches and for draws with a pipeline of their own; part errors asks for the error"); say("ranges", 0, 1); return; } if (!build()) return; scene(); id<MTLBuffer> r = B(4096); auto set = [&](int i, U from, U n) { ((U *)r.contents)[i * 2] = from; ((U *)r.contents)[i * 2 + 1] = n; };
    set(0, 0, 32); set(1, 3, 6); set(2, 31, 1); set(3, 4, 0); id<MTLIndirectCommandBuffer> a = make(shape(kThreads, false, false), 32), s = make(shape(kDraw, false, false), 32); if (!a || !s) return;
    auto jobs = [&] { fresh(); for (int k = 0; k < 32; k++) job(a, k, k, k + 1, kPut, true, 64); }; for (int k = 0; k < 32; k++) mark(s, k, k, k, k & 1 ? rOne : rTwo);
    const struct { int from, n; } want[4] = {{0, 32}, {3, 6}, {31, 1}, {4, 0}};
    for (int t = 0; t < 4; t++) { std::string n = " range " + std::to_string(want[t].from) + "+" + std::to_string(want[t].n) + " from a buffer"; auto in = [=](int p) { return p >= want[t].from && p < want[t].from + want[t].n; };
        jobs(); run([&](CE e) { [e executeCommandsInBuffer:a indirectBuffer:r indirectBufferOffset:t * 8]; }); compare("compute:" + n, [&](int p, int i) -> U { return in(p) ? puts1(p + 1, i, 64) : 0; });
        look("render:" + n, picture([&](RE e) { [e executeCommandsInBuffer:s indirectBuffer:r indirectBufferOffset:t * 8]; }), [&](int p) { return in(p) ? at(p, p, p & 1 ? 1 : 2) : kNone; }); }
    // The range comes from a blit copy in the same command buffer
    id<MTLBuffer> w = B(256); jobs(); run([&](CE e) { [e executeCommandsInBuffer:a indirectBuffer:w indirectBufferOffset:16]; }, [&](id<MTLBlitCommandEncoder> x) { [x copyFromBuffer:r sourceOffset:8 toBuffer:w destinationOffset:16 size:8]; }); compare("compute: range written by the GPU before", [](int p, int i) -> U { return p >= 3 && p < 9 ? puts1(p + 1, i, 64) : 0; });
    memset(w.contents, 0, 256); look("render: range written by the GPU before", picture([&](RE e) { [e executeCommandsInBuffer:s indirectBuffer:w indirectBufferOffset:16]; }, false, [&](id<MTLBlitCommandEncoder> x) { [x copyFromBuffer:r sourceOffset:8 toBuffer:w destinationOffset:16 size:8]; }), [](int p) { return p >= 3 && p < 9 ? at(p, p, p & 1 ? 1 : 2) : kNone; });
}

// ---------------------------------------------------------------- commands encoded by a shader; pipeline and buffers are the encoder's
struct Do { U kind, primitive, count, first, instances; int base; U instance, pad; };
static id<MTLBuffer> handle(id<MTLIndirectCommandBuffer> i, bool encoder) { id<MTLBuffer> b = B(64); if (encoder) { id<MTLArgumentEncoder> a = [[lib newFunctionWithName:@"encode"] newArgumentEncoderWithBufferIndex:0]; if (!a) { bad++; puts("WRONG: no argument encoder for a structure with a command buffer"); return b; } if (a.encodedLength > 64) { bad++; puts("argument encoder: more than 64 bytes"); return b; } [a setArgumentBuffer:b offset:0]; [a setIndirectCommandBuffer:i atIndex:0]; } else { MTLResourceID r = i.gpuResourceID; memcpy(b.contents, &r, 8); } return b; }
static void encode(id<MTLCommandBuffer> cb, id<MTLIndirectCommandBuffer> i, id<MTLBuffer> h, const std::vector<Do> &d, U to = 0) { CE e = [cb computeCommandEncoder]; [e setComputePipelineState:kEncode]; [e useResource:i usage:MTLResourceUsageWrite]; [e setBuffer:h offset:0 atIndex:0]; [e setBytes:d.data() length:d.size() * sizeof(Do) atIndex:1]; [e setBuffer:index16 offset:0 atIndex:2]; [e setBuffer:index32 offset:0 atIndex:3]; U t[2] = {to, 0}; [e setBytes:t length:8 atIndex:4]; [e dispatchThreads:MTLSizeMake(d.size(), 1, 1) threadsPerThreadgroup:MTLSizeMake(8, 1, 1)]; [e endEncoding]; }
static id<MTLBuffer> places; // place i has the number i
static std::vector<Px> shown(std::function<void(id<MTLCommandBuffer>)> before, std::function<void(RE)> f) { id<MTLCommandBuffer> cb = [q commandBuffer]; if (before) before(cb);
    MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor new]; p.colorAttachments[0].texture = target; p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].storeAction = MTLStoreActionStore; p.colorAttachments[0].clearColor = MTLClearColorMake(kClear, 0, 0, 0);
    RE e = [cb renderCommandEncoderWithDescriptor:p]; uses(e); [e setRenderPipelineState:rOne]; [e setVertexBuffer:places offset:0 atIndex:0]; [e setFragmentBuffer:val offset:7 * 256 atIndex:1]; f(e); [e endEncoding];
    id<MTLBuffer> back = B(64 * 64 * 16); id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder]; [b copyFromTexture:target sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(64, 64, 1) toBuffer:back destinationOffset:0 destinationBytesPerRow:1024 destinationBytesPerImage:65536]; [b endEncoding]; std::vector<Px> r(4096); if (done(cb)) memcpy(r.data(), back.contents, 65536); return r; }
static bool ready() { if (!build()) return false; scene(); if (!kEncode) { places = B(64 * 8); for (U i = 0; i < 128; i++) ((U *)places.contents)[i] = i / 2; kEncode = kernel(@"encode"); kCull = kernel(@"cull"); rBased = drawing(@"based", @"one", false); } return kEncode && kCull && rBased; }
static Px cell(U i, U b) { return {{i, b, 7, 1}}; } // instance i of the first list: place i, value i
// Which half is at fault? 1. words: what the shader writes against what the CPU writes for the same draws; nothing is drawn. 2. bycpu: the CPU's packets are called.
// 3. apart: the shader's packets are called in another command buffer after everything has finished. 4. first: both in one command buffer.
static const std::vector<Do> kTwelve = {{2, 3, 6, 0, 1, 0, 0}, {2, 3, 6, 6, 3, 5, 9}, {3, 3, 12, 3, 2, -7, 1}, {1, 3, 6, 30, 4, 0, 11}, {2, 4, 5, 1, 1, 0, 2}, {3, 4, 5, 1, 1, 0, 2}, {1, 4, 5, 1, 1, 0, 2}, {2, 1, 4, 0, 1, 0, 0}, {2, 2, 4, 0, 1, 0, 0}, {2, 0, 4, 0, 1, 0, 0}, {0}, {2, 3, 6, 0, 0, 0, 3}};
static void bycpu(id<MTLIndirectCommandBuffer> i, const std::vector<Do> &d) { for (size_t k = 0; k < d.size(); k++) { id<MTLIndirectRenderCommand> c = [i indirectRenderCommandAtIndex:k]; const Do &x = d[k]; if (x.kind == 0) [c reset]; else if (x.kind == 1) [c drawPrimitives:(MTLPrimitiveType)x.primitive vertexStart:x.first vertexCount:x.count instanceCount:x.instances baseInstance:x.instance];
    else { const bool w = x.kind == 3; [c drawIndexedPrimitives:(MTLPrimitiveType)x.primitive indexCount:x.count indexType:w ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16 indexBuffer:w ? index32 : index16 indexBufferOffset:x.first * (w ? 4 : 2) instanceCount:x.instances baseVertex:x.base baseInstance:x.instance]; } } }
static void words() { if (!ready()) return; if (apple) { puts("note: nothing to ask of Apple's own driver"); say("words", 0, 1); return; } const U n = (U)kTwelve.size(); id<MTLIndirectCommandBuffer> a = make(shape(kDraw | kIndexed, true, true), n), c = make(shape(kDraw | kIndexed, true, true), n); if (!a || !c) return;
    handle(c, false); bycpu(c, kTwelve); const U *w = (const U *)((id<MTLBuffer>)a).contents, *want = (const U *)((id<MTLBuffer>)c).contents; // in our driver it is a buffer: 64 words, then 32 for each command
    for (bool encoder : {false, true}) { auto h = handle(a, encoder); [a resetWithRange:NSMakeRange(0, n)]; id<MTLCommandBuffer> cb = [q commandBuffer]; encode(cb, a, h, kTwelve); done(cb); long wrong = 0; printf("handle by %s: %llx, header %u %u\n", encoder ? "argument encoder" : "gpuResourceID", *(unsigned long long *)h.contents, w[0], w[1]);
        for (U k = 0; k < n; k++) for (U j = 0; j < 32; j++) { const U s = w[64 + 32 * k + j], e = want[64 + 32 * k + j]; if (j && (want[64 + 32 * k] == 0x7010001f)) continue; if (s != e && wrong++ < 40) printf("  command %u word %2u: shader %08x cpu %08x\n", k, j, s, e); if (!k && !encoder && j < 28) printf("%s%08x%s", j ? " " : "  command 0: ", s, j == 27 ? "\n" : ""); }
        say(encoder ? "words of 12 commands, argument encoder" : "words of 12 commands, gpuResourceID", wrong, n * 32); } }
static Px nine(int p) { return p == 9 ? Px{{9, 0, 7, 1}} : kNone; }
static void cpucall() { if (!ready()) return; id<MTLIndirectCommandBuffer> a = make(shape(kIndexed, true, true), 1); if (!a) return; handle(a, false); bycpu(a, {{2, 3, 6, 0, 1, 0, 9}}); look("one draw, packets written by the CPU", shown(nullptr, [&](RE e) { [e useResource:a usage:MTLResourceUsageRead stages:MTLRenderStageVertex]; [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; }), nine); }
static void apart() { if (!ready()) return; for (bool encoder : {false, true}) { id<MTLIndirectCommandBuffer> a = make(shape(kIndexed, true, true), 1); if (!a) return; auto h = handle(a, encoder); id<MTLCommandBuffer> cb = [q commandBuffer]; encode(cb, a, h, {{2, 3, 6, 0, 1, 0, 9}}); done(cb);
    look(encoder ? "one draw, encoded and finished before, argument encoder" : "one draw, encoded and finished before, gpuResourceID", shown(nullptr, [&](RE e) { [e useResource:a usage:MTLResourceUsageRead stages:MTLRenderStageVertex]; [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; }), nine); } }
static void first() { if (!ready()) return; id<MTLIndirectCommandBuffer> a = make(shape(kIndexed, true, true), 1); if (!a) return; auto h = handle(a, true); // the smallest there is: one draw
    look("one draw, 16-bit indices, encoded by a shader", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, {{2, 3, 6, 0, 1, 0, 9}}); }, [&](RE e) { [e useResource:a usage:MTLResourceUsageRead stages:MTLRenderStageVertex]; [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; }), [](int p) { return p == 9 ? cell(9, 0) : kNone; }); }
static void shader() { if (!ready()) return; id<MTLIndirectCommandBuffer> a = make(shape(kDraw | kIndexed, true, true), 40); if (!a) return; auto h = handle(a, true), h2 = handle(a, false); auto all = [&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 40)]; };
    // Every kind of draw. Instance i of the list stands on place i.
    std::vector<Do> d(40); for (U k = 0; k < 40; k++) d[k] = {0, 3, 6, 0, 1, 0, k, 0}; const U T = 3, S = 4;
    d[0] = {2, T, 6, 0, 3, 0, 1}; d[1] = {2, T, 6, 12, 1, 0, 5}; d[2] = {3, T, 6, 18, 2, 6, 8}; d[3] = {3, T, 6, 30, 1, -12, 12}; d[4] = {1, T, 6, 24, 2, 0, 14}; d[5] = {2, T, 0, 0, 1, 0, 17}; d[6] = {2, T, 6, 0, 0, 0, 18}; d[7] = {2, S, 3, 0, 1, 0, 19}; d[8] = {1, T, 12, 0, 1, 0, 20}; d[31] = {2, T, 6, 6, 1, 6, 31};
    auto want = [](int p) -> Px { if (p >= 1 && p < 4) return cell(p, 0); if (p == 5) return cell(5, 2); if (p == 8 || p == 9) return cell(p, 4); if (p == 12) return cell(12, 3); if (p == 14 || p == 15) return cell(p, 4); if (p == 20) return cell(20, 1); if (p == 31) return cell(31, 2); return kNone; };
    auto skip = [](std::vector<Px> v) { for (int i = 0; i < 4096; i++) if (i / 64 / 8 * 8 + i % 64 / 8 == 19) v[i] = kNone; return v; }; // the half square of the strip: looked at apart
    auto got = shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, d); }, all); look("40 commands: indices 16 and 32, offsets, base vertex, instances, none", skip(got), want); long half = 0; for (int i = 0; i < 4096; i++) if (i / 64 / 8 * 8 + i % 64 / 8 == 19) half += got[i] == cell(19, 0); say("triangle strip covers half a place", half < 24 || half > 40, 1, std::to_string(half) + " of 64 pixels");
    look("again, other command buffer, nothing encoded", skip(shown(nullptr, all)), want);
    look("handle from gpuResourceID, only commands 0 to 3 written again", skip(shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h2, {{0}, {2, T, 6, 0, 1, 0, 40}, {4}, {0}}); }, all)), [&](int p) { return p == 40 ? cell(40, 0) : p < 4 || p == 5 || p == 12 ? kNone : want(p); });
    look("range 8+24 of it", skip(shown(nullptr, [&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(8, 24)]; })), [](int p) { return p == 20 ? cell(20, 1) : p == 31 ? cell(31, 2) : kNone; });
    // Order: all on one place, the last one counts
    for (U k = 0; k < 40; k++) d[k] = {2, T, 6, k * 6, 1, 0, 33}; look("40 on one place: the last one counts", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, d); }, all), [](int p) { return p == 33 ? cell(33, 39) : kNone; });
    // The pipeline changes, the commands stay
    for (U k = 0; k < 40; k++) d[k] = {k & 1 ? 2u : 1u, T, 6, 6, 1, k & 1 ? 6 : 0, k}; auto twice = shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, d); }, [&](RE e) { [e setRenderPipelineState:rBased]; [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 20)]; [e setRenderPipelineState:rTwo]; [e setFragmentBuffer:val offset:3 * 256 atIndex:1]; [e executeCommandsInBuffer:a withRange:NSMakeRange(20, 20)]; });
    look("base_vertex, base_instance, and another pipeline for the rest", twice, [](int p) -> Px { if (p < 20) return {{U(600 + p), U((p & 1 ? 2 : 1) * 100 + p), 7, 1}}; return p < 40 ? Px{{U(p), U(p & 1 ? 2 : 1), 3, 2}} : kNone; });
    look("vertex function without vertex or instance number", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, {{1, T, 6, 0, 1, 0, 0}}); }, [&](RE e) { [e setRenderPipelineState:rFed]; [e setVertexBuffer:feed offset:44 * 256 atIndex:2]; [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; [e drawPrimitives:kTri vertexStart:0 vertexCount:6]; }), [](int p) -> Px { return p == 44 ? Px{{5044, 7, 7, 1}} : kNone; });
    // Between ordinary draws, whose own indices and restart must stay as they are
    for (U k = 0; k < 40; k++) d[k] = {k % 2 + 2, T, 6, 0, 1, 0, k}; auto one = [](RE e, int place) { [e drawIndexedPrimitives:kTri indexCount:6 indexType:MTLIndexTypeUInt16 indexBuffer:index16 indexBufferOffset:0 instanceCount:1 baseVertex:0 baseInstance:place]; };
    look("between ordinary draws", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, d); }, [&](RE e) { one(e, 50); [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 10)]; one(e, 51); [e executeCommandsInBuffer:a withRange:NSMakeRange(20, 10)]; one(e, 52); }), [](int p) { return p < 10 || (p >= 20 && p < 30) || (p >= 50 && p < 53) ? cell(p, 0) : kNone; });
    // Reset by a blit encoder, then some are written again: how programs do it for each picture
    for (int f = 0; f < 3; f++) look("picture " + std::to_string(f) + ": reset, encode some, draw", shown([&](id<MTLCommandBuffer> cb) { id<MTLBlitCommandEncoder> x = [cb blitCommandEncoder]; [x resetCommandsInBuffer:a withRange:NSMakeRange(0, 40)]; [x endEncoding]; id<MTLBuffer> n = B(4); U t[2] = {0, 0};
        CE e = [cb computeCommandEncoder]; [e setComputePipelineState:kCull]; [e useResource:a usage:MTLResourceUsageWrite]; [e setBuffer:h offset:0 atIndex:0]; [e setBuffer:index16 offset:0 atIndex:2]; [e setBytes:t length:8 atIndex:4]; [e setBuffer:n offset:0 atIndex:5]; [e dispatchThreads:MTLSizeMake(20 + f * 10, 1, 1) threadsPerThreadgroup:MTLSizeMake(8, 1, 1)]; [e endEncoding];
        x = [cb blitCommandEncoder]; [x optimizeIndirectCommandBuffer:a withRange:NSMakeRange(0, 40)]; [x endEncoding]; }, all), [=](int p) { return p % 3 == 0 && p < 20 + f * 10 ? cell(p, 0) : kNone; });
    // A copy, and commands of the CPU in the same command buffer
    id<MTLIndirectCommandBuffer> c = make(shape(kDraw | kIndexed, true, true), 40); if (!c) return; for (U k = 0; k < 40; k++) d[k] = {2, T, 6, 0, 1, 0, k}; look("copy 4+6 to another at 1", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, d); id<MTLBlitCommandEncoder> x = [cb blitCommandEncoder]; [x copyIndirectCommandBuffer:a sourceRange:NSMakeRange(4, 6) destination:c destinationIndex:1]; [x endEncoding]; }, [&](RE e) { [e executeCommandsInBuffer:c withRange:NSMakeRange(0, 40)]; }), [](int p) { return p >= 4 && p < 10 ? cell(p, 0) : kNone; });
    [a resetWithRange:NSMakeRange(0, 40)]; [[a indirectRenderCommandAtIndex:3] drawIndexedPrimitives:kTri indexCount:6 indexType:MTLIndexTypeUInt16 indexBuffer:index16 indexBufferOffset:0 instanceCount:2 baseVertex:12 baseInstance:22]; [[a indirectRenderCommandAtIndex:4] drawPrimitives:kTri vertexStart:6 vertexCount:6 instanceCount:1 baseInstance:27];
    look("the CPU encodes into the same command buffer", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, {{2, T, 6, 0, 1, 0, 60}}, 10); }, all), [](int p) { return p == 22 || p == 23 ? cell(p, 2) : p == 27 ? cell(27, 1) : p == 60 ? cell(60, 0) : kNone; }); }
static void many() { if (!ready()) return; const int N = 20000; id<MTLIndirectCommandBuffer> a = make(shape(kIndexed, true, true), N); if (!a) return; auto h = handle(a, false); id<MTLBuffer> n = B(4); U t[2] = {0, 0}; // more than one call holds; most of them draw outside the list
    std::vector<Do> d(4000); auto got = shown([&](id<MTLCommandBuffer> cb) { for (int part = 0; part < N; part += 4000) { for (int k = 0; k < 4000; k++) d[k] = {2, 3, 6, U((part + k) % 90) * 6, 1, 0, U((part + k) % 32)}; id<MTLBuffer> b = [dev newBufferWithBytes:d.data() length:4000 * sizeof(Do) options:0]; U to[2] = {U(part), 0};
        CE e = [cb computeCommandEncoder]; [e setComputePipelineState:kEncode]; [e useResource:a usage:MTLResourceUsageWrite]; [e setBuffer:h offset:0 atIndex:0]; [e setBuffer:b offset:0 atIndex:1]; [e setBuffer:index16 offset:0 atIndex:2]; [e setBuffer:index32 offset:0 atIndex:3]; [e setBytes:to length:8 atIndex:4]; [e dispatchThreads:MTLSizeMake(4000, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)]; [e endEncoding]; } }, [&](RE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, N)]; });
    (void)n; (void)t; look("20000 draws: the last on each of 32 places counts", got, [=](int p) { if (p >= 32) return kNone; int last = (N - 1) / 32 * 32 + p; if (last >= N) last -= 32; return cell(p, last % 90); }); }
static void gpurange() { if (!ready()) return; id<MTLIndirectCommandBuffer> a = make(shape(kIndexed, true, true), 32); if (!a) return; auto h = handle(a, true); id<MTLBuffer> r = B(64), w = B(64); const U v[] = {0, 32, 3, 6, 31, 1, 4, 0, 0, 1}; memcpy(r.contents, v, sizeof v); std::vector<Do> d; for (U k = 0; k < 32; k++) d.push_back({2, 3, 6, 0, 1, 0, k});
    for (int t = 0; t < 5; t++) look("encoded by a shader, range " + std::to_string(v[t * 2]) + "+" + std::to_string(v[t * 2 + 1]) + " from a buffer", shown([&](id<MTLCommandBuffer> cb) { encode(cb, a, h, d); }, [&](RE e) { [e executeCommandsInBuffer:a indirectBuffer:r indirectBufferOffset:t * 8]; }), [&](int p) { return U(p) >= v[t * 2] && U(p) < v[t * 2] + v[t * 2 + 1] ? cell(p, 0) : kNone; });
    look("two ranges in one pass, the second written by the GPU before", shown([&](id<MTLCommandBuffer> cb) { id<MTLBlitCommandEncoder> x = [cb blitCommandEncoder]; [x copyFromBuffer:r sourceOffset:16 toBuffer:w destinationOffset:8 size:8]; [x endEncoding]; }, [&](RE e) { [e executeCommandsInBuffer:a indirectBuffer:r indirectBufferOffset:8]; [e executeCommandsInBuffer:a indirectBuffer:w indirectBufferOffset:8]; }), [](int p) { return (p >= 3 && p < 9) || p == 31 ? cell(p, 0) : kNone; }); }

// Many commands and a range from a buffer. All paint place 31, but for some at the borders of the range and of the pieces of 16384, which have a place and a number of their own.
static void many_ranged(U N) { if (!ready()) return; id<MTLIndirectCommandBuffer> a = make(shape(kIndexed, true, true), N); if (!a) return; auto h = handle(a, true); const Do plain = {2, 3, 6, 50 * 6, 1, 0, 31};
    { std::vector<Do> d(N, plain); id<MTLBuffer> b = [dev newBufferWithBytes:d.data() length:N * sizeof(Do) options:0]; id<MTLCommandBuffer> cb = [q commandBuffer]; U to[2] = {0, 0}; CE e = [cb computeCommandEncoder]; [e setComputePipelineState:kEncode]; [e useResource:a usage:MTLResourceUsageWrite]; [e setBuffer:h offset:0 atIndex:0]; [e setBuffer:b offset:0 atIndex:1]; [e setBuffer:index16 offset:0 atIndex:2]; [e setBuffer:index32 offset:0 atIndex:3]; [e setBytes:to length:8 atIndex:4]; [e dispatchThreads:MTLSizeMake(N, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)]; [e endEncoding]; if (!done(cb)) return; }
    struct Range { U from, n; }; auto test = [&](const std::string &name, std::vector<Range> ranges, bool bygpu) { std::vector<U> at; auto mark = [&](long long k) { if (k >= 0 && k < N && at.size() < 31 && std::find(at.begin(), at.end(), U(k)) == at.end()) at.push_back(U(k)); };
        for (auto &x : ranges) { const long long L = x.from, E = L + x.n; if (ranges.size() > 1) { mark(L); mark(E - 1); mark(E); continue; } for (long long k : {L - 1, L, L + 1, E - 2, E - 1, E, E + 1, 0ll, (long long)N - 1}) mark(k); for (long long k = 16384; k <= 65536; k += 16384) { mark(L + k - 1); mark(L + k); } mark((L + E) / 2); }
        auto in = [&](U k) { for (auto &x : ranges) if (k >= x.from && k - x.from < x.n) return true; return false; }; bool rest = false; for (auto &x : ranges) { U own = 0; for (U k : at) own += k >= x.from && k - x.from < x.n; rest |= x.from < N && std::min(x.n, N - x.from) > own; }
        id<MTLBuffer> r = [dev newBufferWithBytes:ranges.data() length:ranges.size() * 8 options:0], w = B(ranges.size() * 8 + 8); const double t = CFAbsoluteTimeGetCurrent();
        auto got = shown([&](id<MTLCommandBuffer> cb) { for (U j = 0; j < at.size(); j++) encode(cb, a, h, {{2, 3, 6, (j + 1) * 6, 1, 0, j}}, at[j]); if (bygpu) { id<MTLBlitCommandEncoder> x = [cb blitCommandEncoder]; [x copyFromBuffer:r sourceOffset:0 toBuffer:w destinationOffset:8 size:ranges.size() * 8]; [x endEncoding]; } }, [&](RE e) { for (size_t k = 0; k < ranges.size(); k++) [e executeCommandsInBuffer:a indirectBuffer:bygpu ? w : r indirectBufferOffset:k * 8 + (bygpu ? 8 : 0)]; });
        look(std::to_string(N) + " commands, " + name, got, [&](int p) { return p == 31 ? (rest ? cell(31, 50) : kNone) : U(p) < at.size() && in(at[p]) ? cell(p, p + 1) : kNone; }); if (verbose) printf("   %.1f ms\n", (CFAbsoluteTimeGetCurrent() - t) * 1e3);
        id<MTLCommandBuffer> cb = [q commandBuffer]; for (U k : at) encode(cb, a, h, {plain}, k); done(cb); };
    test("range 777+0", {{777, 0}}, false); test("range 5+1", {{5, 1}}, false); test("range 0+100", {{0, 100}}, false); test("range 1+16384", {{1, 16384}}, false); test("range 3+16385", {{3, 16385}}, false); test("range 12345+20000", {{12345, 20000}}, false); test("the last one", {{N - 1, 1}}, false); test("from the middle to the end", {{N / 2 + 1, N - N / 2 - 1}}, false); test("all", {{0, N}}, false); test("range 4321+30000, written by the GPU before", {{4321, 30000}}, true);
    std::vector<Range> eight; for (U k = 0; k < 8; k++) eight.push_back({k * (N / 8) + 10, N / 8 - 20 * (k & 1)}); test("eight ranges in one pass", eight, true);
    if (!apple) { test("beyond the end", {{N - 10, 4000000000u}}, false); test("begins beyond the end", {{4000000000u, 5}}, false); test("begins at the end", {{N, 7}}, false); } }
static void range50k() { many_ranged(50000); }
static void range200k() { many_ranged(200000); }

// ---------------------------------------------------------------- answers without the switch; errors
// The driver reads the switch once, so the answer with 0 comes from this program started again.
static void off() { if (apple) { puts("note: nothing to ask of Apple's own driver"); say("off", 0, 1); return; } const char *name = "NATIVE_METAL_INDIRECT_COMMANDS", *e = getenv(name);
    const bool made = [dev newIndirectCommandBufferWithDescriptor:shape(kDraw, true, true) maxCommandCount:4 options:0] != nil; if (e && !atoi(e)) { say("switch 0: not created", made, 1); return; }
    say(e ? "switch on: created" : "no switch: created", !made, 1); const std::string old = e ? e : ""; char path[4096]; uint32_t size = sizeof path; pid_t child = 0; int status = -1; fflush(stdout); setenv(name, "0", 1);
    if (!_NSGetExecutablePath(path, &size)) { char *args[] = {path, (char *)"-v", (char *)"off", nullptr}; if (!posix_spawn(&child, path, nullptr, nullptr, args, *_NSGetEnviron()) && waitpid(child, &status, 0) != child) status = -1; }
    if (e) setenv(name, old.c_str(), 1); else unsetenv(name); say("switch 0, in a process of its own", status != 0, 1); }
static void errors() { if (apple) { puts("note: nothing to ask of Apple's own driver"); say("errors", 0, 1); return; } if (!build()) return; scene();
    auto fails = [](const char *name, std::function<void(CE)> f, std::function<void()> then = nullptr) { fresh(); id<MTLCommandBuffer> cb = [q commandBuffer]; CE e = [cb computeCommandEncoder]; f(e); [e endEncoding]; if (then) then(); [cb commit]; [cb waitUntilCompleted]; say(name, cb.error == nil, 1, cb.error ? cb.error.localizedDescription.UTF8String : "no error"); };
    say("draw and dispatch in one: refused", [dev newIndirectCommandBufferWithDescriptor:shape(kDraw | kThreads, false, false) maxCommandCount:4 options:0] != nil, 1); say("mesh commands: refused", [dev newIndirectCommandBufferWithDescriptor:shape(MTLIndirectCommandTypeDrawMeshThreads, false, false) maxCommandCount:4 options:0] != nil, 1);
    fresh(); id<MTLIndirectCommandBuffer> a = make(shape(kThreads, false, false), 4), s = make(shape(kDraw, false, false), 4); if (!a || !s) return; job(a, 0, 0, 1, kPut, true, 64); mark(s, 0, 0, 0, rOne);
    fails("changed between execution and commit", [&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; }, [&] { job(a, 0, 0, 2, kPut, true, 64); });
    fails("range beyond the end", [&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(2, 3)]; }); fails("draws in a compute encoder", [&](CE e) { [e executeCommandsInBuffer:s withRange:NSMakeRange(0, 1)]; });
    [a resetWithRange:NSMakeRange(0, 4)]; [[a indirectComputeCommandAtIndex:0] concurrentDispatchThreads:MTLSizeMake(64, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)]; fails("command without a pipeline", [&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; });
    id<MTLBuffer> r = B(64); ((U *)r.contents)[1] = 1; fails("dispatches, range from a buffer", [&](CE e) { [e executeCommandsInBuffer:a indirectBuffer:r indirectBufferOffset:0]; });
    auto refused = [](const char *name, std::function<void(RE)> f) { id<MTLCommandBuffer> cb = [q commandBuffer]; MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor new]; p.colorAttachments[0].texture = target; p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].storeAction = MTLStoreActionStore; RE e = [cb renderCommandEncoderWithDescriptor:p]; f(e); [e endEncoding]; [cb commit]; [cb waitUntilCompleted]; say(name, cb.error == nil, 1, cb.error ? cb.error.localizedDescription.UTF8String : "no error"); };
    refused("draws with a pipeline of their own, range from a buffer", [&](RE e) { [e executeCommandsInBuffer:s indirectBuffer:r indirectBufferOffset:0]; });
    fresh(); job(a, 0, 0, 1, kPut, true, 64); run([&](CE e) { [e executeCommandsInBuffer:a withRange:NSMakeRange(0, 1)]; }); compare("and afterwards all is well", [](int p, int i) -> U { return p ? 0 : puts1(1, i, 64); });
}
#ifdef DRY
#define MTLCreateSystemDefaultDevice nm_v2_create_host_test_device
#define main icb_main
#endif
int main(int argc, char **argv) { @autoreleasepool { std::string only; for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) verbose = true; else only = argv[i];
    dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT no Metal device"); return 2; } q = [dev newCommandQueue]; apple = [dev supportsFamily:MTLGPUFamilyApple7]; printf("%s\n", dev.name.UTF8String); setvbuf(stdout, nullptr, _IOLBF, 0);
    const struct { const char *name; void (*f)(); } all[] = {{"off", off}, {"compute", compute}, {"render", render}, {"ranges", ranges}, {"errors", errors}, {"words", words}, {"cpucall", cpucall}, {"apart", apart}, {"first", first}, {"shader", shader}, {"many", many}, {"gpurange", gpurange}, {"range50k", range50k}, {"range200k", range200k}};
    for (auto &x : all) if (only.empty() || only == x.name) { printf("-- %s\n", x.name); @autoreleasepool { x.f(); } }
    printf("RESULT %s: %d of %d checks wrong\n", bad || !runs ? "WRONG" : "ok", bad, runs); return bad || !runs; } }
