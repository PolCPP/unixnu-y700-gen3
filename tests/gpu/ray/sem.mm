// sem - scenes that exercise the rules of Metal ray tracing (step A: triangles, one level of instances, compute, no function table).
// Ways: api (the device's ray tracing) and own (our builder and walk as plain shaders; needs no ray tracing support at all).
//   sem [-api] [-own] [-force] [-save FILE] [-ref FILE] [-only SCENE[,SCENE...]] [-v]      exit 0 right, 1 wrong, 2 the device reports no ray tracing
// -only NAMES lists the scenes when a name is unknown. The test ends with the first job that the GPU does not finish.
// Our driver divides long jobs of the api by itself; own is divided here: the builder like in the driver, the rays by 1024.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import "RayBuild.h"
#include <cmath>
#include <functional>
#include <string>
#include <simd/simd.h>
#include "texts.h" // kSem, kWalk, kBuild
static const unsigned char kBuildLib[] = {
#include "ray_build.inc"
};
struct F3 { float x, y, z; };
struct TRay { F3 o; float lo; F3 d; float hi; };
struct TPar { uint32_t mode, mask, tcull, ocull, force, ccw, any, policy; };
struct TOut { uint32_t type; float t; uint32_t prim, geo, inst, user, front, cand, sum, steps; float u, v; F3 oo, od; float m[24]; float least; uint32_t pad; };
static_assert(sizeof(TOut) == 176);
@interface Fake : NSObject { @public id<MTLBuffer> b; } @end
@implementation Fake - (MTLResourceID)gpuResourceID { MTLResourceID r; uint64_t a = b.gpuAddress; memcpy(&r, &a, 8); return r; } @end

static uint32_t gS = 1; static uint32_t rnd() { gS ^= gS << 13; gS ^= gS >> 17; gS ^= gS << 5; return gS; }
static float fr(float a, float b) { return a + (b - a) * (float)(rnd() >> 8) / 16777216.0f; }
static F3 v3(float a, float b) { float x = fr(a, b), y = fr(a, b), z = fr(a, b); return {x, y, z}; }
static F3 operator+(F3 a, F3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; } static F3 operator-(F3 a, F3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static id<MTLDevice> dev; static id<MTLCommandQueue> queue; static BOOL verbose;
static NSArray *kernels;
static id<MTLBuffer> buf(const void *p, size_t n, size_t before = 0) { id<MTLBuffer> b = [dev newBufferWithLength:std::max<size_t>(n + before, 16) options:MTLResourceStorageModeShared]; if (n) memcpy((char *)b.contents + before, p, n); return b; }

typedef MTLAccelerationStructureTriangleGeometryDescriptor TG;
static TG *soup(std::vector<F3> &v, BOOL opaque) { TG *g = [TG descriptor]; g.vertexBuffer = buf(v.data(), v.size() * 12); g.vertexStride = 12; g.triangleCount = v.size() / 3; g.opaque = opaque; return g; }
static std::vector<F3> tris(int n, float space, float size) { std::vector<F3> v; for (int i = 0; i < n; ++i) { F3 c = v3(-space, space); for (int k = 0; k < 3; ++k) v.push_back(c + v3(-size, size)); } return v; }
static MTLPrimitiveAccelerationStructureDescriptor *prim(NSArray *g) { auto d = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; d.geometryDescriptors = g; return d; }
static TG *grid(int n, int isize, BOOL opaque, size_t voff, size_t ioff, NSUInteger stride) { // height field over [-4,4]^2
    std::vector<char> v((n + 1) * (n + 1) * stride + voff, 0x7f); std::vector<uint32_t> ix;
    for (int y = 0; y <= n; ++y) for (int x = 0; x <= n; ++x) { float X = 8.0f * x / n - 4, Y = 8.0f * y / n - 4; F3 p = {X, Y, sinf(X * 2.1f) * cosf(Y * 1.7f) * 0.8f}; memcpy(&v[voff + (y * (n + 1) + x) * stride], &p, 12); }
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { uint32_t a = y * (n + 1) + x, b = a + 1, c = a + n + 1, d = c + 1; for (uint32_t k : {a, b, c, b, d, c}) ix.push_back(k); }
    std::vector<uint16_t> s(ix.begin(), ix.end());
    TG *g = [TG descriptor]; g.vertexBuffer = buf(v.data(), v.size()); g.vertexBufferOffset = voff; g.vertexStride = stride; g.indexType = isize == 2 ? MTLIndexTypeUInt16 : MTLIndexTypeUInt32;
    g.indexBuffer = isize == 2 ? buf(s.data(), s.size() * 2, ioff) : buf(ix.data(), ix.size() * 4, ioff); g.indexBufferOffset = ioff; g.triangleCount = ix.size() / 3; g.opaque = opaque; return g;
}
struct Scene { std::string name; std::vector<MTLPrimitiveAccelerationStructureDescriptor *> prims; int instances = 0; int type = 0; float size = 5; std::vector<TRay> rays; std::function<void(int, float *, uint32_t *, uint32_t *, uint32_t *)> place; };
struct Var { const char *name; TPar p; float lo = 0, hi = INFINITY; };
static std::vector<Var> variants(BOOL inst) {
    std::vector<Var> v = {{"closest", {0, 255, 0, 0, 0, 0, 0, 1}}, {"intersect", {1, 255, 0, 0, 0, 0, 0, 0}}, {"count", {0, 255, 0, 0, 2, 0, 0, 0}}, {"flags count", {0, 255, 0, 0, 0, 0, 0, 0}}, {"some", {0, 255, 0, 0, 0, 0, 0, 2}},
        {"any", {0, 255, 0, 0, 0, 0, 1, 1}}, {"any intersect", {1, 255, 0, 0, 0, 0, 1, 0}}, {"cull front", {0, 255, 1, 0, 0, 0, 0, 1}}, {"cull back", {1, 255, 2, 0, 0, 0, 0, 0}}, {"cull front ccw", {1, 255, 1, 0, 0, 1, 0, 0}}, {"cull back ccw", {0, 255, 2, 0, 0, 1, 0, 1}},
        {"cull opaque", {0, 255, 0, 1, 0, 0, 0, 1}}, {"cull non-opaque", {1, 255, 0, 2, 0, 0, 0, 0}}, {"cull opaque, all opaque", {1, 255, 0, 1, 1, 0, 0, 0}}, {"cull non-opaque, none opaque", {0, 255, 0, 2, 2, 0, 0, 1}}, {"all opaque", {0, 255, 0, 0, 1, 0, 0, 0}},
        {"i cull opaque", {1, 255, 0, 1, 0, 0, 0, 0}}, {"i cull opaque, none opaque", {1, 255, 0, 1, 2, 0, 0, 0}}, {"i cull non-opaque, none opaque", {1, 255, 0, 2, 2, 0, 0, 0}}, {"i none opaque", {1, 255, 0, 0, 2, 0, 0, 0}}, {"q cull non-opaque", {0, 255, 0, 2, 0, 0, 0, 1}}, {"q cull opaque, none opaque", {0, 255, 0, 1, 2, 0, 0, 1}},
        {"limits", {0, 255, 0, 0, 0, 0, 0, 1}, 1.5f, 4.0f}, {"limits any", {1, 255, 0, 0, 0, 0, 1, 0}, 2.0f, 3.0f}, {"limits count", {0, 255, 0, 0, 2, 0, 0, 0}, 1.0f, 5.0f}};
    if (inst) for (uint32_t m : {1u, 2u, 6u, 0u, 0xffffffffu}) v.push_back({"mask", {m & 1, m, 0, 0, 0, 0, 0, 1}});
    return v;
}
static std::vector<TRay> rays(int n, float s) {
    std::vector<TRay> r; for (int i = 0; i < n; ++i) { F3 o = v3(-1.6f * s, 1.6f * s), to = v3(-s, s), d = to - o; if (i % 8 == 1) { o = v3(-s, s); d = {0, 0, 0}; (&d.x)[i / 8 % 3] = i & 16 ? 1.0f : -1.0f; } if (i % 8 == 2) d = {d.x * 1e-3f, d.y * 1e-3f, d.z * 1e-3f}; r.push_back({o, 0, d, INFINITY}); } return r;
}
static BOOL million; // the scene of that name, only when asked for: it is not in the file
static std::vector<Scene> scenes() {
    std::vector<Scene> s; const int N = 4096; auto tint = [](float *m, F3 c) { m[9] = c.x; m[10] = c.y; m[11] = c.z; };
    { Scene a; a.name = "one"; std::vector<F3> v = {{-2, -2, 0}, {2, -2, 0}, {0, 3, 0.5f}}; a.prims = {prim(@[soup(v, YES)])}; a.size = 2; a.rays = rays(N, 2); s.push_back(a); }
    { Scene a; a.name = "ends"; std::vector<F3> v = {{-2, -2, 2}, {2, -2, 2}, {0, 3, 2}}; a.prims = {prim(@[soup(v, YES)])}; // a hit at exactly 2: which ends count, and invalid rays
      float N1 = nextafterf(2, 3), N0 = nextafterf(2, 1); for (auto e : std::vector<std::pair<float, float>>{{0, 2}, {2, 9}, {2, 2}, {N1, 9}, {0, N0}, {0, INFINITY}, {-1, 9}, {3, 1}, {NAN, 9}, {0, NAN}, {INFINITY, INFINITY}, {0, -1}}) a.rays.push_back({{0.1f, 0.1f, 0}, e.first, {0, 0, 1}, e.second});
      for (F3 d : std::vector<F3>{{0, 0, 0}, {NAN, 0, 1}, {0, 0, INFINITY}, {0, 0, -1}, {0, 0, 1e-6f}, {0, 0, 1e6f}}) a.rays.push_back({{0.1f, 0.1f, 0}, 0, d, INFINITY}); a.rays.push_back({{NAN, 0, 0}, 0, {0, 0, 1}, INFINITY}); a.rays.push_back({{0, 0, INFINITY}, 0, {0, 0, 1}, INFINITY}); s.push_back(a); }
    { Scene a; a.name = "empty"; std::vector<F3> v; TG *g = [TG descriptor]; g.vertexBuffer = buf("", 0); g.triangleCount = 0; a.prims = {prim(@[g])}; a.rays = rays(256, 2); s.push_back(a); }
    { Scene a; a.name = "indexed16"; a.prims = {prim(@[grid(40, 2, YES, 64, 6, 20)])}; a.rays = rays(N, 4); s.push_back(a); }
    { Scene a; a.name = "indexed32 matrix"; TG *g = grid(24, 4, NO, 0, 12, 12), *h = grid(30, 4, YES, 256, 0, 32); float m[12] = {0.6f, 0.2f, 0, -0.3f, 0.7f, 0.1f, 0, 0, -0.9f, 0.5f, -0.2f, 1.7f}; h.transformationMatrixBuffer = buf(m, 48, 16); h.transformationMatrixBufferOffset = 16; a.prims = {prim(@[g, h])}; a.rays = rays(N, 4); s.push_back(a); }
    { Scene a; a.name = "opaque and not"; auto x = tris(900, 3, 0.7f), y = tris(1100, 3, 0.6f), z = tris(3, 3, 2); a.prims = {prim(@[soup(x, YES), soup(y, NO), soup(z, NO)])}; a.rays = rays(N, 3); s.push_back(a); }
    { Scene a; a.name = "same middle"; std::vector<F3> v; for (int i = 0; i < 300; ++i) { F3 p = v3(-2, 2), q = v3(-2, 2); v.push_back(p); v.push_back(q); v.push_back(F3{0, 0, 0} - (p + q)); } a.prims = {prim(@[soup(v, NO)])}; a.rays = rays(N, 2); s.push_back(a); }
    { Scene a; a.name = "nan, thin"; auto v = tris(600, 3, 0.8f); for (int i = 0; i < 600; ++i) { if (i % 5 == 1) v[i * 3 + i % 3].y = NAN; if (i % 5 == 2) v[i * 3 + 1] = v[i * 3]; if (i % 5 == 3) v[i * 3 + 2] = {(v[i * 3].x + v[i * 3 + 1].x) / 2, (v[i * 3].y + v[i * 3 + 1].y) / 2, (v[i * 3].z + v[i * 3 + 1].z) / 2}; } a.prims = {prim(@[soup(v, YES)])}; a.rays = rays(N, 3); s.push_back(a); }
    { Scene a; a.name = "flat, far"; std::vector<F3> v; for (int i = 0; i < 400; ++i) { F3 c = v3(-3, 3); for (int k = 0; k < 3; ++k) { F3 p = c + v3(-.5f, .5f); v.push_back({p.x + 1000, p.y - 2000, 500 + i * 0.01f}); } } a.prims = {prim(@[soup(v, YES)])}; a.rays = rays(N, 3); for (auto &r : a.rays) r.o = r.o + F3{1000, -2000, 500}; s.push_back(a); }
    { Scene a; a.name = "100000"; auto x = tris(60000, 4, 0.05f); TG *g = grid(142, 4, YES, 0, 0, 12); a.prims = {prim(@[g, soup(x, YES)])}; a.rays = rays(16384, 4); s.push_back(a); }
    auto three = [] { auto x = tris(200, 1, 0.3f), y = tris(1, 1, 1), z = tris(40, 1, 0.8f), w = tris(30, 1, 0.8f); return std::vector<MTLPrimitiveAccelerationStructureDescriptor *>{prim(@[soup(x, YES)]), prim(@[soup(y, NO)]), prim(@[soup(z, NO), soup(w, YES)])}; };
    for (int type : {0, 1, 3}) { Scene a; a.name = std::string("instances ") + (type == 0 ? "plain" : type == 1 ? "user id" : "indirect"); a.prims = three(); a.type = type; a.instances = type == 1 ? 150 : 40; a.rays = rays(N, 4);
      a.place = [tint](int i, float *m, uint32_t *opt, uint32_t *mask, uint32_t *which) { for (int k = 0; k < 9; ++k) m[k] = fr(-1, 1); if (i % 7 == 3) for (int k = 0; k < 9; ++k) m[k] = k % 4 == 0 ? (k ? 1 : -1) : 0; tint(m, v3(-4, 4)); *opt = rnd() & 3; if (i % 3 == 0) *opt |= 4; if (i % 5 == 0) *opt = (*opt & 3) | 8; *mask = i % 4 == 3 ? 255 : 1u << i % 4; *which = i % 3; }; s.push_back(a); }
    { Scene a; a.name = "instances flat"; a.prims = three(); a.type = 1; a.instances = 9; a.rays = rays(N, 4); a.place = [tint](int i, float *m, uint32_t *opt, uint32_t *mask, uint32_t *which) { for (int k = 0; k < 9; ++k) m[k] = k % 4 == 0 ? 1 : 0; if (i % 3 == 1) m[4] = 0; if (i % 3 == 2) m[8] = 1e-3f; tint(m, v3(-3, 3)); *opt = 0; *mask = 255; *which = i % 2 * 2; }; s.push_back(a); }
    { Scene a; a.name = "instances one"; a.prims = three(); a.type = 0; a.instances = 1; a.size = 1; a.rays = rays(N, 1); a.place = [tint](int, float *m, uint32_t *opt, uint32_t *mask, uint32_t *which) { for (int k = 0; k < 9; ++k) m[k] = k % 4 == 0; tint(m, {0, 0, 0}); *opt = 0; *mask = 0x100; *which = 0; }; s.push_back(a); }
    { Scene a; a.name = "instances none"; a.prims = three(); a.type = 0; a.instances = 0; a.place = [](int, float *, uint32_t *, uint32_t *, uint32_t *) {}; a.rays = rays(256, 1); s.push_back(a); }
    if (million) { Scene a; a.name = "million"; auto x = tris(500000, 4, 0.02f); TG *g = grid(500, 4, YES, 0, 0, 12); a.prims = {prim(@[g, soup(x, YES)])}; a.rays = rays(16384, 4); s.push_back(a); }
    return s;
}
// Looks at a finished structure: every leaf there once, every box around what is below it, all in order.
static std::string check(const char *b, size_t size) {
    struct H { uint32_t magic, kind, n, slots; uint64_t bytes, r; F3 lo; uint32_t a; F3 hi; uint32_t c; }; const H &h = *(const H *)b; struct N { F3 lo; uint32_t order; F3 hi; uint32_t pad; }; struct T { F3 v; uint32_t a; }; const N *nd = (const N *)(b + 128);
    if (h.magic != 0x31745952 || h.bytes != size) return "header"; const size_t lb = h.kind ? 128 : 48; const char *leaf = b + 128 + 32ull * h.slots; std::vector<uint64_t> seen; double area = 0, root = 0; auto has = [](const F3 &lo, const F3 &hi, const F3 &p) { return p.x >= lo.x && p.y >= lo.y && p.z >= lo.z && p.x <= hi.x && p.y <= hi.y && p.z <= hi.z; };
    for (uint32_t i = 0; i < h.n; ++i) { const uint32_t *w = (const uint32_t *)(leaf + lb * i); seen.push_back(h.kind ? w[29] : (uint64_t)w[7] << 32 | w[3]); } std::sort(seen.begin(), seen.end()); if (std::unique(seen.begin(), seen.end()) != seen.end()) return "a leaf twice";
    for (uint32_t i = 1; i < h.slots; ++i) { const N &x = nd[i]; bool none = x.lo.x > x.hi.x; F3 e = x.hi - x.lo; double a = none ? 0 : e.x * e.y + e.y * e.z + e.z * e.x; area += a; if (i == 1) root = a;
        for (uint32_t c : {2 * i, 2 * i + 1}) { if (c < h.slots) { if (nd[c].lo.x <= nd[c].hi.x && (none || !has(x.lo, x.hi, nd[c].lo) || !has(x.lo, x.hi, nd[c].hi))) return "a box outside its parent"; } else if (!h.kind && c - h.slots < h.n) { const T *t = (const T *)(leaf + 48ull * (c - h.slots)); bool fin = true; for (int k = 0; k < 3; ++k) fin = fin && std::isfinite(t[k].v.x + t[k].v.y + t[k].v.z); if (fin) for (int k = 0; k < 3; ++k) if (none || !has(x.lo, x.hi, t[k].v)) return "a triangle outside its box"; } } }
    char t[96]; snprintf(t, sizeof(t), "ok, %u leaves, %zu bytes, cost %.1f", h.n, size, root ? area / root : 0); return t;
}
// Every triangle in double precision: how many lie in the open interval, and how near the nearest decision was (to an edge, relative).
static void exact(const char *b, const TRay &r, std::string &out, uint32_t *cnt, uint32_t *sum, bool *near) { *sum = 0; *near = false; // near: a decision that single precision cannot be sure of; a nearly flat instance (small volume) makes every rounding larger
    const uint32_t *h = (const uint32_t *)b; const char *leaf = b + 128 + 32ull * h[3]; int count = 0; double least = 1; char t[200] = "";
    auto prims = [&](const char *q, const double *o, const double *d, int inst, double scale) { const uint32_t *g = (const uint32_t *)q; const float *l = (const float *)(q + 128 + 32ull * g[3]);
        for (uint32_t i = 0; i < g[2]; ++i, l += 12) { double e1[3], e2[3], s[3], p[3], c[3]; for (int k = 0; k < 3; ++k) { e1[k] = (double)l[4 + k] - l[k]; e2[k] = (double)l[8 + k] - l[k]; s[k] = o[k] - l[k]; }
            auto cr = [](const double *a, const double *b, double *x) { for (int k = 0; k < 3; ++k) x[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3]; }; auto dt = [](const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
            cr(d, e2, p); double det = dt(e1, p), u = dt(s, p) / det; cr(s, e1, c); double v = dt(d, c) / det, T = dt(e2, c) / det, m = std::min({u, v, 1 - u - v}); if (T <= r.lo || T >= r.hi) continue; if (fabs(m) < std::max(1e-4, std::min(1e-2, 2e-6 / fabs(scale)))) *near = true; if (m > 0) { ++count; const uint32_t c_ = ((const uint32_t *)l)[3]; *sum += c_ * 2654435761u ^ c_; } if (fabs(m) < fabs(least)) { least = m; snprintf(t, sizeof(t), "exact %%d; nearest an edge: prim %u inst %d at %.1e, t %.6g, size of the instance's volume %.1e", l[3] == l[3] ? ((uint32_t *)l)[3] : ((uint32_t *)l)[3], inst, m, T, scale); } } };
    double o[3] = {r.o.x, r.o.y, r.o.z}, d[3] = {r.d.x, r.d.y, r.d.z}; if (!h[1]) prims(b, o, d, -1, 1); else for (uint32_t i = 0; i < h[2]; ++i, leaf += 128) { const float *w = (const float *)leaf + 12; const uint32_t *x = (const uint32_t *)leaf; uint64_t a; memcpy(&a, leaf + 96, 8); if (!a) continue; const char *child = nullptr; extern NSMutableArray *gKids; for (Fake *f in gKids) if (f->b.gpuAddress == a) child = (const char *)f->b.contents; if (!child) continue;
        double M[3][3], I[3][3], T[3]; for (int k = 0; k < 3; ++k) { for (int j = 0; j < 3; ++j) M[k][j] = w[4 * k + j]; T[k] = w[4 * k + 3]; } double D = 0; for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) { I[j][k] = M[(k + 1) % 3][(j + 1) % 3] * M[(k + 2) % 3][(j + 2) % 3] - M[(k + 1) % 3][(j + 2) % 3] * M[(k + 2) % 3][(j + 1) % 3]; } for (int j = 0; j < 3; ++j) D += M[0][j] * I[j][0]; double oo[3] = {}, dd[3] = {}; for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) { oo[k] += I[k][j] / D * (o[j] - T[j]); dd[k] += I[k][j] / D * d[j]; } prims(child, oo, dd, x[29], D); }
    char q[300]; snprintf(q, sizeof(q), t[0] ? t : "exact %d", count); out = q; *cnt = count;
}
NSMutableArray *gKids;
static BOOL done(id<MTLCommandBuffer> c, const char *what) { [c commit]; [c waitUntilCompleted]; if (verbose) printf("  %s: GPU %.2f ms\n", what, (c.GPUEndTime - c.GPUStartTime) * 1e3); if (c.status == MTLCommandBufferStatusCompleted) return YES; printf("  %s FAILED: %s\n", what, c.error.localizedDescription.UTF8String); return NO; }
static id make(BOOL own, MTLAccelerationStructureDescriptor *d, NSArray *kids) { // kids: [id]
    if (own) {
        NMRayPlan p; if (NSString *why = nm_ray_plan(d, YES, p)) { printf("  plan: %s\n", why.UTF8String); return nil; }
        id<MTLBuffer> o = [dev newBufferWithLength:p.bytes options:MTLResourceStorageModeShared], s = [dev newBufferWithLength:p.scratch options:MTLResourceStorageModePrivate], a = nil;
        memset(o.contents, 0xee, o.length);
        if (kids.count) { a = [dev newBufferWithLength:kids.count * 8 options:MTLResourceStorageModeShared]; for (NSUInteger i = 0; i < kids.count; ++i) ((uint64_t *)a.contents)[i] = ((Fake *)kids[i])->b.gpuAddress; }
        __block id<MTLCommandBuffer> c = nil; __block id<MTLComputeCommandEncoder> e = nil; __block uint64_t work = 0; __block BOOL good = YES;
        nm_ray_encode(^(uint64_t more) { if (e && work + more > kNMRayJobWork) { [e endEncoding]; e = nil; good = good && done(c, "own build"); work = 0; } if (!e) { c = [queue commandBuffer]; e = [c computeCommandEncoder]; for (Fake *k in kids) [e useResource:k->b usage:MTLResourceUsageRead]; } work += more; return e; }, kernels, p, a, o, 0, s, 0);
        [e endEncoding]; if (!good || !done(c, "own build")) return nil; std::string c_ = check((const char *)o.contents, o.length); if (verbose) printf("  tree: %s\n", c_.c_str()); if (c_.compare(0, 2, "ok")) { printf("  TREE WRONG: %s\n", c_.c_str()); return nil; } Fake *f = [Fake new]; f->b = o; return f;
    }
    MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:d]; id<MTLAccelerationStructure> a = [dev newAccelerationStructureWithSize:z.accelerationStructureSize]; id<MTLBuffer> s = [dev newBufferWithLength:std::max<NSUInteger>(z.buildScratchBufferSize, 16) options:MTLResourceStorageModePrivate], n = [dev newBufferWithLength:16 options:MTLResourceStorageModeShared];
    if (!a) { printf("  no acceleration structure (size %lu)\n", (unsigned long)z.accelerationStructureSize); return nil; }
    id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLAccelerationStructureCommandEncoder> e = [c accelerationStructureCommandEncoder]; [e buildAccelerationStructure:a descriptor:d scratchBuffer:s scratchBufferOffset:0]; [e writeCompactedAccelerationStructureSize:a toBuffer:n offset:0]; [e endEncoding]; if (!done(c, "build")) return nil;
    uint32_t size = *(uint32_t *)n.contents; if (!size || size > z.accelerationStructureSize) { printf("  compacted size %u of %lu\n", size, (unsigned long)z.accelerationStructureSize); return nil; }
    id<MTLAccelerationStructure> b = [dev newAccelerationStructureWithSize:size]; c = [queue commandBuffer]; e = [c accelerationStructureCommandEncoder]; [e copyAndCompactAccelerationStructure:a toAccelerationStructure:b]; [e endEncoding]; return done(c, "compact") ? b : nil;
}
static const size_t kEvery = 13; // the file holds every 13th ray
int main(int argc, char **argv) { @autoreleasepool {
    BOOL api = NO, own = NO, force = NO; const char *save = nullptr, *ref = nullptr; std::vector<std::string> only;
    for (int i = 1; i < argc; ++i) { std::string a = argv[i]; if (a == "-api") api = YES; else if (a == "-own") own = YES; else if (a == "-force") force = YES; else if (a == "-v") verbose = YES; else if (i + 1 < argc && a == "-save") save = argv[++i]; else if (i + 1 < argc && a == "-ref") ref = argv[++i]; else if (i + 1 < argc && a == "-only") { std::string x = argv[++i]; if (x == "@SCENE" && getenv("SCENE")) { only.push_back(getenv("SCENE")); continue; } for (size_t p = 0, q; p <= x.size(); p = q + 1) { q = std::min(x.find(',', p), x.size()); only.push_back(x.substr(p, q - p)); } } else { puts("usage: sem [-api] [-own] [-force] [-save FILE] [-ref FILE] [-only SCENE[,SCENE...]] [-v]"); return 3; } }
    if (!api && !own) api = own = YES;
    if (ref && million) { puts("the scene million is not in the reference file"); return 3; }
    for (auto &name : only) { million = million || name == "million"; bool known = false; std::string all; for (Scene &s : [] { dev = MTLCreateSystemDefaultDevice(); return scenes(); }()) { known = known || s.name == name; all += "\n  " + s.name; } if (!known) { printf("no scene %s; there are:%s\n", name.c_str(), all.c_str()); return 3; } } gS = 1;
    dev = MTLCreateSystemDefaultDevice(); queue = [dev newCommandQueue]; int code = 0; printf("%s, ray tracing %s\n", dev.name.UTF8String, dev.supportsRaytracing ? "YES" : "NO");
    if (api && !dev.supportsRaytracing && !force) { puts("LACKS: ray tracing; api skipped (-force tries anyway)"); api = NO; code = 2; }
    NSError *er = nil; id<MTLComputePipelineState> ps[2][2][2] = {};
    for (int o = 0; o < 2; ++o) for (int in = 0; in < 2; ++in) { if (o ? !own : !api) continue;
        NSString *src = [NSString stringWithFormat:@"%s\n#define INST %d\n%s", o ? kWalk : "#include <metal_stdlib>\nusing namespace metal;\n", in, kSem]; if (o) src = [@"#define OWN 1\n" stringByAppendingString:src];
        MTLCompileOptions *co = [MTLCompileOptions new]; co.languageVersion = MTLLanguageVersion3_2; id<MTLLibrary> l = [dev newLibraryWithSource:src options:co error:&er]; if (!l) { printf("library: %s\n", er.localizedDescription.UTF8String); return 1; }
        int k = 0; for (NSString *n in @[@"trace_query", @"trace_intersect"]) { ps[o][in][k] = [dev newComputePipelineStateWithFunction:[l newFunctionWithName:n] error:&er]; if (!ps[o][in][k]) { printf("%s %s: %s\n", o ? "own" : "api", n.UTF8String, er.localizedDescription.UTF8String); return 1; } ++k; } }
    if (own) { kernels = nm_ray_pipelines(dev, [NSData dataWithBytesNoCopy:(void *)kBuildLib length:sizeof(kBuildLib) freeWhenDone:NO], &er); if (!kernels) { printf("build kernels: %s\n", er.localizedDescription.UTF8String); return 1; } }
    FILE *fs = save ? fopen(save, "wb") : nullptr, *fr_ = ref ? fopen(ref, "rb") : nullptr; if (ref && !fr_) { puts("no reference file"); return 3; }
    double longest = 0; long wrong = 0, edges = 0, rounding = 0, hits = 0, total = 0;
    int index = 0;
    for (Scene &s : [] { return scenes(); }()) { gS = 1000 + index++; const BOOL inst = (bool)s.place;
        // Instances are drawn once, so that every way sees the same.
        std::vector<char> raw; const size_t st = s.type == 0 ? 64 : s.type == 1 ? 72 : 80; raw.resize(std::max<size_t>(s.instances * st, 80)); std::vector<uint32_t> which(s.instances);
        for (int i = 0; i < s.instances; ++i) { float m[12]; uint32_t opt, mask; s.place(i, m, &opt, &mask, &which[i]); char *p = &raw[i * st]; memcpy(p, m, 48); uint32_t w[8] = {opt, mask, 0, which[i], 7000u + i * 3}; if (s.type == 3) w[3] = 7000u + i * 3; memcpy(p + 48, w, s.type == 0 ? 16 : s.type == 1 ? 20 : 16); }
        const bool run = only.empty() || std::find(only.begin(), only.end(), s.name) != only.end(); id top[2] = {}; NSMutableArray *kids[2] = {[NSMutableArray array], [NSMutableArray array]};
        if (run) for (int o = 0; o < 2; ++o) { if (o ? !own : !api) continue; if (verbose) printf("%s %s\n", s.name.c_str(), o ? "own" : "api");
            for (auto *d : s.prims) { id a = make(o, d, nil); if (!a) { printf("%-18s BUILD FAILED\n", s.name.c_str()); return 1; } [kids[o] addObject:a]; }
            if (inst) { std::vector<char> r = raw; if (s.type == 3) for (int i = 0; i < s.instances; ++i) { MTLResourceID id_ = [(id<MTLAccelerationStructure>)kids[o][which[i]] gpuResourceID]; memcpy(&r[i * st + 64], &id_, 8); }
                auto d = [MTLInstanceAccelerationStructureDescriptor descriptor]; d.instanceDescriptorBuffer = buf(r.data(), r.size(), 32); d.instanceDescriptorBufferOffset = 32; d.instanceDescriptorStride = st; d.instanceCount = s.instances; d.instanceDescriptorType = (MTLAccelerationStructureInstanceDescriptorType)s.type; d.instancedAccelerationStructures = (NSArray *)kids[o]; top[o] = make(o, d, kids[o]); if (!top[o]) { printf("%-18s BUILD FAILED\n", s.name.c_str()); return 1; } }
            else top[o] = kids[o][0]; }
        for (const Var &v : variants(inst)) { const size_t n = s.rays.size(); std::vector<TRay> r = s.rays; if (v.lo != 0 || v.hi != INFINITY) for (auto &x : r) { float len = sqrtf(x.d.x * x.d.x + x.d.y * x.d.y + x.d.z * x.d.z); if (s.name == "ends") break; x.lo = v.lo / len; x.hi = v.hi / len; }
            std::vector<TOut> res[3]; if (fr_) { res[2].resize(n); for (size_t i = 0; i < n; i += kEvery) if (fread(&res[2][i], sizeof(TOut), 1, fr_) != 1) { puts("reference file too short"); return 3; } }
            if (!run) continue; id<MTLBuffer> rb = buf(r.data(), n * sizeof(TRay)); double ms[2] = {};
            for (int o = 0; o < 2; ++o) { if (o ? !own : !api) continue; id<MTLBuffer> out = [dev newBufferWithLength:n * sizeof(TOut) options:MTLResourceStorageModeShared]; memset(out.contents, 0xcd, out.length); const size_t slice = o ? 1024 : n;
                for (size_t at = 0; at < n; at += slice) { id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLComputeCommandEncoder> e = [c computeCommandEncoder]; [e setComputePipelineState:ps[o][inst][v.p.mode]];
                    if (o) { uint64_t a = ((Fake *)top[1])->b.gpuAddress; [e setBytes:&a length:8 atIndex:0]; [e useResource:((Fake *)top[1])->b usage:MTLResourceUsageRead]; for (Fake *k in kids[1]) [e useResource:k->b usage:MTLResourceUsageRead]; }
                    else { [e setAccelerationStructure:top[0] atBufferIndex:0]; for (id k in kids[0]) [e useResource:k usage:MTLResourceUsageRead]; }
                    [e setBuffer:rb offset:at * sizeof(TRay) atIndex:1]; [e setBytes:&v.p length:sizeof(v.p) atIndex:2]; [e setBuffer:out offset:at * sizeof(TOut) atIndex:3]; [e dispatchThreads:MTLSizeMake(std::min(slice, n - at), 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; [c commit]; [c waitUntilCompleted];
                    if (c.status != MTLCommandBufferStatusCompleted) { printf("%s, %s, %s, rays from %zu on FAILED: %s\nSTOPPED after %ld rays compared, %ld wrong\n", s.name.c_str(), v.name, o ? "own" : "api", at, c.error.localizedDescription.UTF8String, total, wrong); return 1; }
                    const double t = (c.GPUEndTime - c.GPUStartTime) * 1e3; ms[o] += t; longest = std::max(longest, t); }
                res[o].assign((TOut *)out.contents, (TOut *)out.contents + n); }
            if (fs && api) { for (auto &x : res[0]) x.steps = 0; for (size_t i = 0; i < n; i += kEvery) fwrite(&res[0][i], sizeof(TOut), 1, fs); }
            if (getenv("COUNT") && !inst && own) { const char *b = (const char *)((Fake *)top[1])->b.contents; uint32_t slots = ((uint32_t *)b)[3], cnt = ((uint32_t *)b)[2]; const float *nd = (const float *)(b + 128); double sum = 0, cpu = 0; for (size_t i = 0; i < std::min<size_t>(n, 300); ++i) { uint32_t want = 1; for (uint32_t k = 1; k < slots; ++k) { const float *x = nd + 8 * k; double tn = r[i].lo, tf = res[1][i].type ? res[1][i].t : r[i].hi; const float *o = &r[i].o.x, *d = &r[i].d.x; for (int q = 0; q < 3; ++q) { double u = (x[q] - (double)o[q]) / d[q], v_ = (x[4 + q] - (double)o[q]) / d[q]; if (std::isnan(u) || std::isnan(v_)) continue; tn = std::max(tn, std::min(u, v_)); tf = std::min(tf, std::max(u, v_)); } if (x[0] <= x[4] && tn <= tf) want += 2; } sum += res[1][i].steps; cpu += want; if (i < 6) printf("   ray %zu steps %u, boxes say %u\n", i, res[1][i].steps, want); } printf("  mean steps %.0f, boxes %.0f (%u leaves)\n", sum / std::min<size_t>(n, 300), cpu / std::min<size_t>(n, 300), cnt); }
            for (auto [a, b] : std::vector<std::pair<int, int>>{{1, 0}, {1, 2}, {0, 2}}) { if (res[a].empty() || res[b].empty()) continue; long w = 0, ed = 0, ro = 0, h = 0, first = -1; double dt = 0, duv = 0, dm = 0; uint32_t steps = 0;
                for (size_t i = 0; i < n; i += b == 2 ? kEvery : 1) { const TOut &x = res[a][i], &y = res[b][i]; h += y.type != 0; steps = std::max(steps, res[a][i].steps); auto edge = [](const TOut &q) { return q.least < 1e-4f || (q.type && (q.u < 1e-3f || q.v < 1e-3f || q.u + q.v > 0.999f)); };
                    bool bad = x.type != y.type || (!x.type && x.t != y.t && !(std::isnan(x.t) && std::isnan(y.t))) || (v.p.force == 2 && (x.cand != y.cand || x.sum != y.sum)); if (!bad && x.type && !v.p.any) { double d = fabs(x.t - y.t) / std::max(fabs(y.t), 1e-3f); bad = x.prim != y.prim || x.geo != y.geo || x.inst != y.inst || x.user != y.user || x.front != y.front || !(d < 1e-3);
                        if (!bad) { dt = std::max(dt, d); duv = std::max(duv, (double)std::max(fabsf(x.u - y.u), fabsf(x.v - y.v))); for (int k = 0; k < 24; ++k) dm = std::max(dm, (double)fabsf(x.m[k] - y.m[k]) / (1 + fabsf(y.m[k]))); for (int k = 0; k < 3; ++k) dm = std::max({dm, (double)fabsf((&x.oo.x)[k] - (&y.oo.x)[k]) / (1 + fabsf((&y.oo.x)[k])), (double)fabsf((&x.od.x)[k] - (&y.od.x)[k]) / (1 + fabsf((&y.od.x)[k]))}); } }
                    if (bad) { if (edge(x) || edge(y) || (x.type && y.type && !v.p.any && fabsf(x.t - y.t) <= 1e-4f * y.t)) ++ed; else {
                        // Every triangle was counted: where the calculation with double precision agrees with ours, the other one rounded.
                        if (a == 1 && v.p.force == 2 && !v.p.policy && x.type == y.type) { gKids = kids[1]; std::string t; uint32_t c_, m_; bool e_; exact((const char *)((Fake *)top[1])->b.contents, r[i], t, &c_, &m_, &e_); if (c_ == x.cand && m_ == x.sum) { ++ro; continue; } if (e_ && abs((int)x.cand - (int)y.cand) <= 1) { ++ed; continue; } } ++w; if (first < 0) first = i; } } }
                total += b == 2 ? (n + kEvery - 1) / kEvery : n; hits += h; wrong += w; edges += ed; rounding += ro; const char *nm[] = {"api", "own", "file"};
                if (w || ed || ro || verbose || v.p.any == 0) printf("%-18s %-28s %s:%s %s %5ld wrong %3ld at edges %ld exact %5ld hits  t %.0e uv %.0e m %.0e  steps %u  %.2f/%.2f ms\n", s.name.c_str(), v.name, nm[a], nm[b], w ? "BAD" : "ok ", w, ed, ro, h, dt, duv, dm, steps, ms[0], ms[1]);
                if (w) { const TOut &x = res[a][first], &y = res[b][first]; const TRay &q = r[first]; printf("    ray %ld (%g %g %g)+(%g %g %g) [%g %g]: type %u/%u t %g/%g prim %u/%u geo %u/%u inst %u/%u user %u/%u front %u/%u uv %g %g/%g %g cand %u/%u sum %x/%x steps %u\n", first, q.o.x, q.o.y, q.o.z, q.d.x, q.d.y, q.d.z, q.lo, q.hi, x.type, y.type, x.t, y.t, x.prim, y.prim, x.geo, y.geo, x.inst, y.inst, x.user, y.user, x.front, y.front, x.u, x.v, y.u, y.v, x.cand, y.cand, x.sum, y.sum, x.steps); if (own && v.p.force == 2) { gKids = kids[1]; std::string t; uint32_t n_, m_; bool e_; exact((const char *)((Fake *)top[1])->b.contents, q, t, &n_, &m_, &e_); printf("    %s\n", t.c_str()); } } }
        } }
    if (fs) fclose(fs);
    printf("RESULT: %ld rays compared, %ld hits, %ld wrong, %ld at edges, %ld where the exact calculation agrees with us, longest command buffer %.1f ms%s\n", total, hits, wrong, edges, rounding, longest, code == 2 ? " (ray tracing missing)" : ""); return wrong || edges * 1000 > total ? 1 : code;
} }
