// SPDX-License-Identifier: MIT
// rays2.mm - intersection results read in place (intersect with a function that gets the result) and intersection function buffers. No window.
//   ./rays2 [-v] [direct|buffers]     RESULT line at the end, exit code 0 if nothing is wrong.
//   direct: every ray once with the ordinary result and once in place, the answers must be equal (to 2e-5; the M3 differs in the last bits of matrices).  buffers: functions out of a buffer with all strides, bases and multipliers, against answers calculated here.
#import <Metal/Metal.h>
#include <map>
#include <math.h>
#include <string>
#include <string.h>
#include <unistd.h>
#include <vector>
typedef uint32_t U;
static const char *kSource = R"(#include <metal_stdlib>
#include <metal_raytracing>
using namespace metal; using namespace raytracing;
struct Ray { packed_float3 o; float a; packed_float3 d; float b; };
struct Out { float v[16]; };
#define ARGS const device Ray *r [[buffer(1)]], device Out *o [[buffer(2)]], uint i [[thread_position_in_grid]]
#define RAY ray q(r[i].o, r[i].d, r[i].a, r[i].b); device Out &x = o[i * 2], &y = o[i * 2 + 1]; for (uint n = 0; n < 16; n++) x.v[n] = y.v[n] = 0
#define SAME bool(all(h.get_ray_origin() == q.origin) && all(h.get_ray_direction() == q.direction) && h.get_ray_min_distance() == q.min_distance)
#define NONE intersection_type::none
// the answers once as a result (x) and once in place (y)
kernel void plain(instance_acceleration_structure as [[buffer(0)]], ARGS) { RAY; intersector<instancing, triangle_data, world_space_data> k; k.force_opacity(forced_opacity::opaque);
  auto a = k.intersect(q, as, 7u); x.v[0] = float(a.type); if (a.type != NONE) { x.v[1] = a.distance; x.v[2] = a.primitive_id; x.v[3] = a.geometry_id; x.v[4] = a.instance_id; x.v[5] = a.user_instance_id; x.v[6] = a.triangle_barycentric_coord.x; x.v[7] = a.triangle_barycentric_coord.y; x.v[8] = a.triangle_front_facing;
    float3 s = a.object_to_world_transform * float4(1, 2, 3, 1), t = a.world_to_object_transform * float4(1, 2, 3, 1); x.v[9] = s.x; x.v[10] = s.y; x.v[11] = s.z; x.v[12] = t.x; x.v[13] = t.y; x.v[14] = t.z; } x.v[15] = 1;
  k.intersect(q, as, 7u, [&](intersection_result_ref<instancing, triangle_data, world_space_data> h) { y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { y.v[1] = h.get_distance(); y.v[2] = h.get_primitive_id(); y.v[3] = h.get_geometry_id(); y.v[4] = h.get_instance_id(); y.v[5] = h.get_user_instance_id(); float2 b = h.get_triangle_barycentric_coord(); y.v[6] = b.x; y.v[7] = b.y; y.v[8] = h.is_triangle_front_facing();
    float3 s = h.get_object_to_world_transform() * float4(1, 2, 3, 1), t = h.get_world_to_object_transform() * float4(1, 2, 3, 1); y.v[9] = s.x; y.v[10] = s.y; y.v[11] = s.z; y.v[12] = t.x; y.v[13] = t.y; y.v[14] = t.z; } y.v[15] = SAME; }); }
kernel void prim(primitive_acceleration_structure as [[buffer(0)]], ARGS) { RAY; intersector<triangle_data> k; k.force_opacity(forced_opacity::opaque); k.set_triangle_cull_mode(triangle_cull_mode::back);
  auto a = k.intersect(q, as); x.v[0] = float(a.type); if (a.type != NONE) { x.v[1] = a.distance; x.v[2] = a.primitive_id; x.v[3] = a.geometry_id; x.v[4] = *(const device float *)a.primitive_data; x.v[6] = a.triangle_barycentric_coord.x; x.v[8] = a.triangle_front_facing; } x.v[15] = 1;
  k.intersect(q, as, [&](intersection_result_ref<triangle_data> h) { y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { y.v[1] = h.get_distance(); y.v[2] = h.get_primitive_id(); y.v[3] = h.get_geometry_id(); y.v[4] = *(const device float *)h.get_primitive_data(); y.v[6] = h.get_triangle_barycentric_coord().x; y.v[8] = h.is_triangle_front_facing(); } y.v[15] = SAME; }); }
kernel void any(instance_acceleration_structure as [[buffer(0)]], ARGS) { RAY; intersector<instancing> k; k.accept_any_intersection(true); k.force_opacity(forced_opacity::opaque); auto a = k.intersect(q, as, 2u); x.v[0] = float(a.type); k.intersect(q, as, 2u, [&](intersection_result_ref<instancing> h) { y.v[0] = float(h.get_type()); }); }
// no hit: the result says infinite, in place stands the ray's end (measured on an M3)
kernel void nohit(instance_acceleration_structure as [[buffer(0)]], ARGS) { RAY; q.origin.z = 1000; intersector<instancing> k; auto a = k.intersect(q, as, 7u); x.v[0] = float(a.type); x.v[1] = isinf(a.distance) ? 1 : a.distance; k.intersect(q, as, 7u, [&](intersection_result_ref<instancing> h) { y.v[0] = float(h.get_type()); y.v[1] = h.get_distance() == q.max_distance; }); }
kernel void levels(instance_acceleration_structure as [[buffer(3)]], ARGS) { RAY; intersector<instancing, max_levels<3>, triangle_data> k; k.force_opacity(forced_opacity::opaque);
  auto a = k.intersect(q, as, 7u); x.v[0] = float(a.type); if (a.type != NONE) { x.v[1] = a.distance; x.v[2] = a.instance_count; for (uint n = 0; n < a.instance_count; n++) { x.v[3 + n] = a.instance_id[n]; x.v[6 + n] = a.user_instance_id[n]; } x.v[9] = a.primitive_id; }
  k.intersect(q, as, 7u, [&](intersection_result_ref<instancing, max_levels<3>, triangle_data> h) { y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { uint c = h.get_instance_count(); y.v[1] = h.get_distance(); y.v[2] = c; for (uint n = 0; n < c; n++) { y.v[3 + n] = h.get_instance_id(n); y.v[6 + n] = h.get_user_instance_id(n); } y.v[9] = h.get_primitive_id(); } }); }
kernel void curves(primitive_acceleration_structure as [[buffer(4)]], ARGS) { RAY; intersector<curve_data, triangle_data> k; k.assume_geometry_type(geometry_type::curve | geometry_type::triangle); k.force_opacity(forced_opacity::opaque);
  auto a = k.intersect(q, as); x.v[0] = float(a.type); if (a.type != NONE) { x.v[1] = a.distance; x.v[2] = a.primitive_id; x.v[3] = a.geometry_id; if (a.type == intersection_type::curve) x.v[4] = a.curve_parameter; }
  k.intersect(q, as, [&](intersection_result_ref<curve_data, triangle_data> h) { y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { y.v[1] = h.get_distance(); y.v[2] = h.get_primitive_id(); y.v[3] = h.get_geometry_id(); if (h.get_type() == intersection_type::curve) y.v[4] = h.get_curve_parameter(); } }); }
kernel void moving(acceleration_structure<primitive_motion> as [[buffer(5)]], ARGS) { RAY; intersector<primitive_motion, triangle_data> k; float t = float(i % 5) * .25f; auto a = k.intersect(q, as, t); x.v[0] = float(a.type); if (a.type != NONE) { x.v[1] = a.distance; x.v[2] = a.primitive_id; }
  k.intersect(q, as, t, [&](intersection_result_ref<primitive_motion, triangle_data> h) { y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { y.v[1] = h.get_distance(); y.v[2] = h.get_primitive_id(); } }); }
struct Pay { float3 c; uint n; };
[[intersection(triangle, triangle_data, instancing)]] bool second(uint p [[primitive_id]], uint n [[instance_id]], ray_data Pay &l [[payload]]) { l.c.y = max(l.c.y, float(n + 1)); l.n |= 1u << n; return p & 1; }
kernel void pay(instance_acceleration_structure as [[buffer(0)]], intersection_function_table<triangle_data, instancing> t [[buffer(6)]], ARGS) { RAY; intersector<triangle_data, instancing> k; k.force_opacity(forced_opacity::non_opaque); Pay p; p.c = float3(5, 0, 7); p.n = 32;
  { Pay z = p; auto a = k.intersect(q, as, 7u, t, z); x.v[0] = float(a.type); if (a.type != NONE) { x.v[1] = a.distance; x.v[2] = a.primitive_id; } x.v[3] = z.c.x; x.v[5] = z.c.z; }
  k.intersect(q, as, 7u, t, p, [&](intersection_result_ref<triangle_data, instancing> h, const ray_data Pay &z) { y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { y.v[1] = h.get_distance(); y.v[2] = h.get_primitive_id(); } y.v[3] = z.c.x; y.v[5] = z.c.z; }); }
// Functions out of a buffer. x: which function was called for geometry g of instance n (x.v[n * 2 + g] = 1 + its function_id + 1000 for `yes` + the user's number), y: the hit
struct Log { float v[8]; };
#if __METAL_VERSION__ >= 410
#define NUMBER(x) x
#else
#define NUMBER(x) -1
#endif
struct In { uint base, mul; ulong size, stride; };
#define FN [[intersection(triangle, triangle_data, instancing, intersection_function_buffer, user_data)]] bool
FN no(uint g [[geometry_id]], uint n [[instance_id]], uint f [[function_id]], const device uint *u [[user_data_buffer]], ray_data Log &l [[payload]]) { l.v[n * 2 + g] = 1 + f + u[1]; return false; }
FN yes(uint g [[geometry_id]], uint n [[instance_id]], ushort f [[function_id]], ray_data Log &l [[payload]]) { l.v[n * 2 + g] = 1001 + f; return true; }
#define TAGS instancing, triangle_data, intersection_function_buffer, user_data
#define IFB intersector<TAGS> k; k.set_base_id(a.base); k.set_geometry_multiplier(a.mul); intersection_function_buffer_arguments b; b.intersection_function_buffer = f; b.intersection_function_buffer_size = a.size; b.intersection_function_stride = a.stride; Log l = {}
#define BUFS constant In &a [[buffer(7)]], const device uint *u [[buffer(8)]], const device void *f [[buffer(9)]]
kernel void fbuf(instance_acceleration_structure as [[buffer(0)]], BUFS, ARGS) { RAY; IFB; auto h = k.intersect(q, as, 7u, b, u, l); for (uint n = 0; n < 8; n++) x.v[n] = l.v[n]; y.v[0] = float(h.type); if (h.type != NONE) { y.v[1] = h.distance; y.v[2] = h.geometry_id; y.v[3] = h.instance_id; } y.v[4] = NUMBER(h.function_id); }
kernel void fbufdirect(instance_acceleration_structure as [[buffer(0)]], BUFS, ARGS) { RAY; IFB; k.intersect(q, as, 7u, b, u, l, [&](intersection_result_ref<TAGS> h, const ray_data Log &l) { for (uint n = 0; n < 8; n++) x.v[n] = l.v[n]; y.v[0] = float(h.get_type()); if (h.get_type() != NONE) { y.v[1] = h.get_distance(); y.v[2] = h.get_geometry_id(); y.v[3] = h.get_instance_id(); } y.v[4] = NUMBER(h.get_function_id()); }); }
// Boxes, triangles and curves of one structure without instances, without the user's pointer, arguments out of memory; x: as calculated by the query, y: with functions
struct Hit { bool accept [[accept_intersection]]; float distance [[distance]]; };
[[intersection(bounding_box, triangle_data, curve_data, intersection_function_buffer)]] Hit ball(float3 s [[origin]], float3 d [[direction]], float lo [[min_distance]], float hi [[max_distance]], uint p [[primitive_id]]) { float z = 3.f + p; Hit h; h.distance = (z - s.z) / d.z; h.accept = h.distance >= lo && h.distance <= hi; return h; }
[[intersection(triangle, triangle_data, curve_data, intersection_function_buffer)]] bool tri(float2 b [[barycentric_coord]]) { return b.x > .25f; }
[[intersection(curve, triangle_data, curve_data, intersection_function_buffer)]] bool bend(float t [[curve_parameter]]) { return t > .5f; }
kernel void fkinds(primitive_acceleration_structure as [[buffer(10)]], constant intersection_function_buffer_arguments &a [[buffer(11)]], ARGS) { RAY; intersector<triangle_data, curve_data, intersection_function_buffer> k; k.assume_geometry_type(geometry_type::all); auto h = k.intersect(q, as, a); y.v[0] = float(h.type); if (h.type != NONE) { y.v[1] = h.distance; y.v[2] = h.geometry_id; y.v[3] = h.primitive_id; }
  intersection_query<triangle_data, curve_data> e; intersection_params ip; ip.assume_geometry_type(geometry_type::all); e.reset(q, as, ip);
  while (e.next()) { auto t = e.get_candidate_intersection_type(); if (t == intersection_type::bounding_box) { float d = (3.f + e.get_candidate_primitive_id() - q.origin.z) / q.direction.z; float hi = e.get_committed_intersection_type() == NONE ? q.max_distance : e.get_committed_distance(); if (d >= q.min_distance && d <= hi) e.commit_bounding_box_intersection(d); } else if (t == intersection_type::triangle) { if (e.get_candidate_triangle_barycentric_coord().x > .25f) e.commit_triangle_intersection(); } else if (e.get_candidate_curve_parameter() > .5f) e.commit_curve_intersection(); }
  auto t = e.get_committed_intersection_type(); x.v[0] = float(t); if (t != NONE) { x.v[1] = e.get_committed_distance(); x.v[2] = e.get_committed_geometry_id(); x.v[3] = e.get_committed_primitive_id(); } }
)";
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static id<MTLLibrary> lib; static int bad, runs; static bool verbose, numbers;
static const int W = 64, N = W * W;
struct Ray { float o[3], a, d[3], b; }; struct Out { float v[16]; };
static id<MTLBuffer> B(size_t n, const void *p = nullptr) { id<MTLBuffer> b = [dev newBufferWithLength:(n + 15) & ~15ul options:MTLResourceStorageModeShared]; if (p) memcpy(b.contents, p, n); else memset(b.contents, 0, b.length); return b; }
static bool done(id<MTLCommandBuffer> cb) { [cb commit]; [cb waitUntilCompleted]; if (!cb.error) return true; printf("RUN %s\n", cb.error.localizedDescription.UTF8String); return false; }
static id<MTLAccelerationStructure> built(MTLAccelerationStructureDescriptor *d) {
    MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:d]; id<MTLAccelerationStructure> s = [dev newAccelerationStructureWithSize:z.accelerationStructureSize]; if (!s) return nil;
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLAccelerationStructureCommandEncoder> e = [cb accelerationStructureCommandEncoder]; [e buildAccelerationStructure:s descriptor:d scratchBuffer:B(z.buildScratchBufferSize + 256) scratchBufferOffset:0]; [e endEncoding]; return done(cb) ? s : nil; }
// Two rectangles at heights 0 and 1.5; no ray of ours meets an edge or a diagonal exactly.
static const float kX[2] = {40.63f, 27.41f}, kY[2] = {31.27f, 52.83f}, kZ[2] = {0, 1.5f}; static const U kTable[2] = {1, 10};
// Instance n: turned by n quarters about z, `kS` times as large, moved.
static const float kS[4] = {1, .75f, 1.25f, .5f}, kT[4][3] = {{.13f, .21f, 0}, {60.37f, 3.19f, 4}, {63.11f, 61.07f, 9}, {5.43f, 58.61f, 14}}; static const U kInst[4] = {0, 3, 40, 7}, kMask[4] = {1, 2, 4, 2};
static void turn(int n, float x, float y, float &X, float &Y) { static const int c[4] = {1, 0, -1, 0}, s[4] = {0, 1, 0, -1}; X = c[n] * x - s[n] * y; Y = s[n] * x + c[n] * y; }
static id<MTLAccelerationStructure> flat, top, deep, kind[3], mix, moving; static NSMutableArray *all;
static id<MTLAccelerationStructure> instances(NSArray *of, int n, bool two) {
    MTLAccelerationStructureUserIDInstanceDescriptor in[4] = {}; for (int i = 0; i < n; i++) { float a, b, c, d; turn(i, 1, 0, a, b); turn(i, 0, 1, c, d); float s = kS[i]; auto &m = in[i].transformationMatrix; m.columns[0] = {a * s, b * s, 0}; m.columns[1] = {c * s, d * s, 0}; m.columns[2] = {0, 0, s}; m.columns[3] = {kT[i][0], kT[i][1], kT[i][2] * (two ? 3 : 1)};
        in[i].mask = two ? 255 : kMask[i]; in[i].userID = 1000 + 7 * i; in[i].intersectionFunctionTableOffset = kInst[i]; in[i].accelerationStructureIndex = i % (int)of.count; }
    MTLInstanceAccelerationStructureDescriptor *d = [MTLInstanceAccelerationStructureDescriptor descriptor]; d.instancedAccelerationStructures = of; d.instanceCount = n; d.instanceDescriptorType = MTLAccelerationStructureInstanceDescriptorTypeUserID; d.instanceDescriptorStride = sizeof in[0]; d.instanceDescriptorBuffer = B(sizeof in, in); return built(d); }
static bool scenes() { @autoreleasepool {
    float v[2][18]; NSMutableArray *g = [NSMutableArray array]; for (int k = 0; k < 2; k++) { float l = -2.37f, m = -1.41f, X = kX[k], Y = kY[k], Z = kZ[k], t[18] = {l, m, Z, X, m, Z, l, Y, Z, X, m, Z, X, Y, Z, l, Y, Z}; memcpy(v[k], t, sizeof t); float data[2] = {10.5f + k, 20.5f + k};
        MTLAccelerationStructureTriangleGeometryDescriptor *d = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; d.vertexBuffer = B(sizeof t, t); d.vertexStride = 12; d.vertexFormat = MTLAttributeFormatFloat3; d.triangleCount = 2; d.opaque = NO; d.intersectionFunctionTableOffset = kTable[k]; d.primitiveDataBuffer = B(8, data); d.primitiveDataStride = 4; d.primitiveDataElementSize = 4; [g addObject:d]; }
    MTLPrimitiveAccelerationStructureDescriptor *p = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; p.geometryDescriptors = g; if (!(flat = built(p)) || !(top = instances(@[flat], 4, false)) || !(deep = instances(@[top, flat], 3, true))) return false;
    // boxes, triangles and curves, each in a structure of its own (one may not hold several kinds)
    MTLAxisAlignedBoundingBox bb[2] = {{{1, 1, 2.5f}, {20.3f, 30.7f, 3.5f}}, {{10.2f, 20.3f, 3.5f}, {50.1f, 60.3f, 4.5f}}}; MTLAccelerationStructureBoundingBoxGeometryDescriptor *b = [MTLAccelerationStructureBoundingBoxGeometryDescriptor descriptor]; b.boundingBoxBuffer = B(sizeof bb, bb); b.boundingBoxCount = 2; b.boundingBoxStride = sizeof bb[0]; b.opaque = NO; b.intersectionFunctionTableOffset = 0;
    MTLAccelerationStructureTriangleGeometryDescriptor *t = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; t.vertexBuffer = B(72, v[1]); t.vertexStride = 12; t.vertexFormat = MTLAttributeFormatFloat3; t.triangleCount = 2; t.opaque = NO; t.intersectionFunctionTableOffset = 1;
    float cp[12] = {2, 50, 1, 20, 62, 1, 40, 30, 1, 62, 50, 1}, rad[4] = {3, 5, 4, 6}; uint16_t ix = 0; MTLAccelerationStructureCurveGeometryDescriptor *c = [MTLAccelerationStructureCurveGeometryDescriptor descriptor]; c.controlPointBuffer = B(48, cp); c.controlPointCount = 4; c.controlPointStride = 12; c.controlPointFormat = MTLAttributeFormatFloat3; c.radiusBuffer = B(16, rad); c.radiusFormat = MTLAttributeFormatFloat; c.radiusStride = 4;
    c.indexBuffer = B(2, &ix); c.indexType = MTLIndexTypeUInt16; c.segmentCount = 1; c.segmentControlPointCount = 4; c.curveType = MTLCurveTypeRound; c.curveBasis = MTLCurveBasisBezier; c.curveEndCaps = MTLCurveEndCapsNone; c.opaque = NO; c.intersectionFunctionTableOffset = 2;
    NSArray *of = @[b, t, c]; for (int i = 0; i < 3; i++) { MTLPrimitiveAccelerationStructureDescriptor *m = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; m.geometryDescriptors = @[of[i]]; if (!(kind[i] = built(m))) return false; } mix = kind[2];
    float later[18]; for (int i = 0; i < 18; i++) later[i] = v[0][i] + (i % 3 == 0 ? 20.17f : i % 3 == 2 ? 6 : 0); MTLMotionKeyframeData *k[2] = {[MTLMotionKeyframeData data], [MTLMotionKeyframeData data]}; k[0].buffer = B(72, v[0]); k[1].buffer = B(72, later);
    MTLAccelerationStructureMotionTriangleGeometryDescriptor *mt = [MTLAccelerationStructureMotionTriangleGeometryDescriptor descriptor]; mt.vertexBuffers = @[k[0], k[1]]; mt.vertexStride = 12; mt.vertexFormat = MTLAttributeFormatFloat3; mt.triangleCount = 2; mt.opaque = YES; MTLPrimitiveAccelerationStructureDescriptor *mp = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; mp.geometryDescriptors = @[mt]; mp.motionKeyframeCount = 2; if (!(moving = built(mp))) return false;
    all = [NSMutableArray arrayWithObjects:flat, top, deep, kind[0], kind[1], kind[2], moving, nil]; return true; } }
struct Pipe { id<MTLComputePipelineState> p; std::vector<id<MTLFunctionHandle>> h; };
static bool pipe(const char *name, NSArray<NSString *> *functions, Pipe &r) {
    NSError *e = nil; id<MTLFunction> f = [lib newFunctionWithName:@(name)]; MTLComputePipelineDescriptor *d = [MTLComputePipelineDescriptor new]; d.computeFunction = f; NSMutableArray *l = [NSMutableArray array]; for (NSString *n in functions) { id<MTLFunction> x = [lib newFunctionWithName:n]; if (x) [l addObject:x]; } if (l.count) { MTLLinkedFunctions *k = [MTLLinkedFunctions linkedFunctions]; k.functions = l; d.linkedFunctions = k; }
    r.p = f ? [dev newComputePipelineStateWithDescriptor:d options:0 reflection:nil error:&e] : nil; if (!r.p) { bad++; runs++; printf("%-24s PIPELINE %s\n", name, f ? e.localizedDescription.UTF8String : "no such function"); return false; } for (id<MTLFunction> x in l) r.h.push_back([r.p functionHandleWithFunction:x]); return true; }
static id<MTLBuffer> straight, tilted;
static id<MTLAccelerationStructure> first0;
// For a look at a translation without a GPU (tools/sim_rays.h): KEEP=DIR writes what each call gets, FROM=DIR judges answers made elsewhere.
struct Call { int first, mix, functions, offset, records; U base, mul; uint64_t size, stride; U user[2]; U rays; }; static Call now; static std::vector<U> records; static std::map<std::string, int> calls; static int every = 1;
static id<MTLBuffer> go(const char *name, const Pipe &p, id<MTLBuffer> rays, void (^more)(id<MTLComputeCommandEncoder>)) {
    id<MTLBuffer> o = B(sizeof(Out) * 2 * N); const char *keep = getenv("KEEP"), *from = getenv("FROM"); const std::string file = std::string(keep ? keep : from ? from : "") + "/" + name + "-" + std::to_string(calls[name]++);
    if (keep) { now.first = first0 == flat; for (int k = 0; k < 3; k++) if (mix == kind[k]) now.mix = k; now.records = (int)records.size(); if (FILE *f = fopen((file + ".in").c_str(), "wb")) { fwrite(&now, sizeof now, 1, f); fwrite(rays.contents, sizeof(Ray), N, f); fwrite(records.data(), 4, records.size(), f); fclose(f); } }
    if (from) { FILE *f = fopen((file + ".out").c_str(), "rb"); if (!f) return nil; fread(o.contents, sizeof(Out), 2 * N, f); fclose(f); return o; }
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder]; [c setComputePipelineState:p.p]; id<MTLAccelerationStructure> at[6] = {first0, nil, nil, deep, mix, moving}; for (int i = 0; i < 6; i++) if (at[i]) [c setAccelerationStructure:at[i] atBufferIndex:i]; [c setAccelerationStructure:mix atBufferIndex:10];
    [c setBuffer:rays offset:0 atIndex:1]; [c setBuffer:o offset:0 atIndex:2]; for (id<MTLAccelerationStructure> s in all) [c useResource:s usage:MTLResourceUsageRead]; if (more) more(c); [c dispatchThreads:MTLSizeMake(N, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)]; [c endEncoding]; return done(cb) ? o : nil; }
static void verdict(const char *name, const char *note, long wrong, long hits, const std::string &first) { runs++; if (wrong) bad++; printf("%-12s %-34s %s %ld of %d, %ld hits%s%s\n", name, note, wrong ? "WRONG" : "ok   ", wrong, N, hits, first.empty() ? "" : "  first: ", first.c_str()); }
static std::string line(const float *v, int n) { std::string s; char t[32]; for (int i = 0; i < n; i++) { snprintf(t, sizeof t, " %g", v[i]); s += t; } return s; }
static void same(const char *name, const char *note, id<MTLBuffer> o, bool none = false) { // ordinary against in place
    if (!o) { verdict(name, note, N, 0, "not run"); return; } const Out *r = (const Out *)o.contents; long wrong = 0, hits = 0, kinds = 0; std::string first; for (int i = 0; i < N; i += every) { const Out &x = r[2 * i], &y = r[2 * i + 1]; hits += x.v[0] != 0; kinds |= 1 << (int)fminf(fmaxf(x.v[0], 0), 7); bool ok = true; for (int k = 0; k < 16; k++) ok &= x.v[k] == y.v[k] || fabsf(x.v[k] - y.v[k]) <= 2e-5f * fmaxf(1, fabsf(x.v[k])); if (!ok && !wrong++) first = "ray " + std::to_string(i) + ":" + line(x.v, 16) + " |" + line(y.v, 16); }
    if (none ? hits != 0 : !hits) { if (!wrong) { wrong = N; first = "none hits: proves nothing"; } } if (verbose) printf("  kinds of hits %lx\n", kinds); verdict(name, note, wrong, hits, first); }
static void direct() {
    struct { const char *name; bool tilt; } t[] = {{"plain", 0}, {"plain", 1}, {"prim", 1}, {"any", 1}, {"levels", 0}, {"levels", 1}, {"curves", 0}, {"curves", 1}, {"moving", 0}, {"moving", 1}};
    for (auto &c : t) for (int k = strcmp(c.name, "curves") ? 2 : 1; k < 3; k++) { Pipe p; mix = kind[k]; first0 = strcmp(c.name, "prim") ? top : flat; if (pipe(c.name, nil, p)) same(c.name, k == 1 ? "triangles for curves too" : c.tilt ? "tilted rays" : "straight rays", go(c.name, p, c.tilt ? tilted : straight, nil)); }
    { Pipe p; if (pipe("nohit", nil, p)) { id<MTLBuffer> o = go("nohit", p, straight, nil); same("nohit", "distance without a hit", o, true);  } }
    { Pipe p; if (pipe("pay", @[@"second"], p)) { MTLIntersectionFunctionTableDescriptor *d = [MTLIntersectionFunctionTableDescriptor intersectionFunctionTableDescriptor]; d.functionCount = 64; id<MTLIntersectionFunctionTable> f = [p.p newIntersectionFunctionTableWithDescriptor:d]; for (int i = 0; i < 64; i++) [f setFunction:p.h[0] atIndex:i]; for (int k = 0; k < 2; k++) same("pay", k ? "payload and table, tilted" : "payload and table, straight", go("pay", p, k ? tilted : straight, ^(id<MTLComputeCommandEncoder> c) { [c setIntersectionFunctionTable:f atBufferIndex:6]; [c useResource:f usage:MTLResourceUsageRead]; })); } }
}
struct In { U base, mul; uint64_t size, stride; };
static bool over(int n, int g, float x, float y, float &z) { float X, Y; turn((4 - n) & 3, (x - kT[n][0]) / kS[n], (y - kT[n][1]) / kS[n], X, Y); z = kT[n][2] + kS[n] * kZ[g]; return X > -2.37f && X < kX[g] && Y > -1.41f && Y < kY[g]; }
static void buffers() {
    first0 = top;
    bool m3 = [dev.name hasPrefix:@"Apple"] && !getenv("FROM"); enum { kNo = 1, kYes = 2, kEmpty = 3 };
    struct Case { const char *note; In in; int (*what)(U record); int offset; } cases[] = {
        {"all refuse", {0, 1, 0, 16}, [](U) { return 1; }, 0}, {"all accept", {0, 1, 0, 16}, [](U) { return 2; }, 0}, {"all empty", {0, 1, 0, 16}, [](U) { return 3; }, 0}, {"odd records accept", {0, 1, 0, 16}, [](U r) { return r & 1 ? 2 : 1; }, 0}, {"multiplier 0", {0, 0, 0, 16}, [](U r) { return r == 40 ? 1 : 2; }, 0}, {"base 5, multiplier 3", {5, 3, 0, 8}, [](U r) { return r % 3 ? 2 : 1; }, 0},
        {"stride 24, every third empty", {1, 1, 0, 24}, [](U r) { return r % 3 == 0 ? 3 : 1; }, 0}, {"stride 0: one for all", {3, 1, 0, 0}, [](U) { return 2; }, 0}, {"stride 0: refuses", {3, 1, 0, 0}, [](U) { return 1; }, 0}, {"stride 4096 + 32", {0, 2, 0, 4096 + 32}, [](U r) { return r & 2 ? 2 : 1; }, 0}, {"stride 264, buffer offset 1024", {2, 1, 0, 264}, [](U r) { return r & 1 ? 1 : 2; }, 1024}, {"size of 12 records, rest refuses", {0, 1, 12 * 16, 16}, [](U r) { return r < 12 ? 2 : 1; }, 0}};
    U ud[2] = {77, 100000}; id<MTLBuffer> user = B(8, ud);
    for (const char *name : {"fbuf", "fbufdirect"}) { Pipe p; if (!pipe(name, @[@"no", @"yes"], p)) continue; if (verbose) printf("  handles %llx %llx\n", p.h[0].gpuResourceID._impl, p.h[1].gpuResourceID._impl);
        for (auto &t : cases) @autoreleasepool { const In in = t.in; const U stride = in.stride & 0xfff; const bool tail = in.size != 0 && !m3; In a = in; if (!a.size) a.size = 256 * 1024; id<MTLBuffer> f = B(300 * 1024); now = {}; now.offset = t.offset; now.base = a.base; now.mul = a.mul; now.size = a.size; now.stride = a.stride; now.user[0] = ud[0]; now.user[1] = ud[1]; records.clear(); for (U r = 0; r < 200; r++) { int w = t.what(r); uint64_t h[1] = {w == kEmpty ? 0 : p.h[w == kYes].gpuResourceID._impl}; records.push_back(w == kEmpty ? 0 : w == kYes ? 2 : 1); if (stride || !r) memcpy((char *)f.contents + t.offset + r * stride, h, 8); }
            id<MTLBuffer> o = go(name, p, straight, ^(id<MTLComputeCommandEncoder> c) { [c setBytes:&a length:sizeof a atIndex:7]; [c setBuffer:user offset:0 atIndex:8]; [c setBuffer:f offset:t.offset atIndex:9]; }); if (!o) { verdict(name, t.note, N, 0, "not run"); continue; }
            long wrong = 0, hits = 0; std::string first; const Out *r = (const Out *)o.contents;
            for (int i = 0; i < N; i += every) { float best = INFINITY, full[8] = {}, zs[8]; int bg = -1, bn = -1; for (int k = 0; k < 8; k++) { int n = k >> 1, g = k & 1; zs[k] = INFINITY; float z; if (!(kMask[n] & 7) || !over(n, g, i % W, i / W, z)) continue; zs[k] = z; U rec = in.base + kInst[n] + in.mul * kTable[g]; int w = t.what(stride ? rec : 0); if (tail && rec >= 12) { w = 0; } if (w == kNo) full[k] = 1 + rec + ud[1]; if (w == kYes) full[k] = 1001 + rec; if ((w == kYes || w == kEmpty) && z < best) best = z, bg = g, bn = n; }
                const float *x = r[2 * i].v, *y = r[2 * i + 1].v; bool ok = true; for (int k = 0; k < 8; k++) ok &= x[k] == full[k] || (x[k] == 0 && zs[k] >= best); // what lies behind the hit need not be asked
                const bool hit = bn >= 0; hits += hit; ok &= hit ? y[0] == 1 && fabsf(y[1] - (best + 5)) < 1e-3f && y[2] == bg && y[3] == bn : y[0] == 0; if (numbers) ok &= y[4] == (hit ? float(in.base + kInst[bn] + in.mul * kTable[bg]) : 0);
                if (!ok && !wrong++) first = "ray " + std::to_string(i) + ": called" + line(x, 8) + " hit" + line(y, 5) + ", not" + line(full, 8) + " hit " + std::to_string(best + 5) + " " + std::to_string(bg) + " " + std::to_string(bn); }
            verdict(name, t.note, wrong, hits, first); } }
    Pipe p; if (pipe("fkinds", @[@"ball", @"tri", @"bend"], p)) for (int k = 0; k < 6; k++) { mix = kind[k / 2]; now = {}; now.size = 48; now.stride = 16; records = {1, 2, 3}; id<MTLBuffer> f = B(64); for (int i = 0; i < 3; i++) ((uint64_t *)f.contents)[i * 2] = p.h[i].gpuResourceID._impl; struct { uint64_t at, size, stride; } a = {f.gpuAddress, 48, 16}; id<MTLBuffer> ab = B(sizeof a, &a);
        static const char *notes[] = {"boxes", "boxes, tilted", "triangles", "triangles, tilted", "curves", "curves, tilted"}; same("fkinds", notes[k], go("fkinds", p, k & 1 ? tilted : straight, ^(id<MTLComputeCommandEncoder> c) { [c setBuffer:ab offset:0 atIndex:11]; [c useResource:f usage:MTLResourceUsageRead]; })); }
}
int main(int n, char **v) { @autoreleasepool {
    setvbuf(stdout, nullptr, _IOLBF, 0); std::string part; for (int i = 1; i < n; i++) if (!strcmp(v[i], "-v")) verbose = true; else part = v[i]; alarm(100); if (getenv("EVERY")) every = atoi(getenv("EVERY"));
    dev = MTLCreateSystemDefaultDevice(); if (!dev) { puts("RESULT WRONG no device"); return 1; } printf("device: %s\n", dev.name.UTF8String); if (!dev.supportsRaytracing) { puts("RESULT WRONG this process gets no ray tracing (NATIVE_METAL_RAY_TRACING=1?)"); return 1; } q = [dev newCommandQueue];
    NSError *e = nil; for (int minor : {1, 0}) { MTLCompileOptions *o = [MTLCompileOptions new]; o.languageVersion = (MTLLanguageVersion)((4 << 16) + minor); if ((lib = [dev newLibraryWithSource:@(kSource) options:o error:&e])) { numbers = minor == 1; break; } } if (!lib) { printf("RESULT WRONG source: %.900s\n", e.localizedDescription.UTF8String); return 1; } if (!numbers) puts("language 4.0 only: function_id of results not checked");
    if (!scenes()) { puts("RESULT WRONG no scenes"); return 1; } std::vector<Ray> r(N), t(N); for (int i = 0; i < N; i++) { float x = i % W, y = i / W; r[i] = {{x, y, -5}, .25f, {0, 0, 1}, 1000}; float a = .3f * sinf(i * .37f), b = .3f * cosf(i * .11f); t[i] = {{x, y, i & 64 ? 40.f : -5.f}, .125f, {a, b, i & 64 ? -1.f : 1.f}, i % 7 ? 1000.f : 12.f}; } straight = B(N * sizeof(Ray), r.data()); tilted = B(N * sizeof(Ray), t.data());
    if (part.empty() || part == "direct") direct(); if (part.empty() || part == "buffers") buffers();
    printf("RESULT %s %d of %d\n", bad || !runs ? "WRONG" : "ok", runs - bad, runs); return bad || !runs; } }
