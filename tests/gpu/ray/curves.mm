// curves.mm - curves of every basis, round and flat, against an exact reference on the CPU, on any Metal device
//   curves [-force] [-quick] [-only N] [-rays N] [-seed N]     exit 0 right, 1 wrong, 2 the device reports no curves (-force tries anyway)
// A ray whose answer changes when the radius changes by a thousandth is not judged. What is left may differ in 1 ray of 200 (+1) of one
// check and 1 of 2000 of all: segments with a sharp kink, which a ray meets twice within a tiny part of their length. Apple's GPU: 2 of 100 (such folds, where it does not take the nearest
// place), flat ones 5 of 100 (it cuts bent ones into straight pieces, off by up to 0.03 here), and hits before min_distance, which are counted apart.
#include "ways.h"
#import <Metal/Metal.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "curve_ref.h"
static NSString *kSource = @R"(#include <metal_stdlib>
using namespace metal; using namespace raytracing;
struct Ray { packed_float3 o; float from; packed_float3 d; float to; float time; uint mask; };
struct Got { uint type; float t, u; uint prim, geom, ids; float2 bary; uint front, data; };
#if INST && PM
typedef acceleration_structure<instancing, primitive_motion> As;
#elif INST
typedef instance_acceleration_structure As;
#elif PM
typedef acceleration_structure<primitive_motion> As;
#else
typedef primitive_acceleration_structure As;
#endif
#define YES(p, u) ((p) % 3 != 1 && (u) < 0.8f)
#if NAMED
[[intersection(curve, TAGS)]] bool f_curve(uint p [[primitive_id]], float u [[curve_parameter]], float t [[distance]], float from [[min_distance]], float to [[max_distance]], ray_data uint &n [[payload]]) { ++n; return YES(p, u) && t > from && t <= to; }
#else
[[intersection(triangle, TAGS)]] bool f_curve() { return true; }
#endif
[[intersection(triangle, TAGS)]] bool f_triangle(uint p [[primitive_id]]) { return p % 2 == 0; }
typedef intersection_function_table<TAGS> Table;
#if LATE == 2
constant uint kTypes [[function_constant(0)]];
#endif
#if INST
#define WHERE as, r.mask
#else
#define WHERE as
#endif
#if PM
#define TIME , r.time
#else
#define TIME
#endif
template <class A> static void trace(uint mode_, Ray r, A as, Table table, device Got &g) { const uint mode = mode_ & 255; const ray y(r.o, r.d, r.from, r.to); g = {}; uint n = 0;
#if QUERY
  intersection_params p; p.assume_geometry_type(TYPES); if (mode == 3) p.accept_any_intersection(true);
#if INST
  intersection_query<TAGS> q(y, as, r.mask, p);
#else
  intersection_query<TAGS> q(y, as, p);
#endif
  while (q.next()) { const auto k = q.get_candidate_intersection_type();
#if NAMED
    if (k == intersection_type::curve) { if (YES(q.get_candidate_primitive_id(), q.get_candidate_curve_parameter()) && q.get_candidate_curve_distance() > r.from) q.commit_curve_intersection(); } else
#endif
    if (k == intersection_type::triangle) { if (q.get_candidate_primitive_id() % 2 == 0) q.commit_triangle_intersection(); } }
  g.type = uint(q.get_committed_intersection_type()); if (g.type == 0 || mode == 3) return; g.t = q.get_committed_distance(); g.prim = q.get_committed_primitive_id(); g.geom = q.get_committed_geometry_id(); g.data = *(const device uint *)q.get_committed_primitive_data();
#if NAMED
  if (g.type == 3) g.u = q.get_committed_curve_parameter();
#endif
  if (g.type != 3) { g.bary = q.get_committed_triangle_barycentric_coord(); g.front = q.is_committed_triangle_front_facing(); }
#if INST
  g.ids = q.get_committed_instance_id();
#endif
#else
  intersector<TAGS> x; x.assume_geometry_type(TYPES);
  if (mode == 3) { x.accept_any_intersection(true); g.type = uint(x.intersect(y, WHERE TIME).type); return; }
  auto h = mode == 0 ? x.intersect(y, WHERE TIME) : x.intersect(y, WHERE TIME, table, n);
  g.type = uint(h.type); g.t = h.distance; if (h.type == intersection_type::none) return;
#if NAMED
  g.u = h.curve_parameter;
#endif
  g.prim = h.primitive_id; g.geom = h.geometry_id; g.bary = h.triangle_barycentric_coord; g.front = h.triangle_front_facing; g.data = *(const device uint *)h.primitive_data;
#if LV
  for (uint i = 0; i < h.instance_count; ++i) g.ids = g.ids * 16 + h.instance_id[i];
#elif INST
  g.ids = h.instance_id;
#endif
#endif
}
kernel void k_trace(device Got *g [[buffer(0)]], device const Ray *r [[buffer(1)]], constant uint &mode [[buffer(2)]], As as [[buffer(3)]], Table table [[buffer(4)]], uint i [[thread_position_in_grid]]) { trace(mode, r[i], as, table, g[i]); }
struct V { float4 p [[position]]; };
vertex V v_full(uint i [[vertex_id]]) { return {float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1)}; }
fragment float4 f_trace(V v [[stage_in]], device Got *g [[buffer(0)]], device const Ray *r [[buffer(1)]], constant uint2 &size [[buffer(2)]], As as [[buffer(3)]], Table table [[buffer(4)]]) { const uint i = uint(v.p.x) + uint(v.p.y) * size.x; if (i < size.y) trace(2, r[i], as, table, g[i]); return 1; }
)";
struct Ray { float o[3], from, d[3], to, time; uint32_t mask; };
struct Got { uint32_t type; float t, u; uint32_t prim, geom, ids; float bary[2]; uint32_t front, data; };
static_assert(sizeof(Ray) == 40 && sizeof(Got) == 40);
@protocol Curves
- (BOOL)supportsRayTracingCurves; // not in the headers
@end
typedef id<MTLAccelerationStructure> AS;
struct Curve { MTLCurveBasis basis; int n; bool flat; int caps, form, table; bool opaque; std::vector<std::vector<V>> p; std::vector<std::vector<double>> r; std::vector<uint32_t> index; }; // p, r: at every key
struct Inst { int child; double m[4][3]; uint32_t mask, options; };
struct Thing { AS as; std::vector<Curve> curves; std::vector<float> tri; std::vector<Inst> in; bool from, to; };
static id<MTLDevice> dev; static id<MTLCommandQueue> queue; static std::vector<Thing> things; static int bad = 0, checks = 0; static long allJudged = 0, allWrong = 0; static std::mt19937 rng(11);
static double rnd(double a, double b) { return a + (b - a) * (rng() / 4294967296.0); }
static bool run(const char *what, void (^f)(id<MTLCommandBuffer>)) { auto c = [queue commandBuffer]; f(c); [c commit]; [c waitUntilCompleted]; if (c.error) { printf("BAD %s: %s\n", what, c.error.localizedDescription.UTF8String); ++bad; } return !c.error; }
static id<MTLBuffer> buf(const void *p, size_t n) { return [dev newBufferWithBytes:p length:n options:0]; }
static AS build(MTLAccelerationStructureDescriptor *d, AS refit = nil) {
    auto s = [dev accelerationStructureSizesWithDescriptor:d]; AS a = refit ? refit : [dev newAccelerationStructureWithSize:s.accelerationStructureSize]; auto scratch = [dev newBufferWithLength:MAX(MAX(s.buildScratchBufferSize, s.refitScratchBufferSize), 256u) options:MTLResourceStorageModePrivate];
    if (!run("build", ^(id<MTLCommandBuffer> c) { auto e = [c accelerationStructureCommandEncoder]; for (auto &t : things) if (t.as) [e useResource:t.as usage:MTLResourceUsageRead]; if (refit) [e refitAccelerationStructure:refit descriptor:d destination:nil scratchBuffer:scratch scratchBufferOffset:0]; else [e buildAccelerationStructure:a descriptor:d scratchBuffer:scratch scratchBufferOffset:0]; [e endEncoding]; })) { puts("RESULT nothing traced: a build failed"); exit(1); }
    return a; }
static uint16_t half(double x) { const float f = x; uint16_t h; __fp16 k = f; memcpy(&h, &k, 2); return h; }
// form: how the numbers lie. 0 packed, 1 half4 with a stride, half radii, 16 bit indices, everything at an offset, 2 float4, 8 bit radii of 1/255 and strides
static id<MTLBuffer> points(const std::vector<V> &p, int form) { std::vector<uint8_t> b(form == 1 ? 256 : 0); for (auto &v : p) { uint8_t x[32] = {}; size_t n; if (form == 1) { const uint16_t h[4] = {half(v.x), half(v.y), half(v.z), half(9)}; memcpy(x, h, 8); n = 12; } else { const float f[4] = {(float)v.x, (float)v.y, (float)v.z, 9}; memcpy(x, f, 16); n = form ? 32 : 12; } b.insert(b.end(), x, x + n); } return buf(b.data(), b.size()); }
static id<MTLBuffer> radii(const std::vector<double> &r, int form) { std::vector<uint8_t> b(form == 1 ? 256 : 0); for (double v : r) { uint8_t x[8] = {}; size_t n = 4; if (form == 1) { const uint16_t h = half(v); memcpy(x, &h, 2); n = 6; } else if (form == 2) { x[0] = (uint8_t)lrint(v * 255); n = 3; } else { const float f = v; memcpy(x, &f, 4); } b.insert(b.end(), x, x + n); } return buf(b.data(), b.size()); }
static MTLAccelerationStructureDescriptor *describe(const Thing &t) {
    if (!t.in.empty()) { std::vector<MTLAccelerationStructureInstanceDescriptor> v; for (auto &i : t.in) { MTLAccelerationStructureInstanceDescriptor x{}; for (int q = 0; q < 12; ++q) x.transformationMatrix.columns[q / 3].elements[q % 3] = i.m[q / 3][q % 3]; x.mask = i.mask; x.options = (MTLAccelerationStructureInstanceOptions)i.options; x.accelerationStructureIndex = i.child; v.push_back(x); }
        auto d = [MTLInstanceAccelerationStructureDescriptor descriptor]; NSMutableArray *all = [NSMutableArray array]; for (auto &x : things) [all addObject:x.as]; d.instancedAccelerationStructures = all; d.instanceCount = v.size(); d.instanceDescriptorBuffer = buf(v.data(), v.size() * sizeof(v[0])); return d; }
    auto d = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; NSMutableArray *all = [NSMutableArray array]; size_t K = 1; const auto data = [&](MTLAccelerationStructureGeometryDescriptor *g, size_t n) { std::vector<uint32_t> w; for (size_t i = 0; i < n; ++i) w.push_back(1000 * (all.count + 1) + i); g.primitiveDataBuffer = buf(w.data(), w.size() * 4); g.primitiveDataElementSize = 4; g.primitiveDataStride = 4; [all addObject:g]; };
    if (!t.tri.empty()) { auto g = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; g.vertexBuffer = buf(t.tri.data(), t.tri.size() * 4); g.vertexStride = 12; g.triangleCount = t.tri.size() / 9; g.opaque = NO; g.intersectionFunctionTableOffset = 3; data(g, g.triangleCount); }
    for (auto &c : t.curves) { K = c.p.size(); id g = K > 1 ? (id)[MTLAccelerationStructureMotionCurveGeometryDescriptor descriptor] : (id)[MTLAccelerationStructureCurveGeometryDescriptor descriptor]; MTLAccelerationStructureCurveGeometryDescriptor *x = g; MTLAccelerationStructureMotionCurveGeometryDescriptor *m = g; const int at = c.form == 1 ? 256 : 0;
        if (K > 1) { NSMutableArray *a = [NSMutableArray array], *b = [NSMutableArray array]; for (size_t k = 0; k < K; ++k) { auto f = [MTLMotionKeyframeData data], h = [MTLMotionKeyframeData data]; f.buffer = points(c.p[k], c.form); f.offset = at; h.buffer = radii(c.r[k], c.form); h.offset = at; [a addObject:f]; [b addObject:h]; } m.controlPointBuffers = a; m.radiusBuffers = b; } else { x.controlPointBuffer = points(c.p[0], c.form); x.controlPointBufferOffset = at; x.radiusBuffer = radii(c.r[0], c.form); x.radiusBufferOffset = at; }
        x.controlPointCount = c.p[0].size(); x.controlPointFormat = c.form == 1 ? MTLAttributeFormatHalf4 : c.form ? MTLAttributeFormatFloat4 : MTLAttributeFormatFloat3; x.controlPointStride = c.form == 1 ? 12 : c.form ? 32 : 0; x.radiusFormat = c.form == 1 ? MTLAttributeFormatHalf : c.form ? MTLAttributeFormatUCharNormalized : MTLAttributeFormatFloat; x.radiusStride = c.form == 1 ? 6 : c.form ? 3 : 0;
        if (c.form == 1) { std::vector<uint16_t> i(128); for (auto k : c.index) i.push_back(k); x.indexBuffer = buf(i.data(), i.size() * 2); x.indexBufferOffset = 256; x.indexType = MTLIndexTypeUInt16; } else { x.indexBuffer = buf(c.index.data(), c.index.size() * 4); x.indexType = MTLIndexTypeUInt32; }
        x.segmentCount = c.index.size(); x.segmentControlPointCount = c.n; x.curveType = c.flat ? MTLCurveTypeFlat : MTLCurveTypeRound; x.curveBasis = c.basis; x.curveEndCaps = (MTLCurveEndCaps)c.caps; x.opaque = c.opaque; x.intersectionFunctionTableOffset = c.table; data(x, c.index.size()); }
    if (K > 1) { d.motionKeyframeCount = K; d.motionStartTime = 0; d.motionEndTime = 1; d.motionStartBorderMode = t.from ? MTLMotionBorderModeVanish : MTLMotionBorderModeClamp; d.motionEndBorderMode = t.to ? MTLMotionBorderModeVanish : MTLMotionBorderModeClamp; }
    d.usage = MTLAccelerationStructureUsageRefit; d.geometryDescriptors = all; return d; }
struct Kind { const char *name; MTLCurveBasis b; int n; }; static const Kind kKinds[] = {{"linear", MTLCurveBasisLinear, 2}, {"bezier 3", MTLCurveBasisBezier, 3}, {"bezier 4", MTLCurveBasisBezier, 4}, {"b-spline 3", MTLCurveBasisBSpline, 3}, {"b-spline 4", MTLCurveBasisBSpline, 4}, {"catmull-rom", MTLCurveBasisCatmullRom, 4}};
// Two connected runs of segments and a lonely one, out of order.
static Curve curve(const Kind &k, bool flat, int caps, int form, int K = 1) { Curve c{}; c.basis = k.b; c.n = k.n; c.flat = flat; c.caps = caps; c.form = form; c.opaque = true; const int step = k.b == MTLCurveBasisBezier ? k.n - 1 : 1; int at = 0; std::vector<uint32_t> run[3]; for (int r = 0; r < 3; ++r) { const int m = r == 0 ? 3 : r == 1 ? 2 : 1; for (int s = 0; s < m; ++s) run[r].push_back(at + s * step); at += (m - 1) * step + k.n; } for (int r : {1, 0, 2}) c.index.insert(c.index.end(), run[r].begin(), run[r].end());
    c.p.resize(K); c.r.resize(K); int next = 0; V p{}, dir{}; for (int i = 0; i < at; ++i) { for (auto &r : run) if ((int)r[0] == i) { p = {rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}; dir = {rnd(-.4, .4), rnd(-.4, .4), rnd(-.4, .4)}; } dir = dir * .7 + V{rnd(-.25, .25), rnd(-.25, .25), rnd(-.25, .25)}; const double l = sqrt(dot(dir, dir)); if (l < .15) dir = dir * (.15 / (l + 1e-9)); p = p + dir * (step > 1 ? .7 : 1.); double r0 = rnd(.04, .14); (void)next;
        for (int q = 0; q < K; ++q) { V v = p + (q ? V{rnd(-.15, .15), rnd(-.15, .15), rnd(-.15, .15)} : V{}); double r = r0 * (q ? rnd(.7, 1.3) : 1); if (form == 1) { v = {(float)(__fp16)v.x, (float)(__fp16)v.y, (float)(__fp16)v.z}; r = (float)(__fp16)r; } else { v = {(float)v.x, (float)v.y, (float)v.z}; r = form == 2 ? (float)(lrint(r * 255) / 255.f) : (float)r; } c.p[q].push_back(v); c.r[q].push_back(r); } } return c; }
static int add(Thing t) { t.as = build(describe(t)); things.push_back(t); return (int)things.size() - 1; }
static Inst place(int child, uint32_t mask = 0xff, uint32_t options = 0) { Inst i{}; i.child = child; i.mask = mask; i.options = options; for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) i.m[c][r] = (float)((c == r) * rnd(.7, 1.3) + rnd(-.4, .4)); for (int r = 0; r < 3; ++r) i.m[3][r] = (float)rnd(-1, 1); return i; }
// The reference. mode: 0 everything counts, otherwise what the functions let through.
struct Answer { bool hit = false, tie = false; int type = 0; double t = INFINITY, u = 0, v = 0; int prim = 0, geom = 0; uint32_t ids = 0; bool front = false; double edge = 1; };
struct Ask { double grow, shift; int mode; bool query, moving, curves; double from, to, time; uint32_t mask; };
static void see(const Thing &t, V o, V d, const Ask &a, uint32_t ids, uint32_t options, Answer &b) {
    const auto offer = [&](double at, Answer x) { if (at >= a.to - a.shift) return; if (fabs(at - b.t) < 2e-3) b.tie = true; if (at < b.t) { x.tie = fabs(at - b.t) < 2e-3; x.hit = true; x.t = at; x.ids = ids; b = x; } };
    for (size_t k = 0; k < t.in.size(); ++k) { const Inst &i = t.in[k]; if (!(i.mask & a.mask)) continue; const auto &m = i.m; double r[3][3], det = 0; for (int c = 0; c < 3; ++c) for (int q = 0; q < 3; ++q) r[c][q] = m[(c + 1) % 3][(q + 1) % 3] * m[(c + 2) % 3][(q + 2) % 3] - m[(c + 1) % 3][(q + 2) % 3] * m[(c + 2) % 3][(q + 1) % 3]; for (int q = 0; q < 3; ++q) det += m[0][q] * r[0][q];
        const V x = o - V{m[3][0], m[3][1], m[3][2]}; const auto to = [&](V v) { return V{(r[0][0] * v.x + r[0][1] * v.y + r[0][2] * v.z) / det, (r[1][0] * v.x + r[1][1] * v.y + r[1][2] * v.z) / det, (r[2][0] * v.x + r[2][1] * v.y + r[2][2] * v.z) / det}; }; see(things[i.child], to(x), to(d), a, ids * 16 + (uint32_t)k, i.options, b); }
    const bool forced = options & MTLAccelerationStructureInstanceOptionOpaque;
    for (size_t p = 0; p < t.tri.size() / 9; ++p) { if (a.mode && !forced && p % 2) continue; const float *f = t.tri.data() + p * 9; const V A{f[0], f[1], f[2]}, e = V{f[3], f[4], f[5]} - A, g = V{f[6], f[7], f[8]} - A, s = o - A; const auto cross = [](V x, V y) { return V{x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x}; }; const V h = cross(d, g), q = cross(s, e); const double det = dot(e, h), u = dot(s, h) / det, v = dot(d, q) / det, at = dot(g, q) / det, z = -a.grow; if (u < z || v < z || u + v > 1 - z || !(at > a.from + a.shift)) continue; Answer x; x.type = 1; x.u = u; x.v = v; x.prim = (int)p; x.front = det < 0; offer(at, x); }
    if (!a.curves) return; for (size_t g = 0; g < t.curves.size(); ++g) { const Curve &c = t.curves[g]; const size_t K = c.p.size(); size_t k = 0; double f = 0; if (K > 1 && a.moving) { if ((t.from && a.time < 0) || (t.to && a.time > 1)) continue; const double z = std::min(std::max(a.time, 0.), 1.) * (K - 1); k = std::min((size_t)z, K - 2); f = z - k; }
        const int step = c.basis == MTLCurveBasisBezier ? c.n - 1 : 1; const auto at = [&](uint32_t j) { return c.p[k][j] * (1 - f) + (f ? c.p[k + 1][j] * f : V{}); };
        for (size_t s = 0; s < c.index.size(); ++s) { V p[4]; double r[4], big = 0; V mid{}; for (int j = 0; j < c.n; ++j) { p[j] = at(c.index[s] + j); r[j] = (c.r[k][c.index[s] + j] * (1 - f) + (f ? c.r[k + 1][c.index[s] + j] * f : 0)) * (1 + a.grow); big = std::max(big, r[j]); mid = mid + p[j] * (1. / c.n); }
            double far = 0; for (int j = 0; j < c.n; ++j) { const V x = p[j] - mid; far = std::max(far, sqrt(dot(x, x))); } far = far * 1.5 + big * 1.6; { const V x = mid - o; const double q = dot(x, d) / dot(d, d); const V y = x - d * q; if (dot(y, y) > far * far) continue; }
            Seg z; z.c = cubic(c.basis, c.n, p, r); z.straight = c.n == 2; z.first = s == 0 || c.index[s] != c.index[s - 1] + step; z.last = s + 1 == c.index.size() || c.index[s + 1] != c.index[s] + step; z.next = {}; if (z.straight && !z.last) z.next = at(c.index[s] + 2) - p[1]; if (z.straight && !z.first) z.before = p[0] - at(c.index[s] - 1); Best m; segment(z, (int)s, o, d, a.from + a.shift, c.caps, c.flat, m); if (!m.hit) continue;
            if (a.mode && !c.opaque && !forced) { if (a.query || c.table == 0) { if (s % 3 == 1 || m.u >= .8 + a.grow) continue; } else if (c.table == 2) continue; } Answer x; x.type = 3; x.u = m.u; x.prim = (int)s; x.geom = (int)g; offer(m.t, x); } } }
int main(int argc, char **argv) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); bool force = false, quick = false; int only = -1; uint32_t N = 0; for (int i = 1; i < argc; ++i) { force = force || !strcmp(argv[i], "-force"); quick = quick || !strcmp(argv[i], "-quick"); if (i + 1 < argc) { if (!strcmp(argv[i], "-only")) only = atoi(argv[++i]); else if (!strcmp(argv[i], "-rays")) N = atoi(argv[++i]); else if (!strcmp(argv[i], "-seed")) rng.seed(atoi(argv[++i])); } }
    if (!N) N = quick ? 256 : 4000;
    dev = MTLCreateSystemDefaultDevice(); queue = [dev newCommandQueue]; const bool curves = [(id)dev respondsToSelector:@selector(nmRayWays)] ? dev.supportsRaytracing : [(id)dev respondsToSelector:@selector(supportsRayTracingCurves)] ? [(id<Curves>)dev supportsRayTracingCurves] : dev.supportsRaytracing; printf("%s, ray tracing %s, curves %s\n", dev.name.UTF8String, dev.supportsRaytracing ? "yes" : "no", curves ? "yes" : "no"); if (!(dev.supportsRaytracing && curves) && !force) { puts("LACKS: ray tracing with curves (-force tries anyway)"); return 2; }
    const bool ours = !strstr(dev.name.UTF8String, "Apple");
    // the structures
    std::vector<int> round, flat, forms, move, loose; const char *caps[] = {"no caps", "disks", "spheres"}; std::vector<std::string> what; const auto one = [&](Curve c, const std::string &n) { Thing t{}; t.curves = {c}; const int i = add(t); what.resize(i + 1); what[i] = n; return i; };
    for (auto &k : kKinds) for (int c = 0; c < 3; ++c) { round.push_back(one(curve(k, false, c, 0), std::string("round ") + k.name + ", " + caps[c])); flat.push_back(one(curve(k, true, c, 0), std::string("flat ") + k.name + ", " + caps[c])); }
    for (int f = 1; f < 3; ++f) for (int k : {0, 1, 4}) forms.push_back(one(curve(kKinds[k], false, 2, f), std::string("form ") + char('0' + f) + ", " + kKinds[k].name));
    for (int K : {2, 4}) for (int k : {0, 2, 5}) { Thing t{}; t.curves = {curve(kKinds[k], K == 4, 2, K == 2 ? 0 : 1, K)}; /* Apple mixes several moving ones up */ if (ours) t.curves.push_back(curve(kKinds[k ? 4 : 0], false, 1, 0, K)); t.from = K == 2; t.to = k == 2; move.push_back(add(t)); what.resize(things.size()); what.back() = std::string("moving ") + kKinds[k].name + ", " + std::to_string(K) + " keys"; }
    { Thing t{}; int n = 0; for (int k : {4, 0, 2, 5}) { Curve c = curve(kKinds[k], k == 2, n % 3, 0); c.opaque = n == 3; c.table = n < 3 ? n : 0; ++n; t.curves.push_back(c); } loose.push_back(add(t)); what.resize(things.size()); what.back() = "four geometries, three not opaque"; }
    { Thing &t = things[round[13]]; for (auto &v : t.curves[0].p[0]) v = {(float)(v.x * .9 + .1), (float)v.y, (float)(v.z * 1.1)}; t.as = build(describe(t), t.as); what[round[13]] += ", refit"; }
    for (int i : {round[7], round[14], move[1]}) { AS from = things[i].as, to; auto n = [dev newBufferWithLength:4 options:0]; run("size", ^(id<MTLCommandBuffer> c) { auto e = [c accelerationStructureCommandEncoder]; [e writeCompactedAccelerationStructureSize:from toBuffer:n offset:0]; [e endEncoding]; }); to = [dev newAccelerationStructureWithSize:*(uint32_t *)n.contents]; run("compact", ^(id<MTLCommandBuffer> c) { auto e = [c accelerationStructureCommandEncoder]; [e copyAndCompactAccelerationStructure:from toAccelerationStructure:to]; [e endEncoding]; }); things[i].as = to; what[i] += ", compacted"; }
    Thing tr{}; for (int i = 0; i < 8; ++i) { const V p{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}; for (int k = 0; k < 9; ++k) tr.tri.push_back((float)((k % 3 == 0 ? p.x : k % 3 == 1 ? p.y : p.z) + rnd(-.5, .5))); } const int tris = add(tr);
    Thing a{}; for (int c : {round[1], round[8], flat[9], loose[0], tris, round[17], move[0]}) a.in.push_back(place(c, c == round[8] ? 0x0f : 0xff, c == round[17] ? MTLAccelerationStructureInstanceOptionNonOpaque : c == loose[0] ? MTLAccelerationStructureInstanceOptionOpaque : 0)); a.in.push_back(place(loose[0])); a.in.push_back(place(move[4])); a.in[5].options = 0; const int world = add(a);
    Thing b{}; b.in = {place(world), place(round[4]), place(tris), place(move[3])}; const int deep = add(b); what.resize(things.size()); what[world] = "instances"; what[deep] = "instances of instances"; what[tris] = "triangles";
    // mode 0: no table, 2: functions, 3: any hit
    struct Way { const char *name; bool inst, pm; int levels, mode; bool query, render; const char *types; std::vector<int> on; bool named = true; int late = 0; }; // late: the types of geometry are known 1: at run time only, 2: from a function constant. A query that promises "no curves" at run time only still meets them, like Apple's GPU; Metal leaves that open
    const char *C = "geometry_type::curve", *CT = "geometry_type::curve | geometry_type::triangle", *T = "geometry_type::triangle"; const std::vector<int> first(round.begin(), round.begin() + 10), rest(round.begin() + 10, round.end()), ff(flat.begin(), flat.begin() + 10), fr(flat.begin() + 10, flat.end());
    const Way ways[] = {{"round", false, false, 0, 0, false, false, C, first}, {"round", false, false, 0, 0, false, false, C, rest}, {"flat", false, false, 0, 0, false, false, C, ff}, {"flat", false, false, 0, 0, false, false, C, fr}, {"formats", false, false, 0, 0, false, false, C, forms}, {"primitive_motion", false, true, 0, 0, false, false, C, move}, {"no tag for motion", false, false, 0, 0, false, false, C, move},
        {"functions", false, false, 0, 2, false, false, C, {loose[0], round[5]}}, {"query", false, false, 0, 1, true, false, C, {loose[0], round[5], tris}}, {"any hit", false, false, 0, 3, false, false, C, {round[2], round[17], flat[10]}}, {"instances", true, false, 0, 0, false, false, CT, {world}}, {"instances, functions, motion", true, true, 0, 2, false, false, CT, {world}}, {"instances, query", true, false, 0, 1, true, false, CT, {world}},
        {"max_levels, motion", true, true, 3, 0, false, false, CT, {deep}}, {"max_levels, functions", true, false, 3, 2, false, false, CT, {deep, world}}, {"instances, curves by the tag alone", true, false, 0, 0, false, false, T, {world}}, {"fragment", true, false, 0, 2, false, true, CT, {world}}, {"instances, curves not named", true, false, 0, 0, false, false, T, {world}, false},
        {"types at run time, with curves", true, false, 0, 0, false, false, CT, {world}, false, 1}, {"types at run time, without", true, false, 0, 0, false, false, T, {world}, false, 1}, {"types by function constant, with curves", true, false, 0, 0, false, false, CT, {world}, false, 2}, {"types by function constant, without", true, false, 0, 0, false, false, T, {world}, false, 2},
        {"query, types at run time, with curves", false, false, 0, 1, true, false, CT, {round[5], tris}, false, 1}, {"query, types at run time, without", false, false, 0, 1, true, false, T, {tris}, false, 1}, {"query, types by function constant, with curves", false, false, 0, 1, true, false, CT, {round[5], tris}, false, 2}, {"query, types by function constant, without", false, false, 0, 1, true, false, T, {round[5], tris}, false, 2}};
    const uint32_t W = N <= 256 ? 16 : 160; auto td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:W height:(N + W - 1) / W mipmapped:NO]; td.usage = MTLTextureUsageRenderTarget; td.storageMode = MTLStorageModePrivate; id<MTLTexture> picture = [dev newTextureWithDescriptor:td];
    int number = 0; for (const Way &way : ways) { const int me = number++; if (only >= 0 && only != me) continue; const uint32_t types = way.types == T ? 1 : way.types == C ? 4 : 5; const bool sees = way.named || (way.late && types != 1); if (!sees && !ours) { puts("    not judged here: Metal leaves open what a program meets that does not name curves (Apple's GPU: curves)"); continue; } std::string tags = way.named ? "curve_data, triangle_data" : "triangle_data"; if (way.inst) tags += ", instancing"; if (way.pm) tags += ", primitive_motion"; if (way.levels) tags += ", max_levels<" + std::to_string(way.levels) + ">";
        NSString *source = [NSString stringWithFormat:@"#define TAGS %s\n#define INST %d\n#define PM %d\n#define LV %d\n#define QUERY %d\n#define TYPES %s\n#define NAMED %d\n#define LATE %d\n%@", tags.c_str(), way.inst, way.pm, way.levels, way.query, way.late == 1 ? "geometry_type(mode_ >> 8)" : way.late ? "geometry_type(kTypes)" : way.types, way.named, way.late, kSource];
        NSError *e = nil; id<MTLLibrary> lib = [dev newLibraryWithSource:source options:nil error:&e]; if (!lib) { printf("BAD library, %s: %s\n", way.name, e.localizedDescription.UTF8String); ++bad; continue; } NSArray *fs = @[[lib newFunctionWithName:@"f_curve"], [lib newFunctionWithName:@"f_triangle"]]; auto linked = [MTLLinkedFunctions linkedFunctions]; linked.functions = fs;
        id<MTLComputePipelineState> k = nil; id<MTLRenderPipelineState> rp = nil; if (way.render) { auto d = [MTLRenderPipelineDescriptor new]; d.vertexFunction = [lib newFunctionWithName:@"v_full"]; d.fragmentFunction = [lib newFunctionWithName:@"f_trace"]; d.fragmentLinkedFunctions = linked; d.colorAttachments[0].pixelFormat = td.pixelFormat; rp = [dev newRenderPipelineStateWithDescriptor:d error:&e]; }
        else { auto d = [MTLComputePipelineDescriptor new]; auto known = [MTLFunctionConstantValues new]; [known setConstantValue:&types type:MTLDataTypeUInt atIndex:0]; d.computeFunction = way.late == 2 ? [lib newFunctionWithName:@"k_trace" constantValues:known error:&e] : [lib newFunctionWithName:@"k_trace"]; d.linkedFunctions = linked; k = [dev newComputePipelineStateWithDescriptor:d options:0 reflection:nil error:&e]; } if (!k && !rp) { printf("BAD pipeline, %s: %s\n", way.name, e.localizedDescription.UTF8String); ++bad; continue; }
        auto fd = [MTLIntersectionFunctionTableDescriptor new]; fd.functionCount = 4; id<MTLIntersectionFunctionTable> table = rp ? [rp newIntersectionFunctionTableWithDescriptor:fd stage:MTLRenderStageFragment] : [k newIntersectionFunctionTableWithDescriptor:fd]; MTLIntersectionFunctionSignature sig = MTLIntersectionFunctionSignatureTriangleData; if (way.named) sig |= MTLIntersectionFunctionSignatureCurveData; if (way.inst) sig |= MTLIntersectionFunctionSignatureInstancing; if (way.pm) sig |= MTLIntersectionFunctionSignaturePrimitiveMotion; if (way.levels) sig |= MTLIntersectionFunctionSignatureMaxLevels;
        const auto handle = [&](int i) { return rp ? [rp functionHandleWithFunction:fs[i] stage:MTLRenderStageFragment] : [k functionHandleWithFunction:fs[i]]; }; [table setFunction:handle(0) atIndex:0]; if (way.named) [table setOpaqueCurveIntersectionFunctionWithSignature:sig atIndex:1]; [table setOpaqueTriangleIntersectionFunctionWithSignature:sig atIndex:2]; [table setFunction:handle(1) atIndex:3];
        for (int on : way.on) { std::vector<Ray> ray(N); std::vector<const Thing *> leaf; for (auto &r : ray) { // towards some point of a curve or triangle, from outside or from within
                const Thing *t = &things[on]; V p{}; std::vector<const Inst *> path; while (!t->in.empty()) { path.push_back(&t->in[rng() % t->in.size()]); t = &things[path.back()->child]; } if (t->curves.empty()) { const float *f = t->tri.data() + 9 * (rng() % (t->tri.size() / 9)); p = {(f[0] + f[3] + f[6]) / 3, (f[1] + f[4] + f[7]) / 3, (f[2] + f[5] + f[8]) / 3}; } else { const Curve &c = t->curves[rng() % t->curves.size()]; const uint32_t s = c.index[rng() % c.index.size()]; V q[4]; double z[4] = {}; for (int j = 0; j < c.n; ++j) q[j] = c.p[0][s + j]; p = cubic(c.basis, c.n, q, z).at(rnd(-.1, 1.1)); }
                p = p + V{rnd(-.1, .1), rnd(-.1, .1), rnd(-.1, .1)}; for (size_t q = path.size(); q--;) { const auto &m = path[q]->m; p = {m[0][0] * p.x + m[1][0] * p.y + m[2][0] * p.z + m[3][0], m[0][1] * p.x + m[1][1] * p.y + m[2][1] * p.z + m[3][1], m[0][2] * p.x + m[1][2] * p.y + m[2][2] * p.z + m[3][2]}; }
                V d{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}; const double back = rng() % 8 == 0 ? rnd(0, .1) : rnd(2, 5); const double l = sqrt(dot(d, d)) + 1e-9; d = d * (rnd(.5, 2) / l); const V o = p - d * (back / sqrt(dot(d, d))); r = {{(float)o.x, (float)o.y, (float)o.z}, rng() % 8 == 0 ? (float)rnd(0, 4) : 0.f, {(float)d.x, (float)d.y, (float)d.z}, rng() % 8 == 0 ? (float)rnd(4, 6) : INFINITY, (float)rnd(-.2, 1.2), rng() % 4 == 0 ? 0xf0u : 0xffu}; }
            auto in = buf(ray.data(), N * sizeof(Ray)), out = [dev newBufferWithLength:N * sizeof(Got) options:0]; const uint32_t mode = way.mode | (way.late == 1 ? types << 8 : 0); const struct { uint32_t w, n; } size = {W, N}; memset(out.contents, 0xee, N * sizeof(Got));
            const bool ok = run(way.name, ^(id<MTLCommandBuffer> c) { if (rp) { auto p = [MTLRenderPassDescriptor renderPassDescriptor]; p.colorAttachments[0].texture = picture; p.colorAttachments[0].loadAction = MTLLoadActionClear; auto e = [c renderCommandEncoderWithDescriptor:p]; [e setRenderPipelineState:rp]; [e setFragmentBuffer:out offset:0 atIndex:0]; [e setFragmentBuffer:in offset:0 atIndex:1]; [e setFragmentBytes:&size length:8 atIndex:2]; [e setFragmentAccelerationStructure:things[on].as atBufferIndex:3]; [e setFragmentIntersectionFunctionTable:table atBufferIndex:4]; [e useResource:table usage:MTLResourceUsageRead stages:MTLRenderStageFragment]; for (auto &t : things) [e useResource:t.as usage:MTLResourceUsageRead stages:MTLRenderStageFragment]; [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; [e endEncoding]; }
                else { auto e = [c computeCommandEncoder]; [e setComputePipelineState:k]; [e setBuffer:out offset:0 atIndex:0]; [e setBuffer:in offset:0 atIndex:1]; [e setBytes:&mode length:4 atIndex:2]; [e setAccelerationStructure:things[on].as atBufferIndex:3]; [e setIntersectionFunctionTable:table atBufferIndex:4]; [e useResource:table usage:MTLResourceUsageRead]; for (auto &t : things) [e useResource:t.as usage:MTLResourceUsageRead]; [e dispatchThreads:MTLSizeMake(N, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)]; [e endEncoding]; } });
            ++checks; if (!ok) continue; const Got *g = (const Got *)out.contents; int hits = 0, unsure = 0, wrong = 0, ties = 0, early = 0; double worst = 0, worstU = 0; std::vector<double> off; std::string say; bool anyFlat = false; for (auto &t : things) if (&t == &things[on] || way.inst) for (auto &c : t.curves) anyFlat = anyFlat || c.flat;
            for (uint32_t i = 0; i < N; ++i) { const Ray &r = ray[i]; const V o{r.o[0], r.o[1], r.o[2]}, d{r.d[0], r.d[1], r.d[2]}; Answer w[3]; for (int s = 0; s < 3; ++s) { const double z = s == 0 ? 0 : s == 1 ? 1 : -1; const Ask q{z * 1e-3, z * 1e-3, way.mode == 3 ? 0 : way.mode, way.query, way.pm, sees, r.from, r.to, r.time, r.mask}; see(things[on], o, d, q, 0, 0, w[s]); }
                bool sure = w[0].hit == w[1].hit && w[0].hit == w[2].hit; if (sure && w[0].hit && way.mode != 3) for (int s = 1; s < 3; ++s) sure = sure && fabs(w[s].t - w[0].t) < .02 && w[s].type == w[0].type && (w[0].tie || (w[s].prim == w[0].prim && w[s].ids == w[0].ids && fabs(w[s].u - w[0].u) < .02)); if (!sure) { ++unsure; continue; } hits += w[0].hit; const Got &x = g[i]; const Answer &a = w[0]; const char *why = nullptr;
                const double tol = !ours && anyFlat ? 3e-2 : 1e-4;
                if ((x.type != 0) != a.hit) why = a.hit ? "missed" : "nothing is there"; else if (a.hit && way.mode != 3) { const double dt = fabs(x.t - a.t); if (!(dt < tol)) why = "distance"; else if (a.tie) ++ties; else if ((int)x.type != a.type || (int)x.prim != a.prim || (int)x.geom != a.geom || x.ids != a.ids) why = "another one"; else if (x.data != 1000 * (a.geom + 1) + a.prim) why = "data"; else if (a.type == 3 ? (x.bary[0] || x.bary[1] || x.front) : (x.u != 0 || fabs(x.bary[0] - a.u) > 1e-4 || fabs(x.bary[1] - a.v) > 1e-4)) why = "values"; else { const double du = a.type == 3 && way.named ? fabs(x.u - a.u) : 0; if (!(du < (!ours && anyFlat ? .1 : 2e-3))) why = "parameter"; else worstU = std::max(worstU, du); } if (!why) { worst = std::max(worst, dt); off.push_back(dt); } }
                if (why && !ours && x.type == 3 && x.t <= r.from) { ++early; continue; } if (why) { ++wrong; if (wrong <= 3) { char b[400]; snprintf(b, sizeof b, "    ray %u: %s; got type %u t %.6g u %.5g prim %u geom %u ids %x data %u, exact type %d t %.6g u %.5g prim %d geom %d ids %x\n", i, why, x.type, x.t, x.u, x.prim, x.geom, x.ids, x.data, a.type, a.t, a.u, a.prim, a.geom, a.ids); say += b; } } }
            const int judged = N - unsure, allowed = ours ? judged / 200 + 1 : anyFlat ? judged / 20 + 2 : judged / 50 + 2; allJudged += judged; allWrong += wrong; const bool fine = wrong <= allowed && judged > (int)N / 2; if (!fine) ++bad; std::sort(off.begin(), off.end());
            printf("%s %d %s, %s: %u rays, %d hits, %d not judged, %d differ, %d ties; off by %.1e, 99%% %.1e, u %.1e\n", fine ? "ok " : "BAD", me, way.name, what[on].c_str(), N, hits, unsure, wrong, ties, worst, off.empty() ? 0. : off[off.size() * 99 / 100], worstU); if (early) printf("    %d more were hits before min_distance, which Metal rules out (Apple's GPU has them at the ends of straight round segments)\n", early); if (wrong) fputs(say.c_str(), stdout); } }
    if (ours && only < 0 && allWrong > allJudged / 2000 + 1) { ++bad; puts("BAD too many differ altogether"); } printf("%ld of %ld rays differ\nRESULT %d checks, %d wrong\n", allWrong, allJudged, checks, bad); return bad ? 1 : 0; } }
