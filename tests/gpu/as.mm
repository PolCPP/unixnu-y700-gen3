// SPDX-License-Identifier: MIT
// as.mm - every way a function can come by an acceleration structure or a table of intersection functions. The answers are calculated on the processor; no window.
//   ./as [-v] [plain|chosen|kept|tables|nested|sets]    RESULT line at the end, exit code 0 if nothing is wrong. Each function is tried twice: optimised, and without optimisation (then everything goes through local memory).
//   plain: bound, out of argument buffers and arrays, handed to functions.  chosen: by a condition or a loop.  kept: in local arrays and structs, copied, overwritten.  tables: which intersection function runs.
//   nested: choices of choices, in loops, a switch.  sets: structs that keep a structure beside buffers and textures, at places known only at run time.
#import <Metal/Metal.h>
#include <functional>
#include <math.h>
#include <string>
#include <string.h>
#include <vector>
static const char *kSource = R"(#include <metal_stdlib>
#include <metal_raytracing>
using namespace metal; using namespace raytracing;
typedef instance_acceleration_structure IAS; typedef primitive_acceleration_structure PAS; typedef intersection_function_table<triangle_data, instancing> IFT;
struct Args { IAS s; device float *o; }; struct Many { array<IAS, 4> s; uint n; }; struct Outer { constant Args *in; uint which; };
struct Bag { uint n; IAS s; float3 at; }; struct Two { IAS a, b; }; struct Tables { IFT a, b; };
struct Set { device float *x; IAS s; constant float *y; device uint *z; uint n; }; struct Pics { texture2d<float> p; IAS s; device float *x; sampler q; };
static float shoot(IAS s, float3 o) { intersector<triangle_data, instancing> i; ray r(o, float3(0, 0, 1), 0, 100); auto h = i.intersect(r, s, 0xff); return h.type == intersection_type::none ? -1 : h.distance; }
static float shootp(PAS s, float3 o) { intersector<triangle_data> i; ray r(o, float3(0, 0, 1), 0, 100); auto h = i.intersect(r, s); return h.type == intersection_type::none ? -1 : h.distance; }
static float shootq(IAS s, float3 o) { intersection_query<triangle_data, instancing> q; ray r(o, float3(0, 0, 1), 0, 100); q.reset(r, s, 0xff); while (q.next()) q.commit_triangle_intersection(); return q.get_committed_intersection_type() == intersection_type::none ? -1 : q.get_committed_distance(); }
static float shoott(IAS s, IFT f, float3 o) { intersector<triangle_data, instancing> i; ray r(o, float3(0, 0, 1), 0, 100); auto h = i.intersect(r, s, 0xff, f); return h.type == intersection_type::none ? -1 : h.distance; }
[[intersection(triangle, triangle_data, instancing)]] bool even(float3 o [[origin]]) { return (uint(o.y) & 1) == 0; }
[[intersection(triangle, triangle_data, instancing)]] bool third(float3 o [[origin]]) { return uint(o.y) % 3 == 0; }
[[gnu::noinline]] static float far_shoot(IAS s, float3 o) { return shoot(s, o); }
[[gnu::noinline]] static float far_bag(Bag b) { return shoot(b.s, b.at); }
[[gnu::noinline]] static float far_bagp(thread const Bag &b) { return shoot(b.s, b.at) + b.n; }
[[gnu::noinline]] static float far_args(constant Args &a, float3 o) { return shoot(a.s, o); }
[[gnu::noinline]] static IAS pick(IAS a, IAS b, bool c) { return c ? a : b; }
#define K OPT kernel void
#define T uint2 t [[thread_position_in_grid]]
#define O device float *o [[buffer(1)]]
#define S IAS s [[buffer(0)]]
#define U IAS u [[buffer(2)]]
#define A2 constant Two &a [[buffer(3)]]
#define P float3(float2(t), -5)
#define W o[t.y * 64 + t.x]
K direct(S, O, T) { W = shoot(s, P); }
K query(S, O, T) { W = shootq(s, P); }
K primitive(PAS s [[buffer(5)]], O, T) { W = shootp(s, P); }
K inargs(constant Args &a [[buffer(4)]], T) { a.o[t.y * 64 + t.x] = shoot(a.s, P); }
K inargsq(constant Args &a [[buffer(4)]], O, T) { W = shootq(a.s, P); }
K inarray(constant Many &a [[buffer(6)]], O, T) { W = shoot(a.s[t.x & 3], P); }
K inarray2(constant Many &a [[buffer(6)]], O, T) { W = shoot(a.s[2], P); }
K structs(constant Args *a [[buffer(4)]], O, T) { W = shoot(a[t.x & 3].s, P); }
K structsdev(device Args *a [[buffer(4)]], O, T) { W = shoot(a[t.x & 3].s, P); }
K nested(constant Outer &a [[buffer(7)]], O, T) { W = shoot(a.in[a.which].s, P); }
K noinl(S, O, T) { W = far_shoot(s, P); }
K noinlargs(constant Args &a [[buffer(4)]], O, T) { W = far_shoot(a.s, P); }
K noinlref(constant Args &a [[buffer(4)]], O, T) { W = far_args(a, P); }
K byvalue(S, O, T) { Bag b; b.n = t.x; b.s = s; b.at = P; W = far_bag(b); }
K byvalueargs(constant Args &a [[buffer(4)]], O, T) { Bag b; b.n = t.x; b.s = a.s; b.at = P; W = far_bag(b); }
K bypointer(S, O, T) { Bag b; b.n = t.x; b.s = s; b.at = P; W = far_bagp(b); }
K bypointerargs(constant Args &a [[buffer(4)]], O, T) { Bag b; b.n = t.x; b.s = a.s; b.at = P; W = far_bagp(b); }
K groups(S, O, uint3 g [[threadgroup_position_in_grid]], uint3 l [[thread_position_in_threadgroup]]) { uint2 t = g.xy * 8 + l.xy; float f = 0; for (uint i = 0; i < 3; i++) f += shoot(s, P + float(i)); W = f; }
K select2(S, U, O, T) { W = shoot(t.x & 1 ? s : u, P); }
K select2q(S, U, O, T) { W = shootq(t.x & 1 ? s : u, P); }
K select2args(A2, O, T) { W = shoot(t.x & 1 ? a.a : a.b, P); }
K selectmixed(S, A2, O, T) { W = shoot(t.x & 1 ? s : a.b, P); }
K selectfn(S, U, O, T) { W = shoot(pick(s, u, t.x & 1), P); }
K loopphi(S, U, O, T) { float f = 0; IAS c = s; for (uint i = 0; i < 4 + (t.x & 1); i++) { f += shoot(c, P + float(i)); c = f > 8.5f ? u : s; } W = f; }
K loopphiargs(A2, O, T) { float f = 0; IAS c = a.a; for (uint i = 0; i < 4 + (t.x & 1); i++) { f += shoot(c, P + float(i)); c = f > 8.5f ? a.b : a.a; } W = f; }
K orbind(S, U, O, T) { IAS c = s; if (t.x > 9) { c = u; if (t.y > 3) c = s; } W = shoot(c, P) + shootq(c, P); }
K maybenull(A2, O, T) { W = is_null_instance_acceleration_structure(a.a) ? -2 : shoot(a.a, P); }
K isnull(constant Two &a [[buffer(8)]], O, T) { W = is_null_instance_acceleration_structure(a.a) ? -2 : shoot(a.a, P); }
K localarray(S, U, O, T) { IAS a[2] = {s, u}; W = shoot(a[t.x & 1], P); }
K localarrayargs(A2, O, T) { IAS l[2] = {a.a, a.b}; W = shoot(l[t.x & 1], P); }
K copystruct(A2, O, T) { Two c = a; if (t.x & 1) c.a = c.b; W = shoot(c.a, P); }
K copybound(A2, S, O, T) { Two c = a; if (t.x & 1) c.b = s; W = shoot(c.b, P); }
K dynstore(S, U, O, T) { IAS a[3] = {s, u, s}; a[t.y & 1] = a[2 - (t.x & 1)]; W = shoot(a[t.x % 3], P); }
K dynstruct(A2, S, O, T) { Two c[2] = {a, a}; c[1].a = a.b; c[t.y & 1].b = s; Two d = c[t.x & 1]; W = shoot(d.a, P) * 100 + shoot(d.b, P); }
K bagarray(S, U, O, T) { Bag b[3]; for (uint i = 0; i < 3; i++) { b[i].n = i * 7; b[i].s = i == 1 ? u : s; b[i].at = P + float(i); } thread Bag &c = b[(t.x + t.y) % 3]; W = shoot(c.s, c.at) + c.n; }
K swaps(S, U, O, T) { IAS a[2] = {s, u}; for (uint i = 0; i < (t.x & 3); i++) { IAS h = a[0]; a[0] = a[1]; a[1] = h; } W = shoot(a[0], P) * 100 + shoot(a[1], P); }
K copynull(A2, constant Two &z [[buffer(8)]], O, T) { Two c = a; if (t.x & 1) c.a = z.a; W = is_null_instance_acceleration_structure(c.a) ? -3 : shoot(c.a, P); }
K table(IAS s [[buffer(9)]], IFT f [[buffer(10)]], O, T) { W = shoott(s, f, P); }
K tableselect(IAS s [[buffer(9)]], IFT f [[buffer(10)]], IFT g [[buffer(11)]], O, T) { W = shoott(s, t.x & 1 ? f : g, P); }
K tableargs(IAS s [[buffer(9)]], constant Tables &a [[buffer(12)]], O, T) { W = shoott(s, t.x & 1 ? a.a : a.b, P); }
K tablelocal(IAS s [[buffer(9)]], IFT f [[buffer(10)]], IFT g [[buffer(11)]], O, T) { IFT a[2] = {f, g}; W = shoott(s, a[(t.x >> 1) & 1], P); }
#define V IAS v [[buffer(13)]]
#define A9 constant Two &a [[buffer(17)]]
#define N3 device float *x [[buffer(14)]], constant float *y [[buffer(15)]], device uint *z [[buffer(16)]]
K nest4(S, U, V, A9, O, T) { W = shoot(t.x & 1 ? (t.y & 1 ? s : u) : (t.y & 2 ? v : a.b), P); }
K nest4q(S, U, V, A9, O, T) { W = shootq(t.x & 1 ? (t.y & 1 ? s : u) : (t.y & 2 ? v : a.b), P); }
K nestnull(S, U, V, constant Two &a [[buffer(8)]], O, T) { IAS c = t.x & 1 ? (t.y & 1 ? s : u) : (t.y & 2 ? v : a.b); W = is_null_instance_acceleration_structure(c) ? -4 : shoot(c, P); }
K nestloop(S, U, V, A9, O, T) { IAS c = s, d = u; float f = 0; for (uint i = 0; i < 5; i++) { f += shoot(c, P); IAS e = (t.x + i) & 1 ? ((t.y + i) & 1 ? d : v) : ((t.y + i) & 2 ? c : a.b); d = c; c = e; } W = f; }
K nestswitch(S, U, V, A9, O, T) { IAS c; switch ((t.x + t.y) & 3) { case 0: c = s; break; case 1: c = u; break; case 2: c = v; break; default: c = a.b; } W = shoot(c, P) + shootq(c, P); }
K sets(S, U, V, A9, N3, O, T) { Set k[4]; k[0] = {x, s, y, z, 1}; k[1] = {o + 1, u, y + 1, z + 1, 2}; k[2] = {x + 2, v, y + 2, z + 2, 3}; k[3] = {x + 3, a.b, y + 3, z + 3, 4}; thread Set &c = k[(t.x + t.y) & 3]; W = shoot(c.s, P) + c.y[0] + c.z[0] + c.n; }
K setsloop(S, U, V, A9, N3, O, T) { Set k[2] = {{x, s, y, z, 1}, {x + 1, u, y + 1, z + 1, 2}}; float f = 0; for (uint i = 0; i < 4; i++) { Set c = k[(t.x + i) & 1]; f += shoot(c.s, P) + c.x[0] + c.y[0] + c.z[0]; k[i & 1].s = (t.y & 1) ? v : a.b; k[(i + 1) & 1].y = y + i; } W = f; }
K setselect(S, U, V, A9, N3, O, T) { Set k = {x, s, y, z, 1}, l = {x + 1, u, y + 1, z + 1, 2}, m = {x + 2, v, y + 2, z + 2, 3}; thread Set *c = t.x & 1 ? (t.y & 1 ? &k : &l) : &m; c->n++; if (t.y & 2) c->s = a.b; W = shoot(c->s, P) + c->x[0] + c->z[0] + c->n; }
K pics(S, U, V, N3, texture2d<float> p0 [[texture(0)]], texture2d<float> p1 [[texture(1)]], O, T) { constexpr sampler q(filter::nearest); Pics k[2] = {{p0, s, x, q}, {p1, u, x + 1, q}}; thread Pics &c = k[(t.x >> 1) & 1]; if (t.y & 1) c.s = v; W = shoot(c.s, P) + c.x[0] + c.p.read(uint2(0)).x; }
)";
typedef std::function<float(int, int)> Right;
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static int bad, runs; static bool verbose;
static id<MTLBuffer> B(size_t n) { id<MTLBuffer> b = [dev newBufferWithLength:n options:MTLResourceStorageModeShared]; memset(b.contents, 0, n); return b; }
static bool done(id<MTLCommandBuffer> cb) { [cb commit]; [cb waitUntilCompleted]; if (!cb.error) return true; bad++; printf("RUN %s\n", cb.error.localizedDescription.UTF8String); return false; }
// Rectangle k, at height kZ; no whole-numbered place is on an edge or on the diagonal between its two triangles.
static const float kZ[4] = {0, 4, 20, 7}, kX[4] = {31.6f, 70.3f, 47.7f, 70.3f}, kY[4] = {70.2f, 40.7f, 25.6f, 70.6f};
static float hit(int k, float x, float y, float z = -5) { return x < kX[k] && y < kY[k] && z <= kZ[k] ? kZ[k] - z : -1; }
static id<MTLAccelerationStructure> built(MTLAccelerationStructureDescriptor *d) {
    MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:d]; id<MTLAccelerationStructure> s = [dev newAccelerationStructureWithSize:z.accelerationStructureSize]; if (!s) { bad++; puts("RUN no memory for a structure"); return nil; }
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLAccelerationStructureCommandEncoder> e = [cb accelerationStructureCommandEncoder]; [e buildAccelerationStructure:s descriptor:d scratchBuffer:B(z.buildScratchBufferSize + 256) scratchBufferOffset:0]; [e endEncoding]; return done(cb) ? s : nil;
}
static id<MTLAccelerationStructure> flat[4], scene[4]; static id<MTLLibrary> lib; static const char *how;
static bool scenes() {
    for (int k = 0; k < 4; k++) { float l = -2.37f, m = -1.41f, X = kX[k], Y = kY[k], Z = kZ[k], v[18] = {l, m, Z, X, m, Z, l, Y, Z, X, m, Z, X, Y, Z, l, Y, Z}; id<MTLBuffer> b = B(sizeof v); memcpy(b.contents, v, sizeof v);
        MTLAccelerationStructureTriangleGeometryDescriptor *g = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; g.vertexBuffer = b; g.vertexStride = 12; g.vertexFormat = MTLAttributeFormatFloat3; g.triangleCount = 2; g.opaque = k != 3;
        MTLPrimitiveAccelerationStructureDescriptor *d = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; d.geometryDescriptors = @[g]; if (!(flat[k] = built(d))) return false; }
    for (int k = 0; k < 4; k++) { MTLAccelerationStructureInstanceDescriptor i = {}; for (int c = 0; c < 3; c++) i.transformationMatrix.columns[c].elements[c] = 1; i.mask = 0xff; i.options = k == 3 ? MTLAccelerationStructureInstanceOptionNonOpaque : MTLAccelerationStructureInstanceOptionOpaque;
        id<MTLBuffer> b = B(sizeof i); memcpy(b.contents, &i, sizeof i); MTLInstanceAccelerationStructureDescriptor *d = [MTLInstanceAccelerationStructureDescriptor descriptor]; d.instancedAccelerationStructures = @[flat[k]]; d.instanceCount = 1; d.instanceDescriptorBuffer = b; if (!(scene[k] = built(d))) return false; }
    return true;
}
static float kXs(int i) { return .25f * (i + 1); } static float kYs(int i) { return 100.f * (i + 1); } static int kZs(int i) { return 1000 * (i + 1); } static id<MTLTexture> pic[2];
struct Two { MTLResourceID a, b; }; struct Args { MTLResourceID s; uint64_t o; }; struct Many { MTLResourceID s[4]; uint32_t n, pad; }; struct Outer { uint64_t in; uint32_t which, pad; };
static void test(const char *name, Right right) {
    runs++; NSError *e = nil; bool tables = !strncmp(name, "table", 5); id<MTLFunction> f = [lib newFunctionWithName:@(name)]; id<MTLFunction> two[2] = {[lib newFunctionWithName:@"even"], [lib newFunctionWithName:@"third"]};
    MTLComputePipelineDescriptor *d = [MTLComputePipelineDescriptor new]; d.computeFunction = f; if (tables) { MTLLinkedFunctions *l = [MTLLinkedFunctions linkedFunctions]; l.functions = @[two[0], two[1]]; d.linkedFunctions = l; }
    id<MTLComputePipelineState> p = f ? [dev newComputePipelineStateWithDescriptor:d options:0 reflection:nil error:&e] : nil; if (!p) { bad++; printf("%-14s %-13s PIPELINE %s\n", name, how, e.localizedDescription.UTF8String); return; }
    id<MTLBuffer> o = B(64 * 64 * 4), a2 = B(sizeof(Two)), a4 = B(4 * sizeof(Args)), a6 = B(sizeof(Many)), a7 = B(sizeof(Outer)), a8 = B(sizeof(Two)), a12 = B(sizeof(Two)), a17 = B(sizeof(Two)), x = B(64), y = B(64), z = B(64); for (int i = 0; i < 16; i++) { ((float *)x.contents)[i] = kXs(i); ((float *)y.contents)[i] = kYs(i); ((uint32_t *)z.contents)[i] = kZs(i); } *(Two *)a17.contents = {scene[2].gpuResourceID, scene[3].gpuResourceID}; for (int i = 0; i < 64 * 64; i++) ((float *)o.contents)[i] = -77;
    *(Two *)a2.contents = {scene[0].gpuResourceID, scene[1].gpuResourceID}; Many *m = (Many *)a6.contents; Args *r = (Args *)a4.contents; for (int k = 0; k < 4; k++) { m->s[k] = scene[k % 3].gpuResourceID; r[k] = {scene[k % 3].gpuResourceID, o.gpuAddress}; } *(Outer *)a7.contents = {a4.gpuAddress, 2, 0};
    id<MTLIntersectionFunctionTable> t[2] = {nil, nil}; if (tables) for (int k = 0; k < 2; k++) { MTLIntersectionFunctionTableDescriptor *id_ = [MTLIntersectionFunctionTableDescriptor intersectionFunctionTableDescriptor]; id_.functionCount = 1; t[k] = [p newIntersectionFunctionTableWithDescriptor:id_]; id<MTLFunctionHandle> h = [p functionHandleWithFunction:two[k]]; if (!t[k] || !h) { bad++; printf("%-14s %-13s PIPELINE no table\n", name, how); return; } [t[k] setFunction:h atIndex:0]; }
    if (tables) *(Two *)a12.contents = {t[0].gpuResourceID, t[1].gpuResourceID};
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder]; [c setComputePipelineState:p];
    [c setAccelerationStructure:scene[0] atBufferIndex:0]; [c setBuffer:o offset:0 atIndex:1]; [c setAccelerationStructure:scene[1] atBufferIndex:2]; [c setBuffer:a2 offset:0 atIndex:3]; [c setBuffer:a4 offset:0 atIndex:4]; [c setAccelerationStructure:flat[2] atBufferIndex:5]; [c setBuffer:a6 offset:0 atIndex:6]; [c setBuffer:a7 offset:0 atIndex:7]; [c setBuffer:a8 offset:0 atIndex:8]; [c setAccelerationStructure:scene[3] atBufferIndex:9];
    if (!strncmp(name, "nest", 4) || !strncmp(name, "set", 3) || !strcmp(name, "pics")) { [c setAccelerationStructure:scene[2] atBufferIndex:13]; [c setBuffer:x offset:0 atIndex:14]; [c setBuffer:y offset:0 atIndex:15]; [c setBuffer:z offset:0 atIndex:16]; [c setBuffer:a17 offset:0 atIndex:17]; [c setTexture:pic[0] atIndex:0]; [c setTexture:pic[1] atIndex:1]; }
    if (tables) { [c setIntersectionFunctionTable:t[0] atBufferIndex:10]; [c setIntersectionFunctionTable:t[1] atBufferIndex:11]; [c setBuffer:a12 offset:0 atIndex:12]; for (int k = 0; k < 2; k++) [c useResource:t[k] usage:MTLResourceUsageRead]; }
    for (int k = 0; k < 4; k++) { [c useResource:scene[k] usage:MTLResourceUsageRead]; [c useResource:flat[k] usage:MTLResourceUsageRead]; } [c useResource:o usage:MTLResourceUsageWrite]; [c useResource:a4 usage:MTLResourceUsageRead];
    [c dispatchThreadgroups:MTLSizeMake(8, 8, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)]; [c endEncoding]; if (!done(cb)) { printf("%-14s %-13s RUN failed\n", name, how); return; }
    long wrong = 0; std::string first; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { float g = ((float *)o.contents)[y * 64 + x], w = right(x, y); if (!(fabsf(g - w) <= 0.01f)) { if (!wrong++) first = "  first at " + std::to_string(x) + " " + std::to_string(y) + ": " + std::to_string(g) + ", not " + std::to_string(w); } }
    if (wrong) bad++; printf("%-14s %-13s %s %ld of 4096%s\n", name, how, wrong ? "WRONG" : "ok   ", wrong, first.c_str());
}
int main(int n, char **v) { @autoreleasepool {
    setvbuf(stdout, nullptr, _IOLBF, 0); std::string part; for (int i = 1; i < n; i++) if (!strcmp(v[i], "-v")) verbose = true; else part = v[i];
    dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT WRONG no device"); return 1; } printf("device: %s\n", dev.name.UTF8String); if (!dev.supportsRaytracing) { puts("RESULT WRONG this process gets no ray tracing (NATIVE_METAL_RAY_TRACING=1?)"); return 1; }
    q = [dev newCommandQueue]; for (int k = 0; k < 2; k++) { MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR32Float width:1 height:1 mipmapped:NO]; t.usage = MTLTextureUsageShaderRead; t.storageMode = MTLStorageModeShared; pic[k] = [dev newTextureWithDescriptor:t]; const float v = 7 * (k + 1); [pic[k] replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&v bytesPerRow:256]; }
    if (!scenes()) { puts("RESULT WRONG no scenes"); return 1; }
    auto one = [](int k) { return [k](int x, int y) { return hit(k, x, y); }; }; auto odd = [](int a, int b) { return [a, b](int x, int y) { return hit(x & 1 ? a : b, x, y); }; };
    auto loop = [](int x, int y) { float f = 0; int c = 0; for (int i = 0; i < 4 + (x & 1); i++) { f += hit(c, x + i, y + i, -5 + i); c = f > 8.5f ? 1 : 0; } return f; };
    auto four = [](int x, int y) { return hit((x & 3) % 3, x, y); }; auto ruled = [](int table, int x, int y) { return (table ? y % 3 == 0 : !(y & 1)) ? hit(3, x, y) : -1.f; };
    auto nest = [](int x, int y) { return hit(x & 1 ? (y & 1 ? 0 : 1) : (y & 2 ? 2 : 3), x, y); };
    struct Case { const char *part, *name; Right right; }; std::vector<Case> all = {
        {"plain", "direct", one(0)}, {"plain", "query", one(0)}, {"plain", "primitive", one(2)}, {"plain", "inargs", one(0)}, {"plain", "inargsq", one(0)}, {"plain", "inarray", four}, {"plain", "inarray2", one(2)}, {"plain", "structs", four}, {"plain", "structsdev", four}, {"plain", "nested", one(2)},
        {"plain", "noinl", one(0)}, {"plain", "noinlargs", one(0)}, {"plain", "noinlref", one(0)}, {"plain", "byvalue", one(0)}, {"plain", "byvalueargs", one(0)}, {"plain", "bypointer", [](int x, int y) { return hit(0, x, y) + x; }}, {"plain", "bypointerargs", [](int x, int y) { return hit(0, x, y) + x; }},
        {"plain", "groups", [](int x, int y) { float f = 0; for (int i = 0; i < 3; i++) f += hit(0, x + i, y + i, -5 + i); return f; }},
        {"chosen", "select2", odd(0, 1)}, {"chosen", "select2q", odd(0, 1)}, {"chosen", "select2args", odd(0, 1)}, {"chosen", "selectmixed", odd(0, 1)}, {"chosen", "selectfn", odd(0, 1)}, {"chosen", "loopphi", loop}, {"chosen", "loopphiargs", loop}, {"chosen", "orbind", [](int x, int y) { return 2 * hit(x > 9 && y <= 3 ? 1 : 0, x, y); }},
        {"chosen", "maybenull", one(0)}, {"chosen", "isnull", [](int, int) { return -2.f; }},
        {"kept", "localarray", odd(1, 0)}, {"kept", "localarrayargs", odd(1, 0)}, {"kept", "copystruct", odd(1, 0)}, {"kept", "copybound", odd(0, 1)}, {"kept", "dynstore", [](int x, int y) { int a[3] = {0, 1, 0}; a[y & 1] = a[2 - (x & 1)]; return hit(a[x % 3], x, y); }},
        {"kept", "dynstruct", [](int x, int y) { int c[2][2] = {{0, 1}, {1, 1}}; c[y & 1][1] = 0; return hit(c[x & 1][0], x, y) * 100 + hit(c[x & 1][1], x, y); }}, {"kept", "bagarray", [](int x, int y) { int i = (x + y) % 3; return hit(i == 1, x + i, y + i, -5 + i) + i * 7; }},
        {"kept", "swaps", [](int x, int y) { int k = x & 1; return hit(k, x, y) * 100 + hit(!k, x, y); }}, {"kept", "copynull", [](int x, int y) { return x & 1 ? -3.f : hit(0, x, y); }},
        {"tables", "table", [=](int x, int y) { return ruled(0, x, y); }}, {"tables", "tableselect", [=](int x, int y) { return ruled(!(x & 1), x, y); }}, {"tables", "tableargs", [=](int x, int y) { return ruled(!(x & 1), x, y); }}, {"tables", "tablelocal", [=](int x, int y) { return ruled((x >> 1) & 1, x, y); }},
        {"nested", "nest4", nest}, {"nested", "nest4q", nest}, {"nested", "nestnull", [=](int x, int y) { return !(x & 1) && !(y & 2) ? -4.f : nest(x, y); }}, {"nested", "nestswitch", [](int x, int y) { return 2 * hit((x + y) & 3, x, y); }},
        {"nested", "nestloop", [](int x, int y) { int c = 0, d = 1; float f = 0; for (int i = 0; i < 5; i++) { f += hit(c, x, y); int e = (x + i) & 1 ? ((y + i) & 1 ? d : 2) : ((y + i) & 2 ? c : 3); d = c; c = e; } return f; }},
        {"sets", "sets", [](int x, int y) { int k = (x + y) & 3; return hit(k, x, y) + kYs(k) + kZs(k) + k + 1; }},
        {"sets", "setsloop", [](int x, int y) { struct { int x, s, y, z; } k[2] = {{0, 0, 0, 0}, {1, 1, 1, 1}}; float f = 0; for (int i = 0; i < 4; i++) { auto c = k[(x + i) & 1]; f += hit(c.s, x, y) + kXs(c.x) + kYs(c.y) + kZs(c.z); k[i & 1].s = y & 1 ? 2 : 3; k[(i + 1) & 1].y = i; } return f; }},
        {"sets", "setselect", [](int x, int y) { int c = x & 1 ? (y & 1 ? 0 : 1) : 2; return hit(y & 2 ? 3 : c, x, y) + kXs(c) + kZs(c) + c + 2; }},
        {"sets", "pics", [](int x, int y) { int c = (x >> 1) & 1; return hit(y & 1 ? 2 : c, x, y) + kXs(c) + 7 * (c + 1); }}};
    for (int raw = 0; raw < 2; raw++) @autoreleasepool { how = raw ? "not optimised" : "optimised"; NSError *e = nil; MTLCompileOptions *o = [MTLCompileOptions new]; o.preprocessorMacros = @{@"OPT": raw ? @"[[clang::optnone]]" : @""}; lib = [dev newLibraryWithSource:@(kSource) options:o error:&e]; if (!lib) { bad++; printf("BUILD %s: %.900s\n", how, e.localizedDescription.UTF8String); continue; }
        for (auto &c : all) if (part.empty() || part == c.part) @autoreleasepool {
            if (raw && [dev.name hasPrefix:@"Apple"] && (!strcmp(c.name, "dynstruct") || !strcmp(c.name, "swaps"))) { printf("%-14s %-13s left out: Apple's own compiler crashes on it\n", c.name, how); continue; }
            test(c.name, c.right); } }
    printf("RESULT %s %d of %d\n", bad || !runs ? "WRONG" : "ok", runs - bad, runs); return bad || !runs; } }
