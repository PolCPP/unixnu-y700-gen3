// SPDX-License-Identifier: MIT
// block.mm - explicit image blocks in ordinary compute functions (patch 0050), in groups of several sizes; every value is calculated here, too.
//   ./block [-v]     exit code 0 if all is right
#import <Metal/Metal.h>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
typedef uint32_t U;
static const char *kSource = R"(#include <metal_stdlib>
using namespace metal;
struct P { half4 a; float z; uint n; rgba8unorm<half4> c; short2 s; };
struct Small { half v; };
// Each thread writes its pixel, looks at its neighbours after a barrier and changes its own; everything goes out by hand.
kernel void neighbours(imageblock<P> b, device float *o [[buffer(0)]], ushort2 p [[thread_position_in_threadgroup]], uint2 g [[thread_position_in_grid]], uint2 n [[threads_per_grid]], ushort2 tg [[threads_per_threadgroup]], threadgroup uint *t [[threadgroup(0)]], uint i [[thread_index_in_threadgroup]]) {
  threadgroup_imageblock P *q = b.data(p); q->a = half4(g.x, g.y, 1, 2); q->z = g.x * 0.5f + g.y; q->n = g.x ^ (g.y << 8); q->c = half4(p.x / 16.0h, p.y / 16.0h, 0.25h, 1); q->s = short2(-short(g.x), g.y); t[i] = g.x * 3 + g.y;
  threadgroup_barrier(mem_flags::mem_threadgroup_imageblock | mem_flags::mem_threadgroup);
  ushort2 r = ushort2(p.x + 1 < tg.x ? p.x + 1 : 0, p.y + 1 < tg.y ? p.y + 1 : 0); threadgroup_imageblock const P *k = b.data(r); P w = *k; const half4 c = k->c;
  device float *to = o + (g.y * n.x + g.x) * 16; to[0] = w.a.x; to[1] = w.a.y; to[2] = w.a.w; to[3] = w.z; to[4] = w.n; to[5] = c.x; to[6] = c.y; to[7] = c.z; to[8] = w.s.x; to[9] = w.s.y; to[10] = t[r.y * tg.x + r.x]; to[11] = b.get_width(); to[12] = b.get_height(); to[13] = 11; to[14] = 1; to[15] = 1;
}
// Slices into textures: whole, a part, with halves, one number, integers.
kernel void slices(imageblock<P> b, texture2d<half, access::write> w [[texture(0)]], texture2d<float, access::write> z [[texture(1)]], texture2d<uint, access::write> n [[texture(2)]], texture2d_array<int, access::write> s [[texture(3)]], ushort2 p [[thread_position_in_threadgroup]], uint2 g [[thread_position_in_grid]], uint2 tg [[threadgroup_position_in_grid]], uint i [[thread_index_in_threadgroup]]) {
  threadgroup_imageblock P *q = b.data(p); q->a = half4(g.x, g.y, p.x, p.y) / 64; q->z = g.x * 100.0f + g.y; q->n = g.x * 1000 + g.y; q->s = short2(-short(g.x), short(g.y) - 40);
  threadgroup_barrier(mem_flags::mem_threadgroup_imageblock); if (i) return;
  const uint2 at = tg * uint2(b.get_width(), b.get_height()); w.write(b.slice(b.data(ushort2(0))->a), at); z.write(b.slice(b.data(ushort2(0))->z, ushort2(5, 3)), at);
  n.write(b.slice(b.data(ushort2(0))->n), at); s.write(b.slice(b.data(ushort2(0))->s), at, 1);
}
// Outside the block nothing may be harmed; writes with a mask; atomics are not possible in it.
kernel void outside(imageblock<Small> b, device float *o [[buffer(0)]], ushort2 p [[thread_position_in_threadgroup]], uint2 g [[thread_position_in_grid]], uint2 n [[threads_per_grid]]) {
  Small s; s.v = g.x + g.y * 0.25h; *b.data(p) = s; threadgroup_barrier(mem_flags::mem_threadgroup_imageblock);
  s.v = 1000; if (p.y & 1) *b.data(ushort2(p.x + b.get_width(), p.y)) = s; b.write(s, p, ushort(0)); if (p.x & 1) b.write(s, p, ushort(1)); threadgroup_barrier(mem_flags::mem_threadgroup_imageblock);
  o[g.y * n.x + g.x] = b.data(p)->v; }
// The pointer chosen while the program runs, and kept in a loop.
kernel void chosen(imageblock<P> b, device float *o [[buffer(0)]], constant uint &k [[buffer(1)]], ushort2 p [[thread_position_in_threadgroup]], uint2 g [[thread_position_in_grid]], uint2 n [[threads_per_grid]], ushort2 tg [[threads_per_threadgroup]]) {
  threadgroup_imageblock P *q = b.data(p); q->z = g.x + g.y * 1000; q->a.x = 5; threadgroup_barrier(mem_flags::mem_threadgroup_imageblock);
  float sum = 0; threadgroup_imageblock const P *r = (g.x + k) & 1 ? b.data(p) : b.data(ushort2(tg.x - 1 - p.x, p.y)); for (ushort i = 0; i < 4 + k; i++) { sum += r->z * (i + 1); r = (g.y + i) & 1 ? b.data(ushort2((p.x + i) % tg.x, p.y)) : r; } o[g.y * n.x + g.x] = sum; }
)";
static id<MTLDevice> dev; static id<MTLLibrary> lib; static id<MTLCommandQueue> q; static bool talk; static int bad, all;
static const char *part = ""; // KEEP=folder: what came out, for tools/nirsim.h
static void check(const char *name, const float *got, U n, std::function<float(U)> right, float off = 0) { all++; if (getenv("KEEP")) { std::string f = std::string(getenv("KEEP")) + "/" + part + "-" + name + ".f32"; for (char &c : f) if (c == ' ') c = '_'; if (FILE *o = fopen(f.c_str(), "w")) { fwrite(got, 4, n, o); fclose(o); } } U wrong = 0, told = 0; for (U i = 0; i < n; i++) { const float w = right(i); if (!(fabsf(got[i] - w) <= off + fabsf(w) * 1e-6f)) { wrong++; if (talk && told++ < 6) printf("    %u: %g, right %g\n", i, got[i], w); } } bad += wrong != 0; printf("%-46s %s %6u of %u\n", name, wrong ? "WRONG" : " ok  ", wrong, n); }
static id<MTLTexture> tex(MTLPixelFormat f, U w, U h, U layers = 0) { MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:w height:h mipmapped:NO]; if (layers) { t.textureType = MTLTextureType2DArray; t.arrayLength = layers; } t.storageMode = MTLStorageModePrivate; t.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite; return [dev newTextureWithDescriptor:t]; }
static id<MTLComputePipelineState> pipe(NSString *f) { NSError *e = nil; id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:f] error:&e]; if (!p) { printf("PIPELINE %s: %s\n", f.UTF8String, e.localizedDescription.UTF8String); bad++; } return p; }
static bool run(id<MTLCommandBuffer> cb, const char *what) { [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s: %s\n", what, cb.error.localizedDescription.UTF8String); bad++; } return !cb.error; }
static void size(U w, U h, U bw, U bh) { const U W = w * 5, H = h * 3; char n[96], pt[64]; snprintf(pt, sizeof pt, "%ux%u_%ux%u", w, h, bw, bh); part = pt; printf("-- groups of %u x %u, blocks of %u x %u\n", w, h, bw, bh); const MTLSize grid = MTLSizeMake(W, H, 1), group = MTLSizeMake(w, h, 1);
    auto begin = [&](id<MTLCommandBuffer> cb, id<MTLComputePipelineState> p) { id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder]; [e setComputePipelineState:p]; [e setImageblockWidth:bw height:bh]; return e; };
    if (id<MTLComputePipelineState> p = pipe(@"neighbours"); p && ([p imageblockMemoryLengthForDimensions:MTLSizeMake(bw, bh, 1)]) <= 32768 - w * h * 4) { id<MTLBuffer> o = [dev newBufferWithLength:W * H * 64 options:0]; id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> e = begin(cb, p); [e setBuffer:o offset:0 atIndex:0]; [e setThreadgroupMemoryLength:(w * h * 4 + 15) & ~15u atIndex:0]; [e dispatchThreads:grid threadsPerThreadgroup:group]; [e endEncoding];
        if (run(cb, "neighbours")) { snprintf(n, sizeof n, "neighbours"); check(n, (const float *)o.contents, W * H * 16, [&](U i) -> float { const U k = i % 16, g = i / 16, gx = g % W, gy = g / W, x = gx / w * w + (gx + 1) % w, y = gy / h * h + (gy + 1) % h; switch (k) { case 0: return x; case 1: return y; case 2: return 2; case 3: return x * 0.5f + y; case 4: return x ^ (y << 8); case 5: return std::min(1.0f, x % w / 16.0f); case 6: return std::min(1.0f, y % h / 16.0f); case 7: return 0.25f; case 8: return -(float)x; case 9: return y; case 10: return x * 3 + y; case 11: return bw; case 12: return bh; case 13: return 11; default: return 1; } }, 0.0021f); } }
    if (bw == w && bh == h) if (id<MTLComputePipelineState> p = pipe(@"slices")) { id<MTLTexture> t[4] = {tex(MTLPixelFormatRGBA16Float, W, H), tex(MTLPixelFormatR32Float, W, H), tex(MTLPixelFormatR32Uint, W, H), tex(MTLPixelFormatRG32Sint, W, H, 2)}; const U bytes[4] = {8, 4, 4, 8}; id<MTLBuffer> o = [dev newBufferWithLength:W * H * 32 options:0]; memset(o.contents, 0, o.length); id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLBlitCommandEncoder> z = [cb blitCommandEncoder]; for (int i = 0; i < 4; i++) [z copyFromBuffer:o sourceOffset:0 sourceBytesPerRow:W * bytes[i] sourceBytesPerImage:0 sourceSize:grid toTexture:t[i] destinationSlice:i == 3 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)]; [z endEncoding];
        id<MTLComputeCommandEncoder> e = begin(cb, p); for (int i = 0; i < 4; i++) [e setTexture:t[i] atIndex:i]; [e dispatchThreads:grid threadsPerThreadgroup:group]; [e endEncoding]; U at[4], sum = 0; z = [cb blitCommandEncoder]; for (int i = 0; i < 4; i++) { at[i] = sum; [z copyFromTexture:t[i] sourceSlice:i == 3 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:grid toBuffer:o destinationOffset:sum destinationBytesPerRow:W * bytes[i] destinationBytesPerImage:0]; sum += W * H * bytes[i]; } [z endEncoding];
        if (run(cb, "slices")) { const char *c = (const char *)o.contents; std::vector<float> f(W * H * 4); const __fp16 *a = (const __fp16 *)c; for (U i = 0; i < W * H * 4; i++) f[i] = a[i]; auto inside = [&](U g, U lx, U ly) { return g % W % w < lx && g / W % h < ly; };
            check("slice of halves", f.data(), W * H * 4, [&](U i) -> float { const U g = i / 4, x = g % W, y = g / W; const U v[4] = {x, y, x % w, y % h}; return inside(g, bw, bh) ? v[i % 4] / 64.0f : 0; }, 0.0011f);
            check("slice of numbers, 5 x 3 of it", (const float *)(c + at[1]), W * H, [&](U g) -> float { return inside(g, 5, 3) ? g % W * 100.0f + g / W : 0; });
            const U *u = (const U *)(c + at[2]); for (U i = 0; i < W * H; i++) f[i] = u[i]; check("slice of integers", f.data(), W * H, [&](U g) -> float { return inside(g, bw, bh) ? g % W * 1000 + g / W : 0; });
            const int *s = (const int *)(c + at[3]); for (U i = 0; i < W * H * 2; i++) f[i] = s[i]; check("slice of signed integers into a layer", f.data(), W * H * 2, [&](U i) -> float { const U g = i / 2; return !inside(g, bw, bh) ? 0 : i & 1 ? (float)(g / W) - 40 : -(float)(g % W); }); } }
    if (bw == w && bh == h) { if (id<MTLComputePipelineState> p = pipe(@"outside")) { id<MTLBuffer> o = [dev newBufferWithLength:W * H * 4 options:0]; id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> e = begin(cb, p); [e setBuffer:o offset:0 atIndex:0]; [e dispatchThreads:grid threadsPerThreadgroup:group]; [e endEncoding]; if (run(cb, "outside")) check("writes outside and with a mask", (const float *)o.contents, W * H, [&](U g) -> float { return g % W % w & 1 ? 1000 : g % W + g / W * 0.25f; }, 0.5f * 0.0625f); }
        if (id<MTLComputePipelineState> p = pipe(@"chosen")) for (U k = 0; k < 2; k++) { id<MTLBuffer> o = [dev newBufferWithLength:W * H * 4 options:0]; id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> e = begin(cb, p); [e setBuffer:o offset:0 atIndex:0]; [e setBytes:&k length:4 atIndex:1]; [e dispatchThreads:grid threadsPerThreadgroup:group]; [e endEncoding];
            if (run(cb, "chosen")) check(k ? "pointers chosen 1" : "pointers chosen 0", (const float *)o.contents, W * H, [&](U g) -> float { const U x = g % W, y = g / W, px = x % w, left = x - px; U at = (x + k) & 1 ? px : w - 1 - px; float sum = 0; for (U i = 0; i < 4 + k; i++) { sum += (left + at + y * 1000.0f) * (i + 1); if ((y + i) & 1) at = (px + i) % w; } return sum; }); } } }
int main(int argc, char **argv) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); talk = argc > 1 && !strcmp(argv[1], "-v"); dev = MTLCreateSystemDefaultDevice(); if (!dev) return 3; NSError *e = nil; lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; } q = [dev newCommandQueue]; printf("%s\n", dev.name.UTF8String);
    const U s[][4] = {{8, 8, 8, 8}, {16, 16, 16, 16}, {32, 16, 32, 16}, {16, 32, 16, 32}, {32, 32, 32, 32}, {8, 4, 16, 16}, {7, 5, 8, 8}}; for (auto &x : s) size(x[0], x[1], x[2], x[3]);
    printf("RESULT %s: %d of %d wrong\n", bad ? "WRONG" : "ok", bad, all); return bad ? 1 : 0; } }
