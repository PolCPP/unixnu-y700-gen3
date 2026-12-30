// The test kernels. OWN: our structure and walk as plain shader code; otherwise the device's ray tracing. INST: with instances.
struct TRay { packed_float3 o; float lo; packed_float3 d; float hi; };
struct TPar { uint mode, mask, tcull, ocull, force, ccw, any, policy; }; // mode 0: query, 1: intersector
struct TOut { uint type; float t; uint prim, geo, inst, user, front, cand, sum, steps; float u, v; packed_float3 oo, od; float m[24]; float least; uint pad; }; // least: how near a candidate came to an edge
#ifdef OWN
#define GETTER(T, n) T n() thread { return n##_intersection_query(&q); }
struct Q { RayQuery q;
  bool next() thread { return next_intersection_query(&q); } void commit_triangle_intersection() thread { commit_triangle_intersection_intersection_query(&q); }
  GETTER(uint, get_candidate_primitive_id) GETTER(float2, get_candidate_triangle_barycentric_coord) GETTER(uint, get_committed_intersection_type) GETTER(float, get_committed_distance) GETTER(uint, get_committed_primitive_id) GETTER(uint, get_committed_geometry_id)
  GETTER(bool, is_committed_triangle_front_facing) GETTER(float2, get_committed_triangle_barycentric_coord) GETTER(uint, get_committed_instance_id) GETTER(uint, get_committed_user_instance_id)
  GETTER(float4x3, get_committed_object_to_world_transform) GETTER(float4x3, get_committed_world_to_object_transform) GETTER(float3, get_committed_ray_origin) GETTER(float3, get_committed_ray_direction)
};
#define AS constant ulong &as [[buffer(0)]]
#define RESET(q_, r) reset_intersection_query(&(q_).q, (r).o, (r).d, (r).lo, (r).hi, as, p.mask, p.ccw, p.tcull, 0, p.ocull, p.force, 1, INST, p.any != 0)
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
  x.set_triangle_front_facing_winding(p.ccw ? winding::counterclockwise : winding::clockwise); x.accept_any_intersection(p.any != 0); x.assume_geometry_type(geometry_type::triangle); return x; }
#endif
#define RESULT(q, o) { o.type = uint(q.get_committed_intersection_type()); o.t = q.get_committed_distance(); o.steps = STEPS(q); if (o.type) { \
    o.prim = q.get_committed_primitive_id(); o.geo = q.get_committed_geometry_id(); o.front = q.is_committed_triangle_front_facing(); float2 b = q.get_committed_triangle_barycentric_coord(); o.u = b.x; o.v = b.y; RESULT2(q, o) } }
#if INST
#define RESULT2(q, o) o.inst = q.get_committed_instance_id(); o.user = q.get_committed_user_instance_id(); float4x3 w = q.get_committed_object_to_world_transform(), x = q.get_committed_world_to_object_transform(); \
    for (uint k = 0; k < 12; ++k) { o.m[k] = w[k / 3][k % 3]; o.m[12 + k] = x[k / 3][k % 3]; } o.oo = q.get_committed_ray_origin(); o.od = q.get_committed_ray_direction();
#else
#define RESULT2(q, o)
#endif
kernel void trace_query(AS, device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], uint i [[thread_position_in_grid]]) {
  TOut o = {}; o.least = 1; Q q; RESET(q, rays[i]); uint guard = 0;
  while (q.next()) { uint c = q.get_candidate_primitive_id(); o.cand++; { float2 b = q.get_candidate_triangle_barycentric_coord(); if (p.policy == 0) o.least = min(o.least, min3(b.x, b.y, 1 - b.x - b.y)); } o.sum += c * 2654435761u ^ c; if (p.policy == 1 || (p.policy == 2 && c % 3 != 0)) q.commit_triangle_intersection(); if (++guard > 100000u) break; }
  RESULT(q, o) if (p.policy) o.cand = o.sum = 0; out[i] = o;
}
kernel void trace_intersect(AS, device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], uint i [[thread_position_in_grid]]) {
  TOut o = {}; o.least = 1; TRay r = rays[i];
#ifdef OWN
  Q q; RESET(q, r); intersect(&q.q); RESULT(q, o) if (!o.type) o.t = INFINITY; /* as Apple's intersector */ for (uint k = 0; k < 24; ++k) o.m[k] = 0; o.oo = o.od = float3(0);
#else
  intersector<TAGS> z; z.set_triangle_cull_mode(triangle_cull_mode(p.tcull)); z.set_opacity_cull_mode(opacity_cull_mode(p.ocull)); z.force_opacity(forced_opacity(p.force)); z.assume_geometry_type(geometry_type::triangle);
  z.set_triangle_front_facing_winding(p.ccw ? winding::counterclockwise : winding::clockwise); z.accept_any_intersection(p.any != 0);
#if INST
  auto h = z.intersect(ray(r.o, r.d, r.lo, r.hi), as, p.mask);
#else
  auto h = z.intersect(ray(r.o, r.d, r.lo, r.hi), as);
#endif
  o.type = uint(h.type); o.t = h.distance;
  if (o.type) { o.prim = h.primitive_id; o.geo = h.geometry_id; o.front = h.triangle_front_facing; o.u = h.triangle_barycentric_coord.x; o.v = h.triangle_barycentric_coord.y;
#if INST
    o.inst = h.instance_id; o.user = h.user_instance_id;
#endif
  }
#endif
  out[i] = o;
}
