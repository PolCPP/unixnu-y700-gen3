// hw - the experiment with the Adreno 750's own ray tracing instruction (cpp/ray/ray_hardware.metal, hardware-plan.md): opaque triangles, closest hit.
//   hw STAGE [-chip] [-ref FILE] [-save FILE] [-force] [-v]
// Stages, in the order of the plan: leaf | inner | small | 1 | 1000 | 65536 | 1000000 | edges | flat | ends | far | speed; software (all of them, never with -chip)
// Three walks: (a) the device's own ray tracing, (b) the 64 byte nodes in software, (c) the same nodes with the instruction, only with -chip.
// The right answers are this device's own ray tracing (on a Mac), or those of a Mac from FILE. The program ends with the first error.
// Exit: 0 right, 1 wrong, 2 the instruction is not switched on (nothing was tried), 3 cannot run.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#import "RayBuild.h"
#include "texts.h" // kWalk, kHardware
static const unsigned char kBuildLib[] = {
#include "ray_build.inc"
};
struct F3 { float x, y, z; float operator[](int k) const { return (&x)[k]; } };
struct Ray { F3 o; float lo; F3 d; float hi; };
struct Hit { float t; uint32_t prim; float u, v; uint32_t steps, trouble; };
struct Args { uint64_t base; uint32_t nodes, from, zero, flags; };
static const uint32_t kFlags = 0xffu << 16 | 15; // HW_FLAGS: everything of a leaf, no culling, every instance
struct BuildArgs { uint32_t level, from; };
struct Node { uint32_t w[16]; };
static_assert(sizeof(Ray) == 32 && sizeof(Hit) == 24 && sizeof(Args) == 24 && sizeof(Node) == 64);
static const uint32_t kNone = ~0u;
static const char *kApi = R"(#include <metal_stdlib>
#include <metal_raytracing>
using namespace metal; using namespace raytracing;
struct HwRay { packed_float3 o; float lo; packed_float3 d; float hi; }; struct HwHit { float t; uint primitive; float u, v; uint steps, trouble; }; struct HwArgs { ulong base; uint nodes, from, zero, flags; };
kernel void api(constant HwArgs &g [[buffer(0)]], device const HwRay *rays [[buffer(1)]], device HwHit *out [[buffer(2)]], primitive_acceleration_structure as [[buffer(3)]], uint i [[thread_position_in_grid]]) {
    const HwRay r = rays[g.from + i]; intersector<triangle_data> it; it.assume_geometry_type(geometry_type::triangle); it.force_opacity(forced_opacity::opaque);
    const auto h = it.intersect(ray(r.o, r.d, r.lo, r.hi), as); const bool hit = h.type == intersection_type::triangle;
    out[g.from + i] = {hit ? h.distance : INFINITY, hit ? h.primitive_id : ~0u, hit ? h.triangle_barycentric_coord.x : 0.0f, hit ? h.triangle_barycentric_coord.y : 0.0f, 0u, 0u};
}
kernel void nothing(constant HwArgs &g [[buffer(0)]], device const HwRay *rays [[buffer(1)]], device HwHit *out [[buffer(2)]], uint i [[thread_position_in_grid]]) { const HwRay r = rays[g.from + i]; out[g.from + i] = {r.lo, 0u, r.o.x, r.d.x, 0u, 0u}; }
)";
static id<MTLDevice> dev; static id<MTLCommandQueue> queue; static BOOL verbose, chip; static FILE *fSave, *fRef;
static NSArray<id<MTLComputePipelineState>> *builders; static id<MTLComputePipelineState> pApi, pNothing, pLeaves, pNodes, pWalk[2], pOne[2], pThere;
static double longest; // command, in ms
[[noreturn]] static void stop(int code, const char *f, ...) __attribute__((format(printf, 2, 3)));
static void stop(int code, const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\nSTOPPED (%d)\n", code); fflush(stdout); _exit(code); }
static id<MTLBuffer> buf(const void *p, size_t n) { id<MTLBuffer> b = [dev newBufferWithLength:std::max<size_t>(n, 256) options:MTLResourceStorageModeShared]; if (!b) stop(3, "no memory for %zu bytes", n); if (p) memcpy(b.contents, p, n); return b; }
#ifndef HW_MOST_MS
#define HW_MOST_MS 100 // no command may take longer
#endif
static double finish(id<MTLCommandBuffer> c, const char *what) { // GPU time in ms
    [c commit]; [c waitUntilCompleted]; if (c.status != MTLCommandBufferStatusCompleted) stop(1, "%s: the GPU did not finish: %s", what, c.error.localizedDescription.UTF8String);
    const double t = (c.GPUEndTime - c.GPUStartTime) * 1e3; longest = std::max(longest, t); return t; }

// Numbers that come out the same on every machine: whole numbers, + - * / and sqrtf only.
static uint32_t gS = 1; static uint32_t rnd() { gS ^= gS << 13; gS ^= gS >> 17; gS ^= gS << 5; return gS; }
static float fr(float a, float b) { return a + (b - a) * (float)(rnd() >> 8) / 16777216.0f; }
static F3 v3(float a, float b) { const float x = fr(a, b), y = fr(a, b), z = fr(a, b); return {x, y, z}; }
static F3 operator+(F3 a, F3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static F3 operator-(F3 a, F3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static F3 operator*(F3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
typedef std::vector<F3> Tris;
static void soup(Tris &v, int n, float space, float size) { for (int i = 0; i < n; ++i) { const F3 c = v3(-space, space); for (int k = 0; k < 3; ++k) { const F3 e = v3(-size, size); v.push_back(c + e); } } }
static void ball(Tris &v, int n, float r) { // closed, 8 n n triangles: an octahedron, divided and blown up. Corners that belong together are the same numbers.
    auto at = [&](int s, int a, int b) { F3 p = {(float)(s & 1 ? -a : a), (float)(s & 2 ? -b : b), (float)(s & 4 ? -(n - a - b) : n - a - b)}; return p * (r / sqrtf(p.x * p.x + p.y * p.y + p.z * p.z)); };
    for (int s = 0; s < 8; ++s) for (int a = 0; a < n; ++a) for (int b = 0; a + b < n; ++b) { for (F3 p : {at(s, a, b), at(s, a + 1, b), at(s, a, b + 1)}) v.push_back(p); if (a + b + 1 < n) for (F3 p : {at(s, a + 1, b), at(s, a + 1, b + 1), at(s, a, b + 1)}) v.push_back(p); }
}
struct Scene { std::string name; Tris v; std::vector<Ray> rays; bool closed = false; /* every ray must hit something */ uint32_t count() const { return (uint32_t)v.size() / 3; } };
static const uint32_t kSet = 4096;
static void view(std::vector<Ray> &r, uint32_t n, float s) { for (uint32_t i = 0; i < n; ++i) { const F3 o = {0.1f, 0.2f, -2.5f * s}, to = {s * ((float)(i % 64) + fr(0, 1) - 32) / 32, s * ((float)(i / 64 % 64) + fr(0, 1) - 32) / 32, 0}; r.push_back({o, 0, to - o, INFINITY}); } } // near-parallel, as from a camera
static void random_(std::vector<Ray> &r, uint32_t n, float s) { for (uint32_t i = 0; i < n; ++i) { F3 o = v3(-1.6f * s, 1.6f * s), d = v3(-s, s) - o; if (i % 8 == 1) { d = {0, 0, 0}; (&d.x)[i / 8 % 3] = i & 32 ? 1 : -1; } if (i % 8 == 2) d = d * 1e-3f; r.push_back({o, 0, d, INFINITY}); } }
static void aimed(std::vector<Ray> &r, uint32_t n, const Tris &v, float s) { // at corners and edges
    for (uint32_t i = 0; i < n; ++i) { const uint32_t q = rnd() % (uint32_t)(v.size() / 3) * 3, k = rnd() % 3; const F3 a = v[q + k], b = v[q + (k + 1) % 3], to = i & 1 ? a : a + (b - a) * (i & 2 ? 0.5f : fr(0, 1)), o = v3(-s, s); r.push_back({o, 0, to - o, INFINITY}); } }
static void limited(std::vector<Ray> &r, uint32_t n, float s) { const size_t at = r.size(); random_(r, n, s); for (size_t i = at; i < r.size(); ++i) { Ray &x = r[i]; const float l = sqrtf(x.d.x * x.d.x + x.d.y * x.d.y + x.d.z * x.d.z), a = fr(0, s), b = a + fr(0, s); x.lo = a / l; x.hi = b / l; } }
static Scene scene(const std::string &name) {
    Scene s; s.name = name; uint32_t h = 7; for (char c : name) h = h * 31 + (uint8_t)c; gS = h | 1;
    auto four = [&](float size) { view(s.rays, kSet, size); random_(s.rays, kSet, size); aimed(s.rays, kSet, s.v, size); limited(s.rays, kSet, size); };
    if (name == "1") { s.v = {{-2, -2, 0}, {2, -2, 0}, {0, 3, 0.5f}}; four(2); }
    else if (name == "1000") { ball(s.v, 8, 3); soup(s.v, 488, 4, 0.5f); four(4); }
    else if (name == "65536") { ball(s.v, 64, 3); soup(s.v, 32768, 4, 0.06f); four(4); }
    else if (name == "1000000") { ball(s.v, 256, 3); soup(s.v, 475712, 4, 0.02f); four(4); }
    else if (name == "eight") { for (int i = 0; i < 8; ++i) { const float x = (float)(2 * i - 7); s.v.push_back({x, -1, -1}); s.v.push_back({x + 0.5f, 1.5f, -1}); s.v.push_back({x + 0.25f, 0, 2}); }
        for (int i = 0; i < 16; ++i) s.rays.push_back({{-20, fr(-0.1f, 0.1f), fr(-0.1f, 0.1f)}, 0, {1, 0, 0}, INFINITY}); for (int i = 0; i < 16; ++i) s.rays.push_back({{20, fr(-0.1f, 0.1f), fr(-0.1f, 0.1f)}, 0, {-2, 0, 0}, INFINITY});
        for (int i = 0; i < 16; ++i) { const F3 o = v3(-9, 9), to = {fr(-8, 8), fr(-1, 1), fr(-1, 1)}; s.rays.push_back({o, 0, to - o, INFINITY}); } for (int i = 0; i < 16; ++i) s.rays.push_back({{fr(-9, 9), 5, fr(-2, 2)}, 0, {fr(-1, 1), 1, fr(-1, 1)}, INFINITY}); }
    else if (name == "edges") { ball(s.v, 40, 3); s.closed = true; for (int k = 0; k < 4; ++k) aimed(s.rays, kSet, s.v, 1.2f); } // from inside, at corners and edges
    else if (name == "flat") { // boxes without thickness, triangles without area
        for (int i = 0; i < 700; ++i) { const F3 c = v3(-3, 3); const int k = i % 3; F3 p[3]; for (F3 &q : p) { q = c + v3(-0.7f, 0.7f); (&q.x)[k] = c[k]; } if (i % 7 == 1) p[1] = p[0]; if (i % 7 == 2) p[2] = (p[0] + p[1]) * 0.5f; if (i % 50 == 3) p[1] = p[2] = p[0]; for (F3 q : p) s.v.push_back(q); }
        view(s.rays, kSet, 3); random_(s.rays, kSet, 3); aimed(s.rays, kSet, s.v, 3); for (uint32_t i = 0; i < kSet; ++i) { const uint32_t t = rnd() % 700; const int k = t % 3; const F3 c = (s.v[t * 3] + s.v[t * 3 + 1] + s.v[t * 3 + 2]) * (1 / 3.0f); F3 o = v3(-3, 3); (&o.x)[k] = s.v[t * 3][k]; F3 d = c - o; (&d.x)[k] = 0; s.rays.push_back({o, 0, d, INFINITY}); } } // the last: in the plane of the triangle
    else if (name == "ends") { s.v = {{-2, -2, 2}, {2, -2, 2}, {0, 3, 2}, {-2, -2, 5}, {2, -2, 5}, {0, 3, 5}}; const float N1 = nextafterf(2, 3), N0 = nextafterf(2, 1), M1 = nextafterf(5, 6), M0 = nextafterf(5, 4); // hits at exactly 2 and 5
        for (float lo : {0.f, N0, 2.f, N1, M0, 5.f, M1}) for (float hi : {N0, 2.f, N1, M0, 5.f, M1, INFINITY}) if (lo <= hi) s.rays.push_back({{0.1f, 0.1f, 0}, lo, {0, 0, 1}, hi}); }
    else if (name == "far") { ball(s.v, 12, 1); soup(s.v, 400, 3, 0.4f); for (F3 &p : s.v) p = p + F3{1000, -2000, 500}; four(3); for (Ray &r : s.rays) r.o = r.o + F3{1000, -2000, 500}; }
    else if (name[0] == 'n') { soup(s.v, atoi(name.c_str() + 1), 2, 1.0f); four(2); }
    else stop(3, "no scene %s", name.c_str());
    return s;
}

// ---- building
struct Built { id<MTLBuffer> tree, nodes; uint32_t count = 0; id<MTLAccelerationStructure> as; double treeMs = 0, nodesMs = 0, asMs = 0; };
static uint32_t levels_of(uint32_t slots, std::vector<uint32_t> &first) { // as hw_level
    uint32_t bits = 0; while (1u << bits < slots) ++bits; const uint32_t count = (bits + 2) / 3 + 1; first.assign(1, 0); uint32_t at = 1; for (uint32_t l = 1; l < count; ++l) { first.push_back(at); at += slots >> 3 * (count - 1 - l); } return count; }
static Built build(const Scene &s, BOOL api) {
    Built b; MTLAccelerationStructureTriangleGeometryDescriptor *g = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; g.vertexBuffer = buf(s.v.data(), s.v.size() * 12); g.vertexStride = 12; g.triangleCount = s.count(); g.opaque = YES;
    MTLPrimitiveAccelerationStructureDescriptor *d = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; d.geometryDescriptors = @[g];
    NMRayPlan p; if (NSString *why = nm_ray_plan(d, YES, p)) stop(3, "plan: %s", why.UTF8String);
    b.tree = buf(nullptr, p.bytes); id<MTLBuffer> scratch = [dev newBufferWithLength:p.scratch options:MTLResourceStorageModePrivate];
    __block id<MTLCommandBuffer> c = nil; __block id<MTLComputeCommandEncoder> e = nil; __block uint64_t work = 0; __block double ms = 0;
    nm_ray_encode(^(uint64_t more) { if (e && work + more > kNMRayJobWork) { [e endEncoding]; e = nil; ms += finish(c, "build"); work = 0; } if (!e) { c = [queue commandBuffer]; e = [c computeCommandEncoder]; } work += more; return e; }, builders, p, nil, b.tree, 0, scratch, 0);
    [e endEncoding]; b.treeMs = ms + finish(c, "build");
    std::vector<uint32_t> first; const uint32_t slots = ((uint32_t *)b.tree.contents)[3], levels = levels_of(slots, first); b.count = first.back() + s.count(); b.nodes = buf(nullptr, (size_t)b.count * 64); memset(b.nodes.contents, 0xee, b.nodes.length);
    auto run = [&](id<MTLComputePipelineState> k, uint32_t level, uint32_t threads) { for (uint32_t from = 0; from < threads; from += 65536) { const BuildArgs a = {level, from}; id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLComputeCommandEncoder> e = [c computeCommandEncoder]; [e setComputePipelineState:k];
        [e setBytes:&a length:sizeof(a) atIndex:0]; [e setBuffer:b.tree offset:0 atIndex:1]; [e setBuffer:b.nodes offset:0 atIndex:2]; [e dispatchThreads:MTLSizeMake(std::min(65536u, threads - from), 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; b.nodesMs += finish(c, "nodes"); } };
    run(pLeaves, 0, s.count()); for (uint32_t l = levels - 1; l-- > 0;) run(pNodes, l, first[l + 1] - first[l]);
    if (api) { MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:d]; b.as = [dev newAccelerationStructureWithSize:z.accelerationStructureSize]; id<MTLBuffer> t = [dev newBufferWithLength:std::max<NSUInteger>(z.buildScratchBufferSize, 16) options:MTLResourceStorageModePrivate]; if (!b.as) stop(3, "no acceleration structure");
        id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLAccelerationStructureCommandEncoder> e = [c accelerationStructureCommandEncoder]; [e buildAccelerationStructure:b.as descriptor:d scratchBuffer:t scratchBufferOffset:0]; [e endEncoding]; b.asMs = finish(c, "acceleration structure"); }
    return b;
}
// The finished block, looked at by the CPU in double precision, before the chip sees it: every number in range, every node reached once, every triangle
// there once with the very corners of the scene, and every packed box around all the corners below it.
struct Box { double lo[3], hi[3]; };
static std::string inspect(const Node *n, uint32_t count, const Tris &v, std::string &told) {
    std::vector<uint8_t> seen(count), prims(v.size() / 3); uint32_t inner = 0, deepest = 0, fewest = 9; double packed = 0, exact = 0; std::string bad;
    std::function<bool(uint32_t, uint32_t, Box &)> go = [&](uint32_t i, uint32_t depth, Box &b) { char t[200]; auto no = [&](const char *w) { snprintf(t, sizeof(t), "node %u of %u: %s", i, count, w); bad = t; return false; };
        if (i >= count) return no("not in the block"); if (depth > 8) return no("too deep"); if (seen[i]++) return no("reached twice"); deepest = std::max(deepest, depth); const uint32_t *w = n[i].w; for (int k = 0; k < 3; ++k) { b.lo[k] = INFINITY; b.hi[k] = -INFINITY; }
        if (w[15] == 1u << 25) { if (w[0] >= prims.size()) return no("a triangle that is not in the scene"); if (prims[w[0]]++) return no("a triangle twice"); if (memcmp(w + 1, &v[w[0] * 3], 36)) return no("other corners than in the scene"); if (w[10] || w[11] || w[12] || w[13] || w[14]) return no("words that are not 0");
            for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) { const double x = v[w[0] * 3 + c][k]; if (!std::isfinite(x)) return no("a corner that is no number"); b.lo[k] = std::min(b.lo[k], x); b.hi[k] = std::max(b.hi[k], x); } return true; }
        const uint8_t *y = (const uint8_t *)w; if (y[62] || y[63]) return no("flags"); const uint32_t kids = y[61]; if (kids < 2 || kids > 8) return no("number of children"); if (w[0] <= i || w[0] + kids > count) return no("number of the first child"); fewest = std::min(fewest, kids); ++inner;
        double base[3], unit[3]; for (int k = 0; k < 3; ++k) { const uint32_t bits = (uint32_t)(y[4 + 2 * k] | y[5 + 2 * k] << 8) << 16; float f; memcpy(&f, &bits, 4); base[k] = f; unit[k] = ldexp(1.0, y[58 + k] - 134); if (!std::isfinite(f) || y[58 + k] > 250) return no("corner or exponent"); }
        for (uint32_t c = 0; c < 8; ++c) { const uint8_t *m = y + 10 + 6 * c; if (c >= kids) { for (int k = 0; k < 3; ++k) if (m[k] != 255 || m[3 + k]) return no("a box of a child that is not there"); continue; }
            Box e; if (!go(w[0] + c, depth + 1, e)) return false; double p[3], q[3]; for (int k = 0; k < 3; ++k) { const double l = base[k] + m[k] * unit[k], h = base[k] + m[3 + k] * unit[k]; if (!(l <= e.lo[k] && h >= e.hi[k])) return no("a packed box that does not hold what is in it"); p[k] = h - l; q[k] = e.hi[k] - e.lo[k]; b.lo[k] = std::min(b.lo[k], e.lo[k]); b.hi[k] = std::max(b.hi[k], e.hi[k]); }
            packed += p[0] * p[1] + p[1] * p[2] + p[2] * p[0]; exact += q[0] * q[1] + q[1] * q[2] + q[2] * q[0]; }
        return true; };
    Box all; if (!go(0, 0, all)) return bad; for (uint8_t p : prims) if (!p) return "a triangle is missing";
    char t[200]; snprintf(t, sizeof(t), "%zu triangles, %u nodes above them, %u levels, %.1f bytes per triangle, boxes %.1f %% larger than exact ones", prims.size(), inner, deepest + 1, count * 64.0 / prims.size(), exact > 0 ? (packed / exact - 1) * 100 : 0); told = t; return "";
}

// ---- comparing
static const double kDoubt = 5e-7; // four to eight times the last digit of a float: nearer to an edge than this, relative to the largest number in the calculation, either answer counts. Nobody's rounding needs more on an M3; `worst` says how much of it was used
struct Meets { double t, margin, slack, tslack; }; // of a triangle and a ray, in double precision. margin: smallest barycentric coordinate; slack, tslack: what single precision may do to it and to t
static Meets meets(const Ray &r, const F3 *v) {
    double a[3], b[3], s[3], p[3], c[3], n[3], S = 0; for (int k = 0; k < 3; ++k) { a[k] = (double)v[1][k] - v[0][k]; b[k] = (double)v[2][k] - v[0][k]; s[k] = (double)r.o[k] - v[0][k]; for (int j = 0; j < 3; ++j) S = std::max({S, fabs((double)v[j][k] - r.o[k]), fabs((double)v[j][k]), fabs((double)r.o[k])}); }
    const double d[3] = {r.d.x, r.d.y, r.d.z}; auto cr = [](const double *x, const double *y, double *o) { for (int k = 0; k < 3; ++k) o[k] = x[(k + 1) % 3] * y[(k + 2) % 3] - x[(k + 2) % 3] * y[(k + 1) % 3]; }; auto dt = [](const double *x, const double *y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
    cr(d, b, p); const double det = dt(a, p), u = dt(s, p) / det; cr(s, a, c); const double w = dt(d, c) / det; cr(a, b, n); const double D = sqrt(dt(d, d)), N = sqrt(dt(n, n)), e = std::max({dt(a, a), dt(b, b), dt(a, a) + dt(b, b) - 2 * dt(a, b)});
    const double altitude = fabs(det) / D / sqrt(e), cosine = fabs(det) / (D * N); Meets m; m.t = dt(b, c) / det; m.margin = std::min({u, w, 1 - u - w}); m.slack = altitude > 0 ? kDoubt * S / altitude : INFINITY; m.tslack = cosine > 0 && altitude > 0 ? 1e-6 * S / (D * cosine) + m.slack * sqrt(e) / D : INFINITY; return m;
}
struct Tally { long rays = 0, hits = 0, wrong = 0, holes = 0, edges = 0, ties = 0, same = 0, differ = 0, ends = 0; uint32_t digits = 0, steps = 0; double uv = 0, worst = 0, worstT = 0; };
static void compare(const Scene &s, const Ray *r, const Hit *got, const Hit *want, size_t n, const char *who, Tally &y) {
    for (size_t i = 0; i < n; ++i) { const Hit &g = got[i], &w = want[i]; const char *why = nullptr; ++y.rays; y.steps = std::max(y.steps, g.steps); const bool gh = g.prim != kNone, wh = w.prim != kNone; y.hits += gh;
        if (g.trouble) why = "ended by a limit"; else if (gh && g.prim >= s.count()) why = "no such triangle"; else if (s.closed && !gh) { ++y.holes; why = "a hole"; }
        else if (gh || wh) { Meets mg{}, mw{}; if (gh) mg = meets(r[i], &s.v[g.prim * 3]); if (wh) mw = meets(r[i], &s.v[w.prim * 3]);
            auto doubtful = [&](const Meets &m) { return fabs(m.margin) <= m.slack || !(m.slack < 1); }; auto atEnd = [&](const Meets &m) { return fabs(m.t - r[i].lo) <= m.tslack || fabs(m.t - r[i].hi) <= m.tslack; };
            if (gh && !(g.t >= r[i].lo && g.t <= r[i].hi)) why = "outside the ray"; else if (gh && !(fabs(g.t - mg.t) <= mg.tslack) && !doubtful(mg)) why = "the triangle is not there"; else if (gh && mg.margin < 0 && !doubtful(mg)) why = "the ray goes past this triangle";
            else if (gh && wh && g.prim == w.prim) { if (mg.slack < 1) y.worstT = std::max(y.worstT, fabs(g.t - w.t) / (2 * mg.tslack)); if (fabs(g.t - w.t) > 2 * mg.tslack) why = "another distance"; else { int32_t a, b; memcpy(&a, &g.t, 4); memcpy(&b, &w.t, 4); const uint32_t k = (uint32_t)abs(a - b); if (k) ++y.differ; else ++y.same; y.digits = std::max(y.digits, k); const double q = std::max(fabs(g.u - w.u), fabs(g.v - w.v)); if (mg.slack < 1) { y.uv = std::max(y.uv, q); if (q > 2 * mg.slack) why = "other barycentric coordinates"; } } }
            else if (gh && wh && fabs(g.t - w.t) <= 2 * std::max(mg.tslack, mw.tslack)) ++y.ties;
            else { const bool ours = gh && (!wh || g.t < w.t); const Meets &m = ours ? mg : mw; if (doubtful(m)) { ++y.edges; if (m.slack < 1) y.worst = std::max(y.worst, fabs(m.margin) / m.slack); } else if (atEnd(m)) ++y.ends; else why = gh && wh ? "another triangle" : gh ? "a hit where there is none" : "a hit is missing"; } }
        if (why) { if (y.wrong++ < 5) printf("    WRONG %s, ray %zu (%.9g %.9g %.9g)+(%.9g %.9g %.9g) [%.9g %.9g]: %s: triangle %d t %.9g uv %.9g %.9g steps %u trouble %u; right: triangle %d t %.9g uv %.9g %.9g\n", who, i, r[i].o.x, r[i].o.y, r[i].o.z, r[i].d.x, r[i].d.y, r[i].d.z, r[i].lo, r[i].hi, why, (int)g.prim, g.t, g.u, g.v, g.steps, g.trouble, (int)w.prim, w.t, w.u, w.v); } } }
static long total, totalWrong;
static void tell(const char *scene, const char *who, const Tally &y) { printf("%s %-9s %-13s %6ld rays %6ld hits  %ld wrong", y.wrong ? "BAD" : "ok ", scene, who, y.rays, y.hits, y.wrong); if (y.holes) printf(" (%ld holes)", y.holes); printf("  t: %ld the same, %ld differ by up to %u in the last digits; uv up to %.0e; in doubt: %ld edge, %ld two at one place, %ld at an end; used of what rounding may do: %.0f %% at edges, %.0f %% in t; steps %u\n", y.same, y.differ, y.digits, y.uv, y.edges, y.ties, y.ends, y.worst * 100, y.worstT * 100, y.steps); fflush(stdout); total += y.rays; totalWrong += y.wrong; if (y.wrong) stop(1, "%s, %s: wrong", scene, who); }

// ---- tracing
static double trace(id<MTLComputePipelineState> k, const Built &b, id<MTLBuffer> rays, id<MTLBuffer> out, uint32_t from, uint32_t n, const char *what) { // one command
    const Args a = {b.nodes.gpuAddress, b.count, from, 0, kFlags}; id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLComputeCommandEncoder> e = [c computeCommandEncoder]; [e setComputePipelineState:k]; [e setBytes:&a length:sizeof(a) atIndex:0]; [e setBuffer:rays offset:0 atIndex:1]; [e setBuffer:out offset:0 atIndex:2];
    [e useResource:b.nodes usage:MTLResourceUsageRead]; if (k == pApi) [e setAccelerationStructure:b.as atBufferIndex:3]; [e dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; const double t = finish(c, what); if (t > HW_MOST_MS) stop(1, "%s: %u rays took %.0f ms, more than the plan allows", what, n, t); return t; }
static Tally walk(id<MTLComputePipelineState> k, const char *who, const Scene &s, const Built &b, id<MTLBuffer> rays, const std::vector<Hit> &want, BOOL careful) { // careful: 1, 64, 4096 rays, each looked at before the next
    id<MTLBuffer> out = buf(nullptr, s.rays.size() * sizeof(Hit)); memset(out.contents, 0xcd, out.length); const Hit *h = (const Hit *)out.contents; const uint32_t n = (uint32_t)s.rays.size(); Tally y;
    for (uint32_t size : careful ? std::vector<uint32_t>{1, 64} : std::vector<uint32_t>{}) { const uint32_t m = std::min(size, n); trace(k, b, rays, out, 0, m, who); Tally z; compare(s, s.rays.data(), h, want.data(), m, who, z); if (verbose || z.wrong) printf("    %s: %u ray%s, %ld wrong\n", who, m, m == 1 ? "" : "s", z.wrong); fflush(stdout); if (z.wrong) stop(1, "%s, %s: wrong with %u rays", s.name.c_str(), who, m); }
    if (careful) memset(out.contents, 0xcd, out.length);
    for (uint32_t from = 0; from < n; from += kSet) { const uint32_t m = std::min(kSet, n - from); trace(k, b, rays, out, from, m, who); compare(s, &s.rays[from], h + from, &want[from], m, who, y); if (y.wrong) break; }
    tell(s.name.c_str(), who, y); return y; }

// ---- the file with a Mac's answers: for each scene its name, how many rays, a sum over triangles and rays, t, triangle, u, v
struct Entry { char name[16]; uint32_t rays, sum; };
static uint32_t sum_of(const Scene &s) { uint32_t h = 2166136261u; auto add = [&](const void *p, size_t n) { for (size_t i = 0; i < n / 4; ++i) h = (h ^ ((const uint32_t *)p)[i]) * 16777619u; }; add(s.v.data(), s.v.size() * 12); add(s.rays.data(), s.rays.size() * 32); return h; }
static void save(const Scene &s, const Hit *h) { Entry e{}; strncpy(e.name, s.name.c_str(), 15); e.rays = (uint32_t)s.rays.size(); e.sum = sum_of(s); fwrite(&e, sizeof(e), 1, fSave); for (uint32_t i = 0; i < e.rays; ++i) fwrite(&h[i], 16, 1, fSave); }
static BOOL load(const Scene &s, std::vector<Hit> &h) { rewind(fRef); Entry e; while (fread(&e, sizeof(e), 1, fRef) == 1) { if (s.name != e.name) { fseek(fRef, e.rays * 16l, SEEK_CUR); continue; } if (e.rays != s.rays.size() || e.sum != sum_of(s)) stop(3, "%s: the file was made of other triangles or rays", s.name.c_str()); h.assign(e.rays, Hit{}); for (Hit &x : h) if (fread(&x, 16, 1, fRef) != 1) stop(3, "the file is too short"); return YES; } return NO; }

static void run_scene(const std::string &name) { // step 1, and with -chip step 4
    const Scene s = scene(name); const BOOL api = dev.supportsRaytracing || pApi; const Built b = build(s, api); std::string told, bad = inspect((const Node *)b.nodes.contents, b.count, s.v, told); if (!bad.empty()) stop(1, "%s: NODES WRONG: %s", name.c_str(), bad.c_str()); printf("ok  %-9s nodes: %s\n", name.c_str(), told.c_str()); fflush(stdout);
    std::vector<Hit> want; id<MTLBuffer> rays = buf(s.rays.data(), s.rays.size() * sizeof(Ray)); const BOOL file = fRef && load(s, want);
    if (!file && fRef) stop(3, "%s is not in the file", name.c_str()); if (!file && !api) stop(3, "no answers to compare with: -ref FILE, or a device with ray tracing");
    if (!file) { id<MTLBuffer> out = buf(nullptr, s.rays.size() * sizeof(Hit)); for (uint32_t from = 0; from < s.rays.size(); from += kSet) trace(pApi, b, rays, out, from, std::min<uint32_t>(kSet, (uint32_t)s.rays.size() - from), "(a)"); want.assign((Hit *)out.contents, (Hit *)out.contents + s.rays.size()); if (fSave) save(s, want.data()); }
    else if (api && [(id)dev respondsToSelector:@selector(nmRayWays)]) walk(pApi, "(a) today", s, b, rays, want, NO); // not on a Mac: the file is from there
    walk(pWalk[0], "(b) software", s, b, rays, want, NO); if (chip) walk(pWalk[1], "(c) CHIP", s, b, rays, want, YES);
}

// ---- step 2: one leaf, one ray, no loop. The numbers are chosen so that every result is exact and no two are alike.
static float fl(uint32_t x) { float f; memcpy(&f, &x, 4); return f; }
static uint32_t bits(float f) { uint32_t x; memcpy(&x, &f, 4); return x; }
static std::vector<uint32_t> ask(id<MTLComputePipelineState> k, const Built &b, const std::vector<Ray> &r, const std::vector<uint32_t> &nodes, const char *what) {
    id<MTLBuffer> rb = buf(r.data(), r.size() * 32), nb = buf(nodes.data(), nodes.size() * 4), out = buf(nullptr, r.size() * 24); memset(out.contents, 0xcd, out.length); const Args a = {b.nodes.gpuAddress, b.count, 0, 0, kFlags}; id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLComputeCommandEncoder> e = [c computeCommandEncoder];
    [e setComputePipelineState:k]; [e setBytes:&a length:sizeof(a) atIndex:0]; [e setBuffer:rb offset:0 atIndex:1]; [e setBuffer:out offset:0 atIndex:2]; [e setBuffer:nb offset:0 atIndex:3]; [e useResource:b.nodes usage:MTLResourceUsageRead]; [e dispatchThreads:MTLSizeMake(r.size(), 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; finish(c, what);
    const uint32_t *w = (const uint32_t *)out.contents; return std::vector<uint32_t>(w, w + r.size() * 6); }
static void leaf_stage() {
    const uint32_t id_ = 0x2a5a1; Node n = {{id_, bits(0), bits(0), bits(4), bits(4), bits(0), bits(4), bits(0), bits(8), bits(4), 0, 0, 0, 0, 0, 1u << 25}}; Built b; b.count = 1; b.nodes = buf(&n, 64); // corners (0 0 4) (4 0 4) (0 8 4)
    const Ray hit = {{1, 1, 0}, 0, {0, 0, 2}, INFINITY}, miss = {{3, 7, 0}, 0, {0, 0, 2}, INFINITY}, behind = {{1, 1, 8}, 0, {0, 0, -2}, INFINITY}; // t 2, u 1/4, v 1/8; (3 7) lies past the long edge
    printf("One leaf, one ray at a time. Expected of a hit: word 0 = 210 (bit 9 a leaf, bit 4 one hit; bit 12, seen from behind, in one of the two directions), word 1 = 2a5a1, word 2 = 40000000 (t 2), words 3 and 4 = 3e800000 (u 1/4) and 3e000000 (v 1/8); of a miss: word 0 = 200, the others may be anything\n");
    for (int c = 0; c < (chip ? 2 : 1); ++c) { uint32_t face[2] = {}; int i = 0; for (const Ray &r : {hit, miss, behind}) { const char *what = i == 0 ? "hit" : i == 1 ? "miss" : "hit from the other side"; const auto w = ask(pOne[c], b, {r}, {0}, what); printf("    %s, %-23s %08x %08x %08x %08x %08x   t %g, then %g %g\n", c ? "(c) CHIP" : "(b) software", what, w[0], w[1], w[2], w[3], w[4], fl(w[2]), fl(w[3]), fl(w[4])); fflush(stdout);
            if (c && w[5] != 1) stop(2, "the instruction was not there"); if (!(w[0] >> 9 & 1)) stop(1, "it does not say that this is a leaf"); if (w[0] & 15) stop(1, "it says that something of the leaf is still to be looked at");
            const uint32_t hits = w[0] >> 4 & 15; if (hits != (i == 1 ? 0u : 1u)) stop(1, "%u hits", hits); if (i != 1) { face[i / 2] = w[0] >> 12 & 1; if (w[1] != id_) stop(1, "another number than the leaf's"); if (w[2] != bits(2)) stop(1, "t is not exactly 2");
                if (w[3] == bits(0.125f) && w[4] == bits(0.25f)) stop(1, "the two barycentric coordinates are the other way round: hw_walk must swap them"); if (w[3] != bits(0.25f) || w[4] != bits(0.125f)) stop(1, "other barycentric coordinates (the third would be 0.625)"); } ++i; }
        if (c) printf("    bit 12 (seen from behind): %u from the front of the picture, %u from the other side%s\n", face[0], face[1], face[0] == face[1] ? " - THE SAME, not what Mesa says" : ""); }
    puts("ok  leaf");
}
// ---- step 3: one inner node with 8 leaves, 64 rays
static void inner_stage() {
    const Scene s = scene("eight"); const Built b = build(s, NO); std::string told, bad = inspect((const Node *)b.nodes.contents, b.count, s.v, told); if (!bad.empty()) stop(1, "NODES WRONG: %s", bad.c_str()); const Node &n = *(const Node *)b.nodes.contents; const uint8_t *y = (const uint8_t *)n.w; if (b.count != 9 || y[61] != 8) stop(1, "not one node with 8 leaves");
    puts("One inner node, 8 leaves. Expected of the first ray, which goes through all from left to right: word 0 = 80 (8 hits), word 1 = 1 (first child), word 3 = 0539771d (children 0 1 2 ... 7, the nearest highest, and 29, where it is); of ray 16, the other way: word 3 = fac6881d");
    auto near = [&](const Ray &r, int c, double grow, double &tn) { tn = r.lo; double tf = r.hi; for (int k = 0; k < 3; ++k) { const uint32_t q = (uint32_t)(y[4 + 2 * k] | y[5 + 2 * k] << 8) << 16; const double base = fl(q), unit = ldexp(1.0, y[58 + k] - 134), l = base + y[10 + 6 * c + k] * unit - grow, h = base + y[13 + 6 * c + k] * unit + grow, o = r.o[k], d = r.d[k]; if (d == 0) { if (o < l || o > h) return false; continue; } tn = std::max(tn, std::min((l - o) / d, (h - o) / d)); tf = std::min(tf, std::max((l - o) / d, (h - o) / d)); } return tn <= tf; };
    std::vector<uint32_t> soft; for (int c = 0; c < (chip ? 2 : 1); ++c) { const char *who = c ? "(c) CHIP" : "(b) software"; std::vector<uint32_t> w; long hits = 0, extra = 0, order = 0; for (uint32_t many : {1u, 64u}) { w = ask(pOne[c], b, std::vector<Ray>(s.rays.begin(), s.rays.begin() + many), std::vector<uint32_t>(many, 0), who); for (uint32_t i = 0; i < many; ++i) { const uint32_t *q = &w[6 * i], count = q[0] >> 4 & 15, x = q[3]; if (many == 64 && (i % 16 == 0 || verbose)) { printf("    %s ray %2u: %08x %08x %08x %08x %08x\n", who, i, q[0], q[1], q[2], q[3], q[4]); fflush(stdout); }
            if (c && q[5] != 1) stop(2, "the instruction was not there"); if (q[0] >> 9 & 1) stop(1, "ray %u: it takes the node for a leaf", i); if (count > 8) stop(1, "ray %u: %u children", i, count); uint32_t got = 0; double last = -INFINITY, t; if (count && q[1] != 1) stop(1, "ray %u: another first child", i); if (count && (x & 31) != 5 + 3 * count) stop(1, "ray %u: the place of the nearest child is %u, not %u", i, x & 31, 5 + 3 * count);
            for (uint32_t k = 0; k < count; ++k) { const uint32_t child = x >> (5 + 3 * count - 3 * k) & 7; if (got >> child & 1) stop(1, "ray %u: child %u twice", i, child); got |= 1u << child; if (!near(s.rays[i], child, 1e-4, t)) stop(1, "ray %u: child %u is not hit", i, child); if (many == 64) { ++hits; double e; extra += !near(s.rays[i], child, 0, e); if (t < last - 1e-3) ++order; last = std::max(last, t); } } for (int k = 0; k < 8; ++k) if (!(got >> k & 1) && near(s.rays[i], k, -1e-5, t)) stop(1, "ray %u: child %d is hit and was left out", i, k); } }
        long other = 0; if (c) for (size_t i = 0; i < 64; ++i) other += w[6 * i] != soft[6 * i] || ((w[6 * i] >> 4 & 15) && (w[6 * i + 1] != soft[6 * i + 1] || w[6 * i + 3] != soft[6 * i + 3])); else soft = w;
        printf("%s inner     %-13s 64 rays, %ld boxes hit, %ld only because of rounding, %ld not in order from near to far%s", order ? "BAD" : "ok ", who, hits, extra, order, c ? "" : "\n"); if (c) printf(", %ld of 64 results other than in software\n", other); if (order) stop(1, "order of the children"); }
    // Every leaf by itself, then the walk with 1 and with 64 rays.
    std::vector<Ray> r; std::vector<uint32_t> at; for (uint32_t k = 1; k <= 8; ++k) { const uint32_t p = ((const Node *)b.nodes.contents)[k].w[0]; const F3 c = (s.v[p * 3] + s.v[p * 3 + 1] + s.v[p * 3 + 2]) * (1 / 3.0f), o = c + F3{-3, 0.5f, 0.25f}; r.push_back({o, 0, c - o, INFINITY}); at.push_back(k); }
    std::vector<uint32_t> one[2]; for (int c = 0; c < (chip ? 2 : 1); ++c) { one[c] = ask(pOne[c], b, r, at, "leaves"); for (int k = 0; k < 8; ++k) { const uint32_t *q = &one[c][6 * k]; const uint32_t p = ((const Node *)b.nodes.contents)[k + 1].w[0]; if ((q[0] & 0x2f0) != 0x210 || q[1] != p || fabsf(fl(q[2]) - 1) > 1e-5f || fabsf(fl(q[3]) - 1 / 3.0f) > 1e-5f || fabsf(fl(q[4]) - 1 / 3.0f) > 1e-5f) stop(1, "%s, leaf %d: %08x %08x %g %g %g, right: 210 %x 1 0.3333 0.3333", c ? "(c) CHIP" : "(b) software", k + 1, q[0], q[1], fl(q[2]), fl(q[3]), fl(q[4]), p); } printf("ok  inner     %-13s each of the 8 leaves by itself\n", c ? "(c) CHIP" : "(b) software"); }
    std::vector<Hit> want(64); for (size_t i = 0; i < 64; ++i) { Hit h = {INFINITY, kNone, 0, 0, 0, 0}; for (uint32_t p = 0; p < 8; ++p) { const Meets m = meets(s.rays[i], &s.v[p * 3]); if (m.margin >= 0 && m.t > 0 && m.t < h.t) { h.t = (float)m.t; h.prim = p; const F3 &A = s.v[p * 3], &B = s.v[p * 3 + 1], &C = s.v[p * 3 + 2], &o = s.rays[i].o, &d = s.rays[i].d; double e1[3], e2[3], q[3], a11 = 0, a12 = 0, a22 = 0, b1 = 0, b2 = 0; for (int k = 0; k < 3; ++k) { e1[k] = (double)B[k] - A[k]; e2[k] = (double)C[k] - A[k]; q[k] = o[k] + m.t * d[k] - A[k]; a11 += e1[k] * e1[k]; a12 += e1[k] * e2[k]; a22 += e2[k] * e2[k]; b1 += e1[k] * q[k]; b2 += e2[k] * q[k]; } const double D = a11 * a22 - a12 * a12; h.u = (float)((b1 * a22 - b2 * a12) / D); h.v = (float)((b2 * a11 - b1 * a12) / D); } } want[i] = h; }
    id<MTLBuffer> rays = buf(s.rays.data(), s.rays.size() * sizeof(Ray)); walk(pWalk[0], "(b) software", s, b, rays, want, NO); if (chip) walk(pWalk[1], "(c) CHIP", s, b, rays, want, YES);
}
// ---- speed: the same rays through every walk, in turn, 5 times; 16 commands of 4096 rays each
static void speed_stage() {
    printf("%-22s %-13s %10s %12s   five runs, GPU ms for 65536 rays\n", "triangles, rays", "walk", "median ms", "million/s"); for (const char *name : {"65536", "1000000"}) { Scene s = scene(name); const BOOL api = pApi != nil; const Built b = build(s, api); std::string told, bad = inspect((const Node *)b.nodes.contents, b.count, s.v, told); if (!bad.empty()) stop(1, "NODES WRONG: %s", bad.c_str());
        for (int kind = 0; kind < 2; ++kind) { gS = 77 + kind; s.rays.clear(); if (kind) random_(s.rays, 65536, 4); else view(s.rays, 65536, 4); id<MTLBuffer> rays = buf(s.rays.data(), s.rays.size() * 32), out[4]; id<MTLComputePipelineState> k[4] = {pNothing, pApi, pWalk[0], chip ? pWalk[1] : nil}; const char *who[4] = {"no walk", "(a) today", "(b) software", "(c) CHIP"}; std::vector<double> ms[4];
            for (int i = 0; i < 4; ++i) out[i] = buf(nullptr, s.rays.size() * sizeof(Hit)); for (int run = 0; run < 5; ++run) for (int i = 0; i < 4; ++i) { if (!k[i]) continue; double t = 0; for (uint32_t from = 0; from < 65536; from += kSet) t += trace(k[i], b, rays, out[i], from, kSet, who[i]); ms[i].push_back(t); }
            for (int i = 0; i < 4; ++i) { if (!k[i]) { printf("%-22s %-13s %10s\n", (std::string(name) + (kind ? ", random" : ", parallel")).c_str(), who[i], "-"); continue; } std::vector<double> m = ms[i]; std::sort(m.begin(), m.end()); printf("%-22s %-13s %10.2f %12.1f  ", (std::string(name) + (kind ? ", random" : ", parallel")).c_str(), who[i], m[2], 65536e-3 / m[2]); for (double t : ms[i]) printf(" %.2f", t); puts(""); }
            const Hit *w = (const Hit *)out[1].contents; if (api) for (int i = 2; i < 4; ++i) if (k[i]) { Tally y; compare(s, s.rays.data(), (const Hit *)out[i].contents, w, s.rays.size(), who[i], y); tell(name, who[i], y); } }
        printf("build, %s triangles: tree %.1f ms, its 64 byte nodes %.1f ms more; the device's own structure %.1f ms (GPU)\n", name, b.treeMs, b.nodesMs, b.asMs); fflush(stdout); }
}

int main(int argc, char **argv) { @autoreleasepool {
    std::vector<std::string> stages; BOOL force = NO; for (int i = 1; i < argc; ++i) { const std::string a = argv[i]; if (a == "-chip") chip = YES; else if (a == "-force") force = YES; else if (a == "-v") verbose = YES; else if (a == "-ref" && i + 1 < argc) { if (!(fRef = fopen(argv[++i], "rb"))) stop(3, "no file %s", argv[i]); } else if (a == "-save" && i + 1 < argc) { if (!(fSave = fopen(argv[++i], "wb"))) stop(3, "cannot write"); } else if (a[0] == '-') stop(3, "what is %s?", a.c_str()); else stages.push_back(a); }
    const std::vector<std::string> small = {"n2", "n3", "n4", "n5", "n8", "n9", "n10", "n16", "n17", "n63", "n64", "n65", "n72", "n73", "n129", "n513"}, scenes = {"1", "1000", "65536", "1000000", "edges", "flat", "ends", "far"};
    if (stages.empty()) stop(3, "hw STAGE [-chip] [-ref FILE]: leaf inner small 1 1000 65536 1000000 edges flat ends far speed, or: software"); if (stages[0] == "software") { if (chip) stop(3, "software is without the chip"); stages = {"leaf", "inner", "small"}; stages.insert(stages.end(), scenes.begin(), scenes.end()); } if (chip && stages.size() > 1) stop(3, "one stage at a time with -chip");
    dev = MTLCreateSystemDefaultDevice(); queue = [dev newCommandQueue]; printf("%s, ray tracing %s\n", dev.name.UTF8String, dev.supportsRaytracing ? "YES" : "NO"); NSError *er = nil; MTLCompileOptions *co = [MTLCompileOptions new]; co.languageVersion = MTLLanguageVersion3_2;
    auto pipe = [&](id<MTLLibrary> l, NSString *n) { id<MTLFunction> f = [l newFunctionWithName:n]; NSError *er = nil; id<MTLComputePipelineState> p = f ? [dev newComputePipelineStateWithFunction:f error:&er] : nil; if (!p) stop(3, "%s: %s", n.UTF8String, er.localizedDescription.UTF8String); return p; };
    co.mathMode = MTLMathModeSafe; id<MTLLibrary> l = [dev newLibraryWithSource:[NSString stringWithFormat:@"%s%s", kWalk, kHardware] options:co error:&er]; if (!l) stop(3, "library: %s", er.localizedDescription.UTF8String);
    pThere = pipe(l, @"hw_there"); if (chip) { id<MTLBuffer> out = buf(nullptr, 16); *(uint32_t *)out.contents = 77; Args a{}; id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLComputeCommandEncoder> e = [c computeCommandEncoder]; [e setComputePipelineState:pThere]; [e setBytes:&a length:sizeof(a) atIndex:0]; [e setBuffer:out offset:0 atIndex:2]; [e dispatchThreads:MTLSizeMake(1, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)]; [e endEncoding]; finish(c, "hw_there");
        const uint32_t t = *(uint32_t *)out.contents; if (t != 1) stop(2, "THE INSTRUCTION IS NOT SWITCHED ON (%u): nothing was tried. NATIVE_METAL_RAY_TRACING=1 NATIVE_METAL_RAY_HARDWARE=1, and a driver that knows them", t); puts("the instruction is switched on"); }
    pLeaves = pipe(l, @"hw_leaves"); pNodes = pipe(l, @"hw_nodes"); pWalk[0] = pipe(l, @"hw_walk_soft"); pOne[0] = pipe(l, @"hw_one_soft"); if (chip) { pWalk[1] = pipe(l, @"hw_walk_chip"); pOne[1] = pipe(l, @"hw_one_chip"); }
    id<MTLLibrary> la = [dev newLibraryWithSource:@(kApi) options:co error:&er]; if (!la) stop(3, "library: %s", er.localizedDescription.UTF8String); pNothing = pipe(la, @"nothing"); if (dev.supportsRaytracing || force) pApi = pipe(la, @"api");
    builders = nm_ray_pipelines(dev, [NSData dataWithBytesNoCopy:(void *)kBuildLib length:sizeof(kBuildLib) freeWhenDone:NO], &er); if (!builders) stop(3, "build kernels: %s", er.localizedDescription.UTF8String);
    for (const std::string &x : stages) { if (x == "leaf") leaf_stage(); else if (x == "inner") inner_stage(); else if (x == "small") for (auto &n : small) run_scene(n); else if (x == "speed") speed_stage(); else run_scene(x); }
    if (fSave) fclose(fSave); printf("RESULT: %ld rays compared, %ld wrong, longest command %.2f ms\n", total, totalWrong, longest); return 0;
} }
