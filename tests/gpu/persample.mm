// SPDX-License-Identifier: MIT
// persample.mm - fragment functions that run once per sample (patch 0039): what each sample of a multisample texture holds afterwards, read back by a kernel, against
// the calculated value or that of the pixel. Position, depth and mask must stay those of the whole pixel.
//   ./persample [-v]     exit code 0 if all is right. On by default since patch 0083; older drivers need NATIVE_METAL_PER_SAMPLE=1
#import <Metal/Metal.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <random>
#include <string>
#include <vector>
typedef uint32_t U;
static const char *kSource = R"(#include <metal_stdlib>
using namespace metal;
struct R { float4 p [[position]]; float2 c; float2 l [[center_no_perspective]]; };
struct S { float4 p [[position]]; float2 c [[sample_perspective]]; float2 l [[sample_no_perspective]]; };
vertex R v(uint i [[vertex_id]], constant float &z [[buffer(0)]]) { float2 t[3] = {float2(-1, -1), float2(3, -1), float2(-1, 3)}; R r; r.p = float4(t[i], z + 0.1f * i, 1); r.c = t[i]; r.l = t[i]; return r; }
fragment float4 byid(R r [[stage_in]], uint s [[sample_id]]) { return float4(float(s + 1), r.p.x, r.p.y, r.p.z); }
fragment float4 byval(S r [[stage_in]]) { return float4(r.c, r.l); }
fragment float4 twoplaces(S r [[stage_in]], uint s [[sample_id]], uint m [[sample_mask]]) { return float4(r.c.x, r.p.x, float(m), float(s)); }
fragment float4 fetch(R r [[stage_in]], float4 d [[color(0)]]) { return d * 2 + float4(0, 0, 0, 1); }
fragment float4 plain(R r [[stage_in]]) { return float4(r.c, r.p.xy); }
struct M { float4 c [[color(0)]]; uint m [[sample_mask]]; };
fragment M onlyodd(R r [[stage_in]], uint s [[sample_id]]) { M o; o.c = float4(50 + s); o.m = s & 1 ? 15 : 0; return o; }
fragment float4 drops(R r [[stage_in]], uint s [[sample_id]]) { if (s == 0) discard_fragment(); return float4(70 + s); }
struct Z { float4 c [[color(0)]]; float z [[depth(any)]]; };
fragment Z depths(R r [[stage_in]], uint s [[sample_id]]) { Z o; o.c = float4(90 + s); o.z = 0.2f + 0.2f * s; return o; }
fragment float4 white(R r [[stage_in]]) { return float4(5); }
struct T { float4 p [[position]]; uint t [[flat]]; };
vertex T corner(uint i [[vertex_id]], const device float4 *c [[buffer(0)]], constant uint &n [[buffer(1)]]) { return {c[i], i / n}; }
fragment float4 whichmask(T r [[stage_in]], uint s [[sample_id]], uint m [[sample_mask]]) { return float4(float(m), float(s), r.t, 1); }
fragment float4 maskofpixel(T r [[stage_in]], uint m [[sample_mask]]) { return float4(float(m), 0, r.t, 1); }
kernel void get(texture2d_ms<float> t [[texture(0)]], device float4 *o [[buffer(0)]], uint2 at [[thread_position_in_grid]]) { const uint n = t.get_num_samples(); for (uint s = 0; s < n; ++s) o[(at.y * 64 + at.x) * 4 + s] = t.read(at, s); }
)";
static id<MTLDevice> dev; static id<MTLLibrary> lib; static id<MTLCommandQueue> q; static bool talk; static int bad, all;
static id<MTLRenderPipelineState> pipe(NSString *f, int n, bool depth) { MTLRenderPipelineDescriptor *p = [MTLRenderPipelineDescriptor new]; p.vertexFunction = [lib newFunctionWithName:@"v"]; p.fragmentFunction = [lib newFunctionWithName:f]; p.rasterSampleCount = n; p.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float; if (depth) p.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float; NSError *e = nil; id<MTLRenderPipelineState> r = [dev newRenderPipelineStateWithDescriptor:p error:&e]; if (!r) printf("PIPELINE %s: %s\n", f.UTF8String, e.localizedDescription.UTF8String); return r; }
template <class F> static void run(const char *name, int n, std::initializer_list<const char *> draws, F should) { all++; const bool depth = std::string(name).find("depth") != std::string::npos;
    MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float width:64 height:64 mipmapped:NO]; t.textureType = MTLTextureType2DMultisample; t.sampleCount = n; t.storageMode = MTLStorageModePrivate; t.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead; id<MTLTexture> c = [dev newTextureWithDescriptor:t], d = nil; if (depth) { t.pixelFormat = MTLPixelFormatDepth32Float; d = [dev newTextureWithDescriptor:t]; }
    id<MTLBuffer> o = [dev newBufferWithLength:64 * 64 * 4 * 16 options:0]; memset(o.contents, 0xff, o.length); NSError *e = nil; id<MTLComputePipelineState> get = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"get"] error:&e]; if (!get) { printf("PIPELINE get %s\n", e.localizedDescription.UTF8String); bad++; return; }
    MTLRenderPassDescriptor *r = [MTLRenderPassDescriptor renderPassDescriptor]; r.colorAttachments[0].texture = c; r.colorAttachments[0].loadAction = MTLLoadActionClear; r.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0); r.colorAttachments[0].storeAction = MTLStoreActionStore; if (depth) { r.depthAttachment.texture = d; r.depthAttachment.loadAction = MTLLoadActionClear; r.depthAttachment.clearDepth = 1; r.depthAttachment.storeAction = MTLStoreActionDontCare; }
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLRenderCommandEncoder> x = [cb renderCommandEncoderWithDescriptor:r]; if (depth) { MTLDepthStencilDescriptor *z = [MTLDepthStencilDescriptor new]; z.depthCompareFunction = MTLCompareFunctionLess; z.depthWriteEnabled = YES; [x setDepthStencilState:[dev newDepthStencilStateWithDescriptor:z]]; }
    for (const char *f : draws) { id<MTLRenderPipelineState> p = pipe(@(f), n, depth); if (!p) { [x endEncoding]; bad++; return; } const float z = depth ? 0.4f : 0.3f; [x setRenderPipelineState:p]; [x setVertexBytes:&z length:4 atIndex:0]; [x drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; } [x endEncoding];
    id<MTLComputeCommandEncoder> k = [cb computeCommandEncoder]; [k setComputePipelineState:get]; [k setTexture:c atIndex:0]; [k setBuffer:o offset:0 atIndex:0]; [k dispatchThreads:MTLSizeMake(64, 64, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)]; [k endEncoding]; [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s: %s\n", name, cb.error.localizedDescription.UTF8String); bad++; return; }
    MTLSamplePosition at[4]; [dev getDefaultSamplePositions:at count:n]; const float *g = (const float *)o.contents; U wrong = 0, told = 0; float worst = 0;
    for (int y = 0; y < 64; y++) for (int i = 0; i < 64; i++) for (int s = 0; s < n; s++) { float w[4] = {0, 0, 0, 0}; auto px = [&](double u) { return (float)(u / 32 - 1); }; should(i, y, s, px(i + at[s].x), -px(y + at[s].y), px(i + 0.5), -px(y + 0.5), w); const float *a = g + ((y * 64 + i) * 4 + s) * 4; bool no = false; for (int j = 0; j < 4; j++) { const float f = fabsf(a[j] - w[j]); if (!(f <= 2e-4f * std::max(1.0f, fabsf(w[j])))) no = true; if (f > worst) worst = f; } wrong += no; if (no && talk && told++ < 4) printf("    %d,%d sample %d: %g %g %g %g, right %g %g %g %g\n", i, y, s, a[0], a[1], a[2], a[3], w[0], w[1], w[2], w[3]); }
    bad += wrong != 0; printf("%d samples, %-46s %s %6u of %d, largest difference %.1e\n", n, name, wrong ? "WRONG" : " ok  ", wrong, 64 * 64 * n, worst); }
// Triangles or lines that do not cover each other: a sample's mask must be exactly the samples of its pixel that the same triangle covered, whatever the rule for edges is.
static void edges(const char *name, int n, const char *f, const std::vector<float> &c, bool lines) { all++; const U count = (U)(c.size() / 4), per = lines ? 2 : 3;
    MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float width:64 height:64 mipmapped:NO]; t.textureType = MTLTextureType2DMultisample; t.sampleCount = n; t.storageMode = MTLStorageModePrivate; t.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead; id<MTLTexture> x = [dev newTextureWithDescriptor:t];
    id<MTLBuffer> o = [dev newBufferWithLength:64 * 64 * 4 * 16 options:0], v = [dev newBufferWithBytes:c.data() length:c.size() * 4 options:0]; memset(o.contents, 0xff, o.length); NSError *e = nil; id<MTLComputePipelineState> get = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"get"] error:&e];
    MTLRenderPipelineDescriptor *p = [MTLRenderPipelineDescriptor new]; p.vertexFunction = [lib newFunctionWithName:@"corner"]; p.fragmentFunction = [lib newFunctionWithName:@(f)]; p.rasterSampleCount = n; p.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float; id<MTLRenderPipelineState> ps = [dev newRenderPipelineStateWithDescriptor:p error:&e]; if (!ps || !get) { printf("PIPELINE %s: %s\n", f, e.localizedDescription.UTF8String); bad++; return; }
    MTLRenderPassDescriptor *r = [MTLRenderPassDescriptor renderPassDescriptor]; r.colorAttachments[0].texture = x; r.colorAttachments[0].loadAction = MTLLoadActionClear; r.colorAttachments[0].storeAction = MTLStoreActionStore; r.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLRenderCommandEncoder> d = [cb renderCommandEncoderWithDescriptor:r]; [d setRenderPipelineState:ps]; [d setVertexBuffer:v offset:0 atIndex:0]; [d setVertexBytes:&per length:4 atIndex:1]; [d drawPrimitives:lines ? MTLPrimitiveTypeLine : MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:count]; [d endEncoding];
    id<MTLComputeCommandEncoder> k = [cb computeCommandEncoder]; [k setComputePipelineState:get]; [k setTexture:x atIndex:0]; [k setBuffer:o offset:0 atIndex:0]; [k dispatchThreads:MTLSizeMake(64, 64, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)]; [k endEncoding]; [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s: %s\n", name, cb.error.localizedDescription.UTF8String); bad++; return; }
    const float *g = (const float *)o.contents; U wrong = 0, own = 0, outside = 0, covered = 0, part = 0, told = 0;
    for (int i = 0; i < 64 * 64; i++) for (int s = 0; s < n; s++) { const float *a = g + (i * 4 + s) * 4; if (a[3] != 1) continue; covered++; U same = 0; for (int j = 0; j < n; j++) if (g[(i * 4 + j) * 4 + 3] == 1 && g[(i * 4 + j) * 4 + 2] == a[2]) same |= 1u << j; const U m = (U)a[0]; part += same != (1u << n) - 1; if (!(m >> s & 1)) own++; if (m & ~same) outside++; const bool no = m != same; wrong += no; if (no && talk && told++ < 6) printf("    %d,%d sample %d: mask %x, covered %x\n", i % 64, i / 64, s, m, same); }
    const bool fine = covered && !own && (lines ? !outside : wrong * 50 <= covered); // the chip puts corners on a grid of 1/256 pixel, so a sample that close to an edge may be counted differently
    bad += !fine; printf("%d samples, %-46s %s %6u of %u (%u in pixels covered in part), own bit missing %u, bits outside %u\n", n, name, fine ? " ok  " : "WRONG", wrong, covered, part, own, outside); }
int main(int argc, char **argv) { @autoreleasepool { talk = argc > 1 && !strcmp(argv[1], "-v"); dev = MTLCreateSystemDefaultDevice(); if (!dev) return 3; NSError *e = nil; lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; } q = [dev newCommandQueue]; printf("%s\n", dev.name.UTF8String);
    auto set = [](float *w, double a, double b, double c, double d) { w[0] = a; w[1] = b; w[2] = c; w[3] = d; };
    for (int n : {2, 4}) { if (![dev supportsTextureSampleCount:n]) { printf("%d samples: not offered\n", n); continue; }
        auto depthAt = [](float cx, float cy) { return 0.3f + 0.1f * ((cx + 1) / 4) + 0.2f * ((cy + 1) / 4); };
        run("a function without samples, as ever", n, {"plain"}, [&](int i, int y, int, float, float, float cx, float cy, float *w) { set(w, cx, cy, i + 0.5, y + 0.5); });
        run("[[sample_id]]; position of the pixel", n, {"byid"}, [&](int i, int y, int s, float, float, float cx, float cy, float *w) { set(w, s + 1, i + 0.5, y + 0.5, depthAt(cx, cy)); });
        run("[[sample_perspective]], [[sample_no_perspective]]", n, {"byval"}, [&](int, int, int, float x, float y, float, float, float *w) { set(w, x, y, x, y); });
        run("value, position, mask and number together", n, {"twoplaces"}, [&](int i, int, int s, float x, float, float, float, float *w) { set(w, x, i + 0.5, n == 2 ? 3 : 15, s); });
        run("[[color(0)]] of each sample", n, {"byid", "fetch"}, [&](int i, int y, int s, float, float, float cx, float cy, float *w) { set(w, 2 * (s + 1), 2 * i + 1, 2 * y + 1, 2 * depthAt(cx, cy) + 1); });
        run("mask written per sample", n, {"onlyodd"}, [&](int, int, int s, float, float, float, float, float *w) { const float a = s & 1 ? 50 + s : 0; set(w, a, a, a, a); });
        run("one sample discarded", n, {"drops"}, [&](int, int, int s, float, float, float, float, float *w) { const float a = s ? 70 + s : 0; set(w, a, a, a, a); });
        run("a depth of its own, then a plane between", n, {"depths", "white"}, [&](int, int, int s, float, float, float cx, float cy, float *w) { const float z = depthAt(cx, cy) + 0.1f, a = 0.2f + 0.2f * s < z ? 90 + s : 5; set(w, a, a, a, a); }); }
    std::mt19937 rnd(5); auto R = [&](double lo, double hi) { return lo + (hi - lo) * (rnd() / 4294967296.0); }; auto put = [](std::vector<float> &c, double x, double y, double w) { c.push_back((x / 32 - 1) * w); c.push_back((1 - y / 32) * w); c.push_back(0.5 * w); c.push_back(w); };
    std::vector<float> any, thin, halves, deep, line; for (int i = 0; i < 64; i++) { const double x = i % 8 * 8, y = i / 8 * 8; for (int k = 0; k < 3; k++) { put(any, x + R(0, 8), y + R(0, 8), 1); put(deep, x + R(0, 8), y + R(0, 8), R(0.2, 9)); }
        const double a = x + R(0, 8), b = y + R(0, 8), c = x + R(0, 8), d = y + R(0, 8); put(thin, a, b, 1); put(thin, c, d, 1); put(thin, std::min(c + 0.7, x + 8), d, 1); if (i % 2) { put(line, x + 1, y + 1 + i % 7, 1); put(line, x + 7, y + 7 - i % 5, 1); }
        const double u = i % 3 * 0.25, w = i % 5 * 0.125; const double q[4][2] = {{x + u, y + w}, {x + 7 + u, y + w}, {x + 7 + u, y + 7 + w}, {x + u, y + 7 + w}}; for (int k : {0, 1, 2, 0, 2, 3}) { const auto &z = q[i % 2 ? k : (k + 1) % 4]; put(halves, z[0], z[1], 1); } }
    for (int n : {2, 4}) if ([dev supportsTextureSampleCount:n]) { edges("mask at edges, once per pixel, as ever", n, "maskofpixel", any, false); edges("mask at edges, small triangles", n, "whichmask", any, false); edges("mask at edges, thin ones", n, "whichmask", thin, false); edges("mask at edges, corners of different depth", n, "whichmask", deep, false); edges("mask at edges, halves of squares on samples", n, "whichmask", halves, false); edges("mask of lines: own bit, none outside", n, "whichmask", line, true); }
    printf("RESULT %s: %d of %d wrong\n", bad ? "WRONG" : "ok", bad, all); return bad ? 1 : 0; } }
