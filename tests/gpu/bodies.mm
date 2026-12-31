// SPDX-License-Identifier: MIT
// bodies.mm - 300 lumpy bodies lit from behind, with shadow rays: thin bright edges on black. The processor calculates the same picture
// in double precision, without any ray hardware. Pixels may differ only where an edge passes through them.
//   ./bodies [FILE.ppm]    exit code 0 if the picture is right, FILE: the picture, the truth and the difference side by side
#import <Metal/Metal.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>
typedef uint32_t U;
static const char *kSource = R"(#include <metal_stdlib>
using namespace metal; using namespace raytracing;
struct I { float4 c[4]; };
kernel void light(instance_acceleration_structure s [[buffer(0)]], const device packed_float3 *v [[buffer(1)]], const device I *m [[buffer(2)]], device float4 *o [[buffer(3)]], constant uint2 &size [[buffer(4)]], uint2 at [[thread_position_in_grid]]) {
    const float3 sun = normalize(float3(0.3f, 0.35f, 0.9f));
    ray r; r.origin = float3(0); r.direction = normalize(float3((float(at.x) + 0.5f - size.x * 0.5f) / (size.y * 0.9f), (size.y * 0.5f - float(at.y) - 0.5f) / (size.y * 0.9f), 1.0f)); r.min_distance = 0; r.max_distance = 1000;
    intersection_query<triangle_data, instancing> q; intersection_params p; p.assume_geometry_type(geometry_type::triangle); p.force_opacity(forced_opacity::opaque);
    q.reset(r, s, 0xff, p); while (q.next()) {}
    if (q.get_committed_intersection_type() == intersection_type::none) { o[at.y * size.x + at.x] = float4(0, 0, -1, -1); return; }
    const uint i = q.get_committed_instance_id(), t = q.get_committed_primitive_id(); const float d = q.get_committed_distance();
    float3 w[3]; for (uint k = 0; k < 3; ++k) { const float3 x = v[t * 3 + k]; w[k] = m[i].c[0].xyz * x.x + m[i].c[1].xyz * x.y + m[i].c[2].xyz * x.z + m[i].c[3].xyz; }
    float3 n = normalize(cross(w[1] - w[0], w[2] - w[0])); if (dot(n, r.direction) > 0) n = -n;
    float lit = max(dot(n, sun), 0.0f);
    if (lit > 0) { r.origin += r.direction * d; r.origin += n * 0.002f; r.direction = sun; p.accept_any_intersection(true); q.reset(r, s, 0xff, p); while (q.next()) {} if (q.get_committed_intersection_type() != intersection_type::none) lit = 0; }
    o[at.y * size.x + at.x] = float4(lit, d, float(i), float(t));
})";
struct D { double x, y, z; }; static D operator+(D a, D b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; } static D operator-(D a, D b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; } static D operator*(D a, double s) { return {a.x * s, a.y * s, a.z * s}; }
static double dot(D a, D b) { return a.x * b.x + a.y * b.y + a.z * b.z; } static D cross(D a, D b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; } static D norm(D a) { return a * (1 / sqrt(dot(a, a))); }
int main(int argc, char **argv) { @autoreleasepool {
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); if (!dev || !dev.supportsRaytracing) { printf("no ray tracing\n"); return 3; }
    const U W = 480, H = 300, rows = 12, cols = 24, N = 300; NSError *e = nil; printf("%s\n", dev.name.UTF8String);
    std::vector<float> v; auto point = [&](U a, U b) { const double th = M_PI * a / rows, ph = 2 * M_PI * (b % cols) / cols, r = 1 + 0.22 * sin(3 * ph + 1) * sin(2 * th) + 0.13 * cos(5 * ph) * sin(th) * sin(th); v.push_back(r * sin(th) * cos(ph)); v.push_back(r * cos(th)); v.push_back(r * sin(th) * sin(ph)); };
    for (U a = 0; a < rows; a++) for (U b = 0; b < cols; b++) { if (a) { point(a, b); point(a + 1, b); point(a, b + 1); } if (a + 1 < rows) { point(a, b + 1); point(a + 1, b); point(a + 1, b + 1); } }
    const U T = (U)v.size() / 9; std::mt19937 g(7); auto R = [&](double lo, double hi) { return lo + (hi - lo) * (g() / 4294967296.0); };
    std::vector<MTLAccelerationStructureInstanceDescriptor> in(N); std::vector<float> m(N * 16); std::vector<D> world(N * T * 3), mid(N); std::vector<double> rad(N);
    for (U i = 0; i < N; i++) { D x = norm({R(-1, 1), R(-1, 1), R(-1, 1)}), y = norm(cross(x, norm({R(-1, 1), R(-1, 1), R(-1, 1)}))), z = cross(x, y); const double s = R(0.25, 1.1), dz = R(6, 40); D c[4] = {x * s, y * s, z * s, {R(-0.75, 0.75) * dz, R(-0.45, 0.45) * dz, dz}};
        in[i] = {}; in[i].options = MTLAccelerationStructureInstanceOptionOpaque; in[i].mask = 0xff; for (U k = 0; k < 4; k++) { const float f[3] = {(float)c[k].x, (float)c[k].y, (float)c[k].z}; for (U j = 0; j < 3; j++) { in[i].transformationMatrix.columns[k].elements[j] = f[j]; m[i * 16 + k * 4 + j] = f[j]; } c[k] = {f[0], f[1], f[2]}; }
        mid[i] = c[3]; rad[i] = 0; for (U t = 0; t < T * 3; t++) { const D w = c[0] * v[t * 3] + c[1] * v[t * 3 + 1] + c[2] * v[t * 3 + 2] + c[3]; world[i * T * 3 + t] = w; rad[i] = std::max(rad[i], dot(w - mid[i], w - mid[i]) * 1.0001); } }
    auto trace = [&](D o, D d, bool any, double &best, U &bi, U &bt) { best = 1000; bool hit = false; for (U i = 0; i < N; i++) { const D c = mid[i] - o; const double a = dot(c, d); if (dot(c, c) - a * a > rad[i] || (a < 0 && dot(c, c) > rad[i])) continue;
            for (U t = 0; t < T; t++) { const D *w = &world[(i * T + t) * 3], e1 = w[1] - w[0], e2 = w[2] - w[0], p = cross(d, e2); const double det = dot(e1, p); if (fabs(det) < 1e-14) continue; const D s = o - w[0]; const double u = dot(s, p) / det; if (u < 0 || u > 1) continue; const D q = cross(s, e1); const double x = dot(d, q) / det, l = dot(e2, q) / det; if (x < 0 || u + x > 1 || l <= 0 || l >= best) continue; best = l; bi = i; bt = t; hit = true; if (any) return true; } } return hit; };
    const D sun = norm({0.3, 0.35, 0.9}); std::vector<float> truth(W * H); std::vector<int> body(W * H, -1);
    for (U y = 0; y < H; y++) for (U x = 0; x < W; x++) { const D d = norm({(x + 0.5 - W * 0.5) / (H * 0.9), (H * 0.5 - y - 0.5) / (H * 0.9), 1}); double l; U i = 0, t = 0; if (!trace({0, 0, 0}, d, false, l, i, t)) continue; const D *w = &world[(i * T + t) * 3]; D n = norm(cross(w[1] - w[0], w[2] - w[0])); if (dot(n, d) > 0) n = n * -1; double lit = std::max(dot(n, sun), 0.0); body[y * W + x] = (int)i; double l2; U a, b; if (lit > 0 && trace(d * l + n * 0.002, sun, true, l2, a, b)) lit = 0; truth[y * W + x] = (float)lit; }
    id<MTLCommandQueue> q = [dev newCommandQueue]; id<MTLBuffer> vb = [dev newBufferWithBytes:v.data() length:v.size() * 4 options:0], mb = [dev newBufferWithBytes:m.data() length:m.size() * 4 options:0], ib = [dev newBufferWithBytes:in.data() length:N * sizeof(in[0]) options:0], o = [dev newBufferWithLength:W * H * 16 options:0]; memset(o.contents, 0xff, W * H * 16);
    auto build = [&](MTLAccelerationStructureDescriptor *d) { const MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:d]; id<MTLAccelerationStructure> s = [dev newAccelerationStructureWithSize:z.accelerationStructureSize]; id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLAccelerationStructureCommandEncoder> x = [cb accelerationStructureCommandEncoder]; [x buildAccelerationStructure:s descriptor:d scratchBuffer:[dev newBufferWithLength:std::max<NSUInteger>(z.buildScratchBufferSize, 16) options:MTLResourceStorageModePrivate] scratchBufferOffset:0]; [x endEncoding]; [cb commit]; [cb waitUntilCompleted]; if (cb.error) printf("RUN build %s\n", cb.error.localizedDescription.UTF8String); return s; };
    MTLAccelerationStructureTriangleGeometryDescriptor *tri = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; tri.vertexBuffer = vb; tri.vertexStride = 12; tri.triangleCount = T; tri.opaque = YES; MTLPrimitiveAccelerationStructureDescriptor *pd = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; pd.geometryDescriptors = @[tri]; id<MTLAccelerationStructure> prim = build(pd);
    MTLInstanceAccelerationStructureDescriptor *id_ = [MTLInstanceAccelerationStructureDescriptor descriptor]; id_.instancedAccelerationStructures = @[prim]; id_.instanceCount = N; id_.instanceDescriptorBuffer = ib; id<MTLAccelerationStructure> top = build(id_);
    id<MTLLibrary> lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; } id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"light"] error:&e]; if (!p) { printf("PIPELINE %s\n", e.localizedDescription.UTF8String); return 3; }
    const U size[2] = {W, H}; id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> x = [cb computeCommandEncoder]; [x setComputePipelineState:p]; [x setAccelerationStructure:top atBufferIndex:0]; [x setBuffer:vb offset:0 atIndex:1]; [x setBuffer:mb offset:0 atIndex:2]; [x setBuffer:o offset:0 atIndex:3]; [x setBytes:size length:8 atIndex:4]; [x useResource:prim usage:MTLResourceUsageRead]; [x dispatchThreads:MTLSizeMake(W, H, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)]; [x endEncoding]; [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s\n", cb.error.localizedDescription.UTF8String); return 3; }
    const float *r = (const float *)o.contents; U hits = 0, lit = 0, wrongBody = 0, differ = 0, specks = 0, odd = 0; double sum = 0, should = 0;
    for (U y = 0; y < H; y++) for (U c = 0; c < W; c++) { const U k = y * W + c; hits += body[k] >= 0; lit += truth[k] > 0; const float a = r[k * 4]; if (!(a >= 0 && a <= 1.0001f)) { odd++; continue; } sum += a; should += truth[k]; wrongBody += (int)r[k * 4 + 2] != body[k]; const bool d = fabs(a - truth[k]) > 0.01; differ += d; if (!d) continue; bool near = false; for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { const int yy = (int)y + j, xx = (int)c + i; if (yy >= 0 && xx >= 0 && yy < (int)H && xx < (int)W) near |= fabs(a - truth[yy * W + xx]) <= 0.01; } specks += !near; }
    const bool ok = odd == 0 && wrongBody <= W * H / 2000 && differ <= W * H / 500 && specks <= 20 && fabs(sum - should) <= should * 0.01;
    printf("%u x %u, %u triangles: %u pixels on bodies, %u lit; not a number or out of range %u, wrong body %u, other light %u, of these like none of their neighbours %u, light in all %.1f (truth %.1f)\n", W, H, N * T, hits, lit, odd, wrongBody, differ, specks, sum, should);
    if (argc > 1) if (FILE *f = fopen(argv[1], "wb")) { fprintf(f, "P6\n%u %u\n255\n", W * 3, H); for (U y = 0; y < H; y++) for (U s = 0; s < 3; s++) for (U c = 0; c < W; c++) { const float a = r[(y * W + c) * 4], t = truth[y * W + c], z = s == 0 ? a : s == 1 ? t : fabs(a - t) > 0.01 ? 1 : 0; const unsigned char b = (unsigned char)(255 * std::clamp(z, 0.0f, 1.0f)); fputc(b, f); fputc(b, f); fputc(b, f); } fclose(f); }
    printf("RESULT %s\n", ok ? "ok" : "WRONG"); return ok ? 0 : 1; } }
