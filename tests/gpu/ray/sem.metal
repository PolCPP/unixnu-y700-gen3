// The test kernels. OWN: our structure and walk as plain shader code; otherwise the device's ray tracing. INST: with instances.
struct TRay { packed_float3 o; float lo; packed_float3 d; float hi; };
struct TPar { uint mode, mask, tcull, ocull, force, ccw, any, policy; }; // mode 0: query, 1: intersector, 2 and up: fun.metal; ccw: 1 counterclockwise, from bit 8 geometry types, from bit 16 geometry cull mode
struct TOut { uint type; float t; uint prim, geo, inst, user, front, cand, sum, steps; float u, v; packed_float3 oo, od; float m[24]; float least; uint bad; }; // least: how near a candidate came to an edge
struct FB { packed_float3 lo, hi; }; // a box, and in it a sphere: what is hit for the functions
struct World { device const packed_float3 *v; constant uint2 *geo; constant FB *b; constant uint *which; }; // geo[structure * 8 + geometry]: first vertex, first box
template <typename B> static bool sphere(B b, float3 o, float3 d, float lo, float hi, thread float &t, thread float &least, bool edge) {
  const float3 l = b.lo, h = b.hi, e = h - l, c = (l + h) * 0.5f - o; const float a = dot(d, d), m = dot(c, d) / a, r = 0.45f * min3(e.x, e.y, e.z); const float3 n = c - d * m; const float x = (r * r - dot(n, n)) / a;
  if (edge) { const float3 u = (l - o) / d, v = (h - o) / d, n_ = min(u, v), f = max(u, v); const float in = max(max3(n_.x, n_.y, n_.z), lo), out = min(min3(f.x, f.y, f.z), hi); if (!(out - in > 1e-3f * max(abs(in), 1e-3f))) least = 0; }
  if (abs(x) * a < 1e-3f * r * r) least = 0; if (!(x >= 0) || !(r > 0)) return false; const float s = sqrt(x), t0 = m - s, t1 = m + s; if (min(abs(t0 - lo), abs(t1 - lo)) < 1e-4f * abs(lo)) least = 0; t = t0 >= lo ? t0 : t1; return t >= lo && t <= hi; }
#ifdef RUN_TIME_TYPES // the types of geometry come from a buffer: our translator must be ready for curves too
#define GEO(p) geometry_type((p).ccw >> 8 & 0xff)
#else // as in ordinary programs: it can see that there are none
#define GEO(p) geometry_type((p).ccw >> 8 & 3)
#endif
#ifdef OWN
#ifdef OWN_CHIP
#define next_intersection_query chip_next_intersection_query
#define intersect chip_intersect
#endif
#define GETTER(T, n) T n() thread { return n##_intersection_query(&q); }
struct Q { RayQuery q;
  bool next() thread { return next_intersection_query(&q); } void commit_triangle_intersection() thread { commit_triangle_intersection_intersection_query(&q); }
  uint get_candidate_intersection_type() thread { return get_candidate_intersection_type_intersection_query(&q); } void commit_bounding_box_intersection(float t) thread { commit_bounding_box_intersection_intersection_query(&q, t); } bool is_candidate_non_opaque_bounding_box() thread { return is_candidate_non_opaque_bounding_box_intersection_query(&q); }
  GETTER(uint, get_candidate_geometry_id) GETTER(uint, get_candidate_instance_id) GETTER(float3, get_candidate_ray_origin) GETTER(float3, get_candidate_ray_direction)
  GETTER(uint, get_candidate_primitive_id) GETTER(float2, get_candidate_triangle_barycentric_coord) GETTER(uint, get_committed_intersection_type) GETTER(float, get_committed_distance) GETTER(uint, get_committed_primitive_id) GETTER(uint, get_committed_geometry_id)
  GETTER(bool, is_committed_triangle_front_facing) GETTER(float2, get_committed_triangle_barycentric_coord) GETTER(uint, get_committed_instance_id) GETTER(uint, get_committed_user_instance_id)
  GETTER(float4x3, get_committed_object_to_world_transform) GETTER(float4x3, get_committed_world_to_object_transform) GETTER(float3, get_committed_ray_origin) GETTER(float3, get_committed_ray_direction)
};
#define AS constant ulong &as [[buffer(0)]]
#define RESET(q_, r) reset_intersection_query(&(q_).q, (r).o, (r).d, (r).lo, (r).hi, as, p.mask, p.ccw & 1, p.tcull, p.ccw >> 16, p.ocull, p.force, INST, false, p.any != 0)
#define STEPS(q_) (q_).q.steps
#else
#include <metal_raytracing>
using namespace raytracing;
#define STEPS(q_) 0u
#if INST
#define TAGS instancing, triangle_data
#define AS instance_acceleration_structure as [[buffer(0)]]
#define RESET(q_, r) (q_).reset(ray((r).o, (r).d, (r).lo, (r).hi), as, p.mask, params(p))
#else
#define TAGS triangle_data
#define AS primitive_acceleration_structure as [[buffer(0)]]
#define RESET(q_, r) (q_).reset(ray((r).o, (r).d, (r).lo, (r).hi), as, params(p))
#endif
typedef intersection_query<TAGS> Q;
static intersection_params params(constant TPar &p) { intersection_params x; x.set_triangle_cull_mode(triangle_cull_mode(p.tcull)); x.set_opacity_cull_mode(opacity_cull_mode(p.ocull)); x.force_opacity(forced_opacity(p.force));
  x.set_triangle_front_facing_winding(p.ccw & 1 ? winding::counterclockwise : winding::clockwise); x.accept_any_intersection(p.any != 0); x.set_geometry_cull_mode(geometry_cull_mode(p.ccw >> 16)); x.assume_geometry_type(GEO(p)); return x; }
#endif
#define RESULT(q, o) { o.type = uint(q.get_committed_intersection_type()); o.t = q.get_committed_distance(); o.steps = STEPS(q); if (o.type) { \
    o.prim = q.get_committed_primitive_id(); o.geo = q.get_committed_geometry_id(); if (o.type == 1) { o.front = q.is_committed_triangle_front_facing(); float2 b = q.get_committed_triangle_barycentric_coord(); o.u = b.x; o.v = b.y; } RESULT2(q, o) } }
#if INST
#define RESULT2(q, o) o.inst = q.get_committed_instance_id(); o.user = q.get_committed_user_instance_id(); float4x3 w = q.get_committed_object_to_world_transform(), x = q.get_committed_world_to_object_transform(); \
    for (uint k = 0; k < 12; ++k) { o.m[k] = w[k / 3][k % 3]; o.m[12 + k] = x[k / 3][k % 3]; } o.oo = q.get_committed_ray_origin(); o.od = q.get_committed_ray_direction();
#else
#define RESULT2(q, o)
#endif
#ifdef OWN
#define NONE 0u
#else
#define NONE intersection_type::none
#endif
#if INST
#define KID(q) w.which[q.get_candidate_instance_id()]
#else
#define KID(q) 0u
#endif
#define RO(q) q.get_candidate_ray_origin()
#define RD(q) q.get_candidate_ray_direction()
kernel void trace_query(AS, device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], constant World &w [[buffer(4)]], uint i [[thread_position_in_grid]]) {
  TOut o = {}; o.least = 1; Q q; RESET(q, rays[i]); uint guard = 0;
  while (q.next()) { uint c = q.get_candidate_primitive_id(); o.cand++; if (++guard > 100000u) break;
    if (uint(q.get_candidate_intersection_type()) == 1) { float2 b = q.get_candidate_triangle_barycentric_coord(); if (p.policy == 0) o.least = min(o.least, min3(b.x, b.y, 1 - b.x - b.y)); o.sum += c * 2654435761u ^ c; if (p.policy == 1 || (p.policy == 2 && c % 3 != 0)) q.commit_triangle_intersection(); continue; }
    o.sum += (c * 2654435761u ^ c) + q.is_candidate_non_opaque_bounding_box() + 7 * q.get_candidate_geometry_id(); float t, least = o.least; const float hi = q.get_committed_intersection_type() == NONE ? rays[i].hi : q.get_committed_distance(); const uint kid = KID(q);
    const bool hit = sphere(w.b[w.geo[kid * 8 + q.get_candidate_geometry_id()].y + c], RO(q), RD(q), rays[i].lo, hi, t, least, p.policy == 0); o.least = least; if (hit && (p.policy == 1 || (p.policy == 2 && c % 3 != 0))) q.commit_bounding_box_intersection(t); }
  RESULT(q, o) if (p.policy) o.cand = o.sum = 0; out[i] = o;
}
kernel void trace_intersect(AS, device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], uint i [[thread_position_in_grid]]) {
  TOut o = {}; o.least = 1; TRay r = rays[i];
#ifdef OWN
  Q q; RESET(q, r); intersect(&q.q); RESULT(q, o) if (!o.type) o.t = INFINITY; /* as Apple's intersector */ for (uint k = 0; k < 24; ++k) o.m[k] = 0; o.oo = o.od = float3(0);
#else
  intersector<TAGS> z; z.set_triangle_cull_mode(triangle_cull_mode(p.tcull)); z.set_opacity_cull_mode(opacity_cull_mode(p.ocull)); z.force_opacity(forced_opacity(p.force)); z.set_geometry_cull_mode(geometry_cull_mode(p.ccw >> 16)); z.assume_geometry_type(GEO(p));
  z.set_triangle_front_facing_winding(p.ccw & 1 ? winding::counterclockwise : winding::clockwise); z.accept_any_intersection(p.any != 0);
#if INST
  auto h = z.intersect(ray(r.o, r.d, r.lo, r.hi), as, p.mask);
#else
  auto h = z.intersect(ray(r.o, r.d, r.lo, r.hi), as);
#endif
  o.type = uint(h.type); o.t = h.distance;
  if (o.type) { o.prim = h.primitive_id; o.geo = h.geometry_id; if (o.type == 1) o.front = h.triangle_front_facing; if (o.type == 1) { o.u = h.triangle_barycentric_coord.x; o.v = h.triangle_barycentric_coord.y; }
#if INST
    o.inst = h.instance_id; o.user = h.user_instance_id;
#endif
  }
#endif
  out[i] = o;
}
#ifdef OWN
// What a kernel with a function table must find, without functions: codes holds for every entry 0 nothing, 1 accepts triangles, 2 a function.
kernel void table_own(AS, device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], constant World &w [[buffer(4)]], constant uint *codes [[buffer(5)]], uint i [[thread_position_in_grid]]) {
  TOut o = {}; o.least = 1; Q q; RESET(q, rays[i]); uint guard = 0;
  while (q.next()) { if (++guard > 100000u) break; const uint c = q.get_candidate_primitive_id(), entry = get_candidate_geometry_table_offset_intersection_query(&q.q) + (INST ? get_candidate_instance_table_offset_intersection_query(&q.q) : 0u), code = codes[entry]; const bool yes = p.policy == 1 || (p.policy == 2 && c % 3 != 0);
    if (uint(q.get_candidate_intersection_type()) == 1) { if (code == 1 || (code == 2 && yes)) q.commit_triangle_intersection(); continue; }
    if (code != 2) continue; float t, least = 1; const float hi = q.get_committed_intersection_type() == 0u ? rays[i].hi : q.get_committed_distance(); if (sphere(w.b[w.geo[KID(q) * 8 + q.get_candidate_geometry_id()].y + c], RO(q), RD(q), rays[i].lo, hi, t, least, false) && yes) q.commit_bounding_box_intersection(t); }
  RESULT(q, o) if (!o.type) o.t = INFINITY; for (uint k = 0; k < 24; ++k) o.m[k] = 0; o.oo = o.od = float3(0); out[i] = o;
}
#endif
