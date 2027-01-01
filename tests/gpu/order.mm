// SPDX-License-Identifier: MIT
// order.mm - fragment functions with [[raster_order_group(n)]] (patch 0049): 24 squares on top of each other, each of which calculates x = 3 x + its number + 1 from what the one
// before it left, in an attachment, a buffer or a texture. Only the order of drawing gives the calculated value. The first squares take longest, so that those behind overtake them.
//   ./order [-v] [CASE...]     exit code 0 if all is right; "without groups" is only a control and may be wrong
#import <Metal/Metal.h>
#include <cstring>
#include <string>
#include <vector>
typedef uint32_t U;
static const char *kSource = R"(#include <metal_stdlib>
using namespace metal;
struct R { float4 p [[position]]; uint n [[flat]]; };
vertex R v(uint i [[vertex_id]], uint k [[instance_id]], constant uint &first [[buffer(0)]]) { const uint n = first + i / 6 + k * 4; float2 q[6] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}}, a = q[i % 6]; if (n & 1) a.x = -a.x; R r; r.p = float4(a, 0.5, 1); r.n = n; return r; }
static uint wait(uint n, uint x) { for (uint i = n; i < 24; i++) for (uint j = 0; j < 12; j++) x = x * 1664525u + 1013904223u; return x; } // never 7 in a way the compiler could know
#define W(q) (r.n + 1 + (wait(r.n, uint(q.x * 4096 + q.y)) == 7u))
fragment uint attachment(R r [[stage_in]], uint old [[color(0), raster_order_group(0)]]) { return old * 3 + W(r.p); }
fragment float4 buffer(R r [[stage_in]], device uint *b [[buffer(1), raster_order_group(0)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p); b[q.y * 256 + q.x] = b[q.y * 256 + q.x] * 3 + w; return float4(r.n); }
fragment float4 unordered(R r [[stage_in]], device uint *b [[buffer(1)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p); b[q.y * 256 + q.x] = b[q.y * 256 + q.x] * 3 + w; return float4(r.n); }
fragment void onlybuffer(R r [[stage_in]], device uint *b [[buffer(1), raster_order_group(0)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p); b[q.y * 256 + q.x] = b[q.y * 256 + q.x] * 3 + w; }
fragment float4 texture(R r [[stage_in]], texture2d<uint, access::read_write> t [[texture(0), raster_order_group(0)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p); t.write(t.read(q).x * 3 + w, q); return float4(r.n); }
fragment float4 both(R r [[stage_in]], device uint *b [[buffer(1), raster_order_group(0)]], texture2d<uint, access::read_write> t [[texture(0), raster_order_group(1)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p), i = q.y * 256 + q.x, x = b[i] * 3 + w; b[i] = x; t.write(t.read(q).x * 3 + x, q); return float4(r.n); }
struct A { device uint *b [[id(0), raster_order_group(0)]]; };
fragment float4 argument(R r [[stage_in]], constant A &a [[buffer(2)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p); a.b[q.y * 256 + q.x] = a.b[q.y * 256 + q.x] * 3 + w; return float4(r.n); }
fragment float4 dropped(R r [[stage_in]], device uint *b [[buffer(1), raster_order_group(0)]]) { uint2 q = uint2(r.p.xy); const uint w = W(r.p); if ((q.x + r.n) % 5 == 0) discard_fragment(); b[q.y * 256 + q.x] = b[q.y * 256 + q.x] * 3 + w; return float4(r.n); }
)";
static id<MTLDevice> dev; static id<MTLLibrary> lib; static id<MTLCommandQueue> q; static bool talk; static int bad, all;
static void run(const char *name, const char *f, char where, int samples = 1) { // where: a attachment, b buffer, t texture, 2 both; n: no attachment at all; m: attachment that nothing is written to
    const bool control = !strcmp(f, "unordered"), none = where == 'n', masked = where == 'm'; all++; NSError *e = nil;
    MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:where == 'a' ? MTLPixelFormatR32Uint : MTLPixelFormatRGBA8Unorm width:256 height:256 mipmapped:NO]; t.storageMode = MTLStorageModePrivate; t.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead; if (samples > 1) { t.textureType = MTLTextureType2DMultisample; t.sampleCount = samples; } id<MTLTexture> c = [dev newTextureWithDescriptor:t];
    MTLTextureDescriptor *u = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR32Uint width:256 height:256 mipmapped:NO]; u.storageMode = MTLStorageModePrivate; u.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite | MTLTextureUsageRenderTarget; id<MTLTexture> x = [dev newTextureWithDescriptor:u];
    id<MTLBuffer> b = [dev newBufferWithLength:256 * 256 * 4 options:0], o = [dev newBufferWithLength:256 * 256 * 4 options:0], arg = nil; memset(b.contents, 0, b.length); memset(o.contents, 0xff, o.length);
    MTLRenderPipelineDescriptor *p = [MTLRenderPipelineDescriptor new]; p.vertexFunction = [lib newFunctionWithName:@"v"]; id<MTLFunction> fn = [lib newFunctionWithName:@(f)]; p.fragmentFunction = fn; p.rasterSampleCount = samples; if (!none) { p.colorAttachments[0].pixelFormat = t.pixelFormat; if (masked) p.colorAttachments[0].writeMask = 0; }
    id<MTLRenderPipelineState> ps = [dev newRenderPipelineStateWithDescriptor:p error:&e]; if (!ps) { printf("%-44s WRONG no pipeline: %s\n", name, e.localizedDescription.UTF8String); bad++; return; }
    if (!strcmp(f, "argument")) { id<MTLArgumentEncoder> ae = [fn newArgumentEncoderWithBufferIndex:2]; arg = [dev newBufferWithLength:ae.encodedLength options:0]; [ae setArgumentBuffer:arg offset:0]; [ae setBuffer:b offset:0 atIndex:0]; }
    id<MTLCommandBuffer> cb = [q commandBuffer]; { MTLRenderPassDescriptor *z = [MTLRenderPassDescriptor renderPassDescriptor]; z.colorAttachments[0].texture = x; z.colorAttachments[0].loadAction = MTLLoadActionClear; z.colorAttachments[0].storeAction = MTLStoreActionStore; z.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0); [[cb renderCommandEncoderWithDescriptor:z] endEncoding]; }
    MTLRenderPassDescriptor *r = [MTLRenderPassDescriptor renderPassDescriptor]; if (none) { r.renderTargetWidth = r.renderTargetHeight = 256; r.defaultRasterSampleCount = samples; } else { r.colorAttachments[0].texture = c; r.colorAttachments[0].loadAction = MTLLoadActionClear; r.colorAttachments[0].storeAction = MTLStoreActionStore; r.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0); }
    id<MTLRenderCommandEncoder> d = [cb renderCommandEncoderWithDescriptor:r]; [d setRenderPipelineState:ps]; [d setFragmentBuffer:b offset:0 atIndex:1]; [d setFragmentTexture:x atIndex:0]; if (arg) { [d setFragmentBuffer:arg offset:0 atIndex:2]; [d useResource:b usage:MTLResourceUsageRead | MTLResourceUsageWrite stages:MTLRenderStageFragment]; }
    // 24 squares: one draw of 8, one of two instances of 4 each, eight draws of one
    U first = 0; [d setVertexBytes:&first length:4 atIndex:0]; [d drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:48]; first = 8; [d setVertexBytes:&first length:4 atIndex:0]; [d drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:24 instanceCount:2];
    for (first = 16; first < 24; first++) { [d setVertexBytes:&first length:4 atIndex:0]; [d drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6]; } [d endEncoding];
    id<MTLTexture> from = where == 'a' ? c : where == 't' || where == '2' ? x : nil; if (from) { id<MTLBlitCommandEncoder> k = [cb blitCommandEncoder]; [k copyFromTexture:from sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(256, 256, 1) toBuffer:o destinationOffset:0 destinationBytesPerRow:1024 destinationBytesPerImage:0]; [k endEncoding]; }
    [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("%-44s WRONG run: %s\n", name, cb.error.localizedDescription.UTF8String); bad++; return; }
    const U *g = (const U *)(from ? o : b).contents, *h = where == '2' ? (const U *)b.contents : nullptr; U wrong = 0, told = 0;
    for (U y = 0; y < 256; y++) for (U i = 0; i < 256; i++) { U w = 0, s = 0; for (U n = 0; n < 24; n++) if (strcmp(f, "dropped") || (i + n) % 5) { w = w * 3 + n + 1; s = s * 3 + w; } const U k = y * 256 + i; if (samples > 1 && (i == y || i + y == 255)) continue; /* the seam of a square's two halves is drawn twice there */ const bool no = h ? h[k] != w || g[k] != s : g[k] != w; wrong += no; if (no && talk && told++ < 4) printf("    %u,%u: %u, right %u\n", i, y, g[k], h ? s : w); }
    if (!control) bad += wrong != 0; printf("%-44s %s %6u of 65536\n", name, control ? "control" : wrong ? "WRONG" : " ok  ", wrong); }
int main(int argc, char **argv) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); std::vector<std::string> only; for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) talk = true; else only.push_back(argv[i]);
    dev = MTLCreateSystemDefaultDevice(); if (!dev) return 3; NSError *e = nil; lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; } q = [dev newCommandQueue]; printf("%s, raster order groups: %s\n", dev.name.UTF8String, dev.rasterOrderGroupsSupported ? "yes" : "no");
    struct { const char *name, *f; char where; } c[] = {{"attachment that reads itself", "attachment", 'a'}, {"buffer without groups", "unordered", 'b'}, {"buffer, attachment written too", "buffer", 'b'}, {"buffer, nothing written to the attachment", "onlybuffer", 'm'}, {"buffer, no attachment", "onlybuffer", 'n'}, {"texture", "texture", 't'}, {"buffer and texture, two groups", "both", '2'}, {"buffer in an argument buffer", "argument", 'b'}, {"buffer, some fragments discarded", "dropped", 'b'}};
    for (auto &x : c) { bool go = only.empty(); for (auto &o : only) go |= o == x.f; if (go) for (int i = 0; i < 3; i++) run(x.name, x.f, x.where); }
    if (only.empty()) for (int i = 0; i < 3; i++) { run("buffer, 4 samples", "buffer", 'b', 4); run("buffer, no attachment, 4 samples", "onlybuffer", 'n', 4); }
    printf("RESULT %s: %d of %d wrong\n", bad ? "WRONG" : "ok", bad, all); return bad ? 1 : 0; } }
