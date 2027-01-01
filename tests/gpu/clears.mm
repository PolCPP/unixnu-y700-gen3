// SPDX-License-Identifier: MIT
// clears.mm - what a pass leaves in every format after a clear with values inside and outside the format's range. Every value is calculated. No window.
// ./clears [WORD]
#import <Metal/Metal.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>
using U = uint32_t; static id<MTLDevice> dev; static id<MTLCommandQueue> q; static id<MTLLibrary> lib; static int runs, bad;
static const char *kSource = R"(
#include <metal_stdlib>
using namespace metal;
vertex float4 corner(uint i [[vertex_id]]) { return float4(float(i & 1) - 1, i >> 1, .5, 1); }
fragment uint4 drawu() { return uint4(1, 2, 3, 1); }
fragment int4 drawi() { return int4(1, 2, 3, 1); }
fragment float4 drawf() { return float4(1, 0, 1, 1); }
kernel void msu(texture2d_ms<uint> t [[texture(0)]], device uint4 *o [[buffer(0)]], uint2 p [[thread_position_in_grid]]) { for (uint s = 0; s < 4; s++) o[(p.x + p.y * t.get_width()) * 4 + s] = t.read(p, s); }
kernel void msi(texture2d_ms<int> t [[texture(0)]], device int4 *o [[buffer(0)]], uint2 p [[thread_position_in_grid]]) { for (uint s = 0; s < 4; s++) o[(p.x + p.y * t.get_width()) * 4 + s] = t.read(p, s); }
)";
// bits per channel, channels, kind: u unsigned, i signed, n 0..1, s -1..1, f float; packed = 10/10/10/2
struct F { const char *name; MTLPixelFormat f; U bits, n; char kind; };
static const F fs[] = {{"r8u", MTLPixelFormatR8Uint, 8, 1, 'u'}, {"rg8u", MTLPixelFormatRG8Uint, 8, 2, 'u'}, {"rgba8u", MTLPixelFormatRGBA8Uint, 8, 4, 'u'}, {"r16u", MTLPixelFormatR16Uint, 16, 1, 'u'}, {"rg16u", MTLPixelFormatRG16Uint, 16, 2, 'u'}, {"rgba16u", MTLPixelFormatRGBA16Uint, 16, 4, 'u'}, {"r32u", MTLPixelFormatR32Uint, 32, 1, 'u'}, {"rg32u", MTLPixelFormatRG32Uint, 32, 2, 'u'}, {"rgba32u", MTLPixelFormatRGBA32Uint, 32, 4, 'u'},
    {"r8i", MTLPixelFormatR8Sint, 8, 1, 'i'}, {"rg8i", MTLPixelFormatRG8Sint, 8, 2, 'i'}, {"rgba8i", MTLPixelFormatRGBA8Sint, 8, 4, 'i'}, {"r16i", MTLPixelFormatR16Sint, 16, 1, 'i'}, {"rg16i", MTLPixelFormatRG16Sint, 16, 2, 'i'}, {"rgba16i", MTLPixelFormatRGBA16Sint, 16, 4, 'i'}, {"r32i", MTLPixelFormatR32Sint, 32, 1, 'i'}, {"rg32i", MTLPixelFormatRG32Sint, 32, 2, 'i'}, {"rgba32i", MTLPixelFormatRGBA32Sint, 32, 4, 'i'}, {"rgb10a2u", MTLPixelFormatRGB10A2Uint, 10, 4, 'u'},
    {"r8", MTLPixelFormatR8Unorm, 8, 1, 'n'}, {"rgba8", MTLPixelFormatRGBA8Unorm, 8, 4, 'n'}, {"rgba8s", MTLPixelFormatRGBA8Snorm, 8, 4, 's'}, {"rg16", MTLPixelFormatRG16Unorm, 16, 2, 'n'}, {"rgba16s", MTLPixelFormatRGBA16Snorm, 16, 4, 's'}, {"rgb10a2", MTLPixelFormatRGB10A2Unorm, 10, 4, 'n'}, {"rgba32f", MTLPixelFormatRGBA32Float, 32, 4, 'f'}};
static const double values[][4] = {{1, 2, 3, 1}, {-1, 130, 300, 5}, {40000, -40000, 70000, -3}, {1e12, -1e12, 255.75, 2.5}, {-128, -32768, 127, 3}, {1023, 1024, 32767, 65535}, {.25, .5, -.25, .75}};
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double want(const F &f, double v, U c) { const U bits = f.bits == 10 && c == 3 ? 2 : f.bits; const double top = std::ldexp(1, bits) - 1, half = std::ldexp(1, bits - 1) - 1;
    switch (f.kind) { case 'u': return std::trunc(clampd(v, 0, top)); case 'i': return std::trunc(clampd(v, -half - 1, half)); case 'n': return clampd(v, 0, 1) * top; case 's': return clampd(v, -1, 1) * half; default: return (float)v; } }
static double get(const F &f, const uint8_t *p, U c) { if (f.bits == 10) { U w; memcpy(&w, p, 4); return w >> (10 * c) & (c == 3 ? 3u : 1023u); } const bool sign = f.kind == 'i' || f.kind == 's'; p += c * f.bits / 8;
    if (f.kind == 'f') { float x; memcpy(&x, p, 4); return x; } U w = 0; memcpy(&w, p, f.bits / 8); return sign ? (double)((int32_t)(w << (32 - f.bits)) >> (32 - f.bits)) : (double)w; }
static id<MTLRenderPipelineState> pipe(const F &f, U samples) { MTLRenderPipelineDescriptor *p = [MTLRenderPipelineDescriptor new]; p.vertexFunction = [lib newFunctionWithName:@"corner"]; p.fragmentFunction = [lib newFunctionWithName:f.kind == 'u' ? @"drawu" : f.kind == 'i' ? @"drawi" : @"drawf"]; p.colorAttachments[0].pixelFormat = f.f; p.rasterSampleCount = samples; NSError *e = nil; id<MTLRenderPipelineState> s = [dev newRenderPipelineStateWithDescriptor:p error:&e]; if (!s) printf("PIPELINE %s: %s\n", f.name, e.localizedDescription.UTF8String); return s; }
// how: 0 clear only, 1 clear and 16 draws in the top left quarter (tiles), 2 the same with 4 samples read by a kernel (whole numbers only), 3 clear only of level 1 of a texture with levels
static void run(const F &f, int how) { static const char *hows[] = {"clear", "clear and draws", "4 samples", "level"}; const U w = how == 1 ? 1024 : 64, h = how == 1 ? 512 : 48, size = f.bits == 10 ? 4 : f.bits / 8 * f.n; long wrong = 0, of = 0; std::string first; const int nv = (int)(sizeof values / sizeof *values); const bool ms = how == 2;
    id<MTLRenderPipelineState> s = how == 1 || how == 2 ? pipe(f, ms ? 4 : 1) : nil; if ((how == 1 || how == 2) && !s) { runs++; bad++; return; } id<MTLCommandBuffer> cb = [q commandBuffer]; std::vector<id<MTLBuffer>> out;
    for (int k = 0; k < nv; k++) { const double *v = values[k]; MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f.f width:how == 3 ? w * 2 : w height:how == 3 ? h * 2 : h mipmapped:how == 3]; if (ms) { d.textureType = MTLTextureType2DMultisample; d.sampleCount = 4; } d.storageMode = MTLStorageModePrivate; d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead; id<MTLTexture> t = [dev newTextureWithDescriptor:d];
        MTLRenderPassDescriptor *r = [MTLRenderPassDescriptor new]; r.colorAttachments[0].texture = t; r.colorAttachments[0].level = how == 3; r.colorAttachments[0].loadAction = MTLLoadActionClear; r.colorAttachments[0].storeAction = MTLStoreActionStore; r.colorAttachments[0].clearColor = MTLClearColorMake(v[0], v[1], v[2], v[3]); id<MTLRenderCommandEncoder> x = [cb renderCommandEncoderWithDescriptor:r];
        if (s) { [x setRenderPipelineState:s]; for (int i = 0; i < 16; i++) [x drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4]; } [x endEncoding];
        id<MTLBuffer> b = [dev newBufferWithLength:ms ? w * h * 64 : w * h * size options:0]; out.push_back(b);
        if (ms) { NSError *e = nil; id<MTLComputePipelineState> c = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:f.kind == 'u' ? @"msu" : @"msi"] error:&e]; id<MTLComputeCommandEncoder> z = [cb computeCommandEncoder]; [z setComputePipelineState:c]; [z setTexture:t atIndex:0]; [z setBuffer:b offset:0 atIndex:0]; [z dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)]; [z endEncoding]; }
        else { id<MTLBlitCommandEncoder> z = [cb blitCommandEncoder]; [z copyFromTexture:t sourceSlice:0 sourceLevel:how == 3 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(w, h, 1) toBuffer:b destinationOffset:0 destinationBytesPerRow:w * size destinationBytesPerImage:w * h * size]; [z endEncoding]; } }
    [cb commit]; [cb waitUntilCompleted]; runs++; if (cb.error) { bad++; printf("%-10s %-16s WRONG %s\n", f.name, hows[how], cb.error.localizedDescription.UTF8String); return; }
    static const double du[4] = {1, 2, 3, 1}, df[4] = {1, 0, 1, 1};
    for (int k = 0; k < nv; k++) for (U y = 0; y < h; y++) for (U x = 0; x < w; x++) for (U a = 0; a < (ms ? 4u : 1u); a++) for (U c = 0; c < f.n; c++) { const bool in = s && x < w / 2 && y < h / 2; const double e = want(f, in ? (f.kind == 'u' || f.kind == 'i' ? du : df)[c] : values[k][c], c); double g;
        if (ms) { const int32_t *o = (const int32_t *)out[k].contents + ((x + y * w) * 4 + a) * 4 + c; g = f.kind == 'u' ? (double)(U)*o : (double)*o; } else g = get(f, (const uint8_t *)out[k].contents + (x + y * w) * size, c);
        of++; if (fabs(g - e) > (f.kind == 'n' || f.kind == 's' ? .5001 : 0)) { if (!wrong++) { char z[200]; snprintf(z, sizeof z, "value %d (%g) at %u,%u channel %u: %g, expected %g", k, values[k][c], x, y, c, g, e); first = z; } } }
    bad += wrong || !of; printf("%-10s %-16s %s %ld of %ld  %s\n", f.name, hows[how], wrong || !of ? "WRONG" : "ok   ", wrong, of, first.c_str()); }
int main(int c, char **v) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); alarm(60); dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT WRONG no device"); return 1; } printf("device %s\n", dev.name.UTF8String); q = [dev newCommandQueue]; NSError *e = nil;
    const char *file = getenv("LIB"); lib = file ? [dev newLibraryWithURL:[NSURL fileURLWithPath:@(file)] error:&e] : [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("RESULT WRONG library %s\n", e.localizedDescription.UTF8String); return 1; }
    for (const F &f : fs) if (c < 2 || strstr(f.name, v[1])) for (int how = 0; how < 4; how++) @autoreleasepool { if (how != 2 || f.kind == 'u' || f.kind == 'i') run(f, how); }
    printf("RESULT %s %d of %d\n", bad || !runs ? "WRONG" : "ok", runs - bad, runs); return bad || !runs; } }
