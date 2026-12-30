// Intersection functions and the kernels that use them (api only). Everything a function is told is checked against what was built, and
// the calls are counted; where nothing is accepted both do not depend on the order in which a structure is walked through.
struct FPay { uint calls, sum, bad; float least; device const TRay *ray; uint accept; }; // a pointer in the payload on purpose
struct FHit { bool accept [[accept_intersection]]; bool go [[continue_search]]; };
struct FBox { bool accept [[accept_intersection]]; bool go [[continue_search]]; float t [[distance]]; };
struct FSet { uint stop, salt; };
[[visible]] uint mix_a(uint a, uint b) { return (a ^ b * 2654435761u) * 48271u; }
[[visible]] uint mix_b(uint a, uint b) { return (a ^ b * 2246822519u) * 69621u; }
typedef uint Mix(uint, uint);
#if INST
#define ITAG instancing,
#define IARG uint inst [[instance_id]], uint user [[user_instance_id]], uint ito [[instance_intersection_function_table_offset]],
#define ISET const uint kid = w.which[inst]; sum = sum * 31 + inst * 7 + user + ito * 1013;
#define TABLE(...) intersection_function_table<instancing, __VA_ARGS__>
#define AST instance_acceleration_structure
#else
#define ITAG
#define IARG
#define ISET const uint kid = 0;
#define TABLE(...) intersection_function_table<__VA_ARGS__>
#define AST primitive_acceleration_structure
#endif
#define NEAR(a, b, e) all(abs((a) - (b)) <= (e))
struct TriIn { float3 o, d; float lo, t; float2 uv; uint prim, geo; };
template <typename P> static bool triangle_check(TriIn x, constant World &w, uint kid, P pay, uint sum) {
  device const packed_float3 *v = w.v + w.geo[kid * 8 + x.geo].x + x.prim * 3; const float3 a = v[0], b = v[1], c = v[2]; const float3 at = x.o + x.d * x.t, want = a * (1 - x.uv.x - x.uv.y) + b * x.uv.x + c * x.uv.y;
  if (!NEAR(at, want, 2e-3f * (1 + abs(want)))) pay->bad |= 1; if (x.lo != pay->ray->lo) pay->bad |= 2; if (!(x.t > x.lo)) pay->bad |= 4; if (pay->accept == 0) pay->least = min(pay->least, min3(x.uv.x, x.uv.y, 1 - x.uv.x - x.uv.y));
  pay->calls++; pay->sum += sum; return pay->accept == 1 || (pay->accept == 2 && x.prim % 3 != 0); }
template <typename P> static bool box_check(TriIn x, float hi, constant World &w, uint kid, device const void *data, thread float &t, P pay, uint sum) {
  const uint2 g = w.geo[kid * 8 + x.geo]; const FB b = w.b[g.y + x.prim]; if (x.lo != pay->ray->lo) pay->bad |= 2; if (hi > pay->ray->hi) pay->bad |= 8;
  if (g.x == 1 ? !data || *(device const uint *)data != x.prim * 65537u + x.geo : data != nullptr) pay->bad |= 16;
  float least = pay->least; const bool hit = sphere(b, x.o, x.d, x.lo, hi, t, least, pay->accept == 0); pay->least = least; pay->calls++; pay->sum += sum; return hit && (pay->accept == 1 || (pay->accept == 2 && x.prim % 3 != 0)); }
#define TRI(NAME, MIX, ...) [[intersection(triangle, ITAG __VA_ARGS__)]] FHit NAME(float3 o [[origin]], float3 d [[direction]], float lo [[min_distance]], float t [[distance]], float2 uv [[barycentric_coord]], bool front [[front_facing]], uint prim [[primitive_id]], uint geo [[geometry_id]], IARG \
    uint gto [[geometry_intersection_function_table_offset]], ray_data FPay &pay [[payload]], constant World &w [[buffer(0)]], constant FSet &s [[buffer(1)]], visible_function_table<Mix> mix [[buffer(2)]], device const void *data [[primitive_data]]) { \
    uint sum = mix[MIX](prim, geo) + front + gto * 101 + s.salt; ISET const bool a = triangle_check(TriIn{o, d, lo, t, uv, prim, geo}, w, kid, &pay, sum); if (data) pay.bad |= 32; return {a, s.stop == 0}; }
#define BOX(NAME, MIX, ...) [[intersection(bounding_box, ITAG __VA_ARGS__)]] FBox NAME(float3 o [[origin]], float3 d [[direction]], float lo [[min_distance]], float hi [[max_distance]], uint prim [[primitive_id]], uint geo [[geometry_id]], bool opaque [[opaque]], IARG \
    uint gto [[geometry_intersection_function_table_offset]], ray_data FPay &pay [[payload]], constant World &w [[buffer(0)]], constant FSet &s [[buffer(1)]], visible_function_table<Mix> mix [[buffer(2)]], device const void *data [[primitive_data]]) { \
    uint sum = mix[MIX](prim, geo) + opaque * 5 + gto * 101 + s.salt; ISET float t = 0; const bool a = box_check(TriIn{o, d, lo, 0, 0, prim, geo}, hi, w, kid, data, t, &pay, sum); return {a, s.stop == 0, t}; }
TRI(tri_a, 0, triangle_data) TRI(tri_b, 1, triangle_data) BOX(box_a, 0, triangle_data) BOX(box_b, 1, triangle_data)
#if INST
TRI(tri_x, 0, triangle_data, extended_limits) BOX(box_x, 1, triangle_data, extended_limits)
// With world space data: the ray and the matrices, against the ray that was sent.
#define WORLD float3 wo [[world_space_origin]], float3 wd [[world_space_direction]], float4x3 m [[object_to_world_transform]], float4x3 n [[world_to_object_transform]]
static uint world_check(float3 o, float3 d, float3 wo, float3 wd, float4x3 m, float4x3 n, device const TRay *r) { uint bad = 0; const float3 ro = r->o, rd = r->d; if (!NEAR(wo, ro, 1e-4f * (1 + abs(ro)))) bad |= 64; if (!NEAR(wd, rd, 1e-4f * (abs(rd) + 1e-3f))) bad |= 128;
  if (!NEAR(m * float4(o, 1), ro, 1e-2f)) bad |= 256; if (!NEAR(n * float4(ro, 1), o, 2e-2f * (1 + abs(o)))) bad |= 512; if (!NEAR(m * float4(d, 0), rd, 1e-2f)) bad |= 1024; return bad; }
[[intersection(triangle, instancing, triangle_data, world_space_data)]] bool tri_w(float3 o [[origin]], float3 d [[direction]], WORLD, uint prim [[primitive_id]], uint inst [[instance_id]], ray_data FPay &pay [[payload]]) { pay.bad |= world_check(o, d, wo, wd, m, n, pay.ray); pay.calls++; pay.sum += prim * 77 + inst; return pay.accept == 1 || (pay.accept == 2 && prim % 3 != 0); }
[[intersection(bounding_box, instancing, triangle_data, world_space_data)]] FBox box_w(float3 o [[origin]], float3 d [[direction]], float lo [[min_distance]], float hi [[max_distance]], WORLD, uint prim [[primitive_id]], uint geo [[geometry_id]], uint inst [[instance_id]], ray_data FPay &pay [[payload]], constant World &w [[buffer(0)]]) {
  pay.bad |= world_check(o, d, wo, wd, m, n, pay.ray); const uint2 g = w.geo[w.which[inst] * 8 + geo]; float t = 0, least = pay.least; const bool hit = sphere(w.b[g.y + prim], o, d, lo, hi, t, least, pay.accept == 0); pay.least = least; pay.calls++; pay.sum += prim * 78 + inst; return {hit && (pay.accept == 1 || (pay.accept == 2 && prim % 3 != 0)), true, t}; }
#else
// No tags and no payload.
[[intersection(triangle)]] bool tri_n(uint prim [[primitive_id]], constant FSet &s [[buffer(1)]]) { return prim % 3 != s.salt % 3; }
[[intersection(bounding_box)]] FBox box_n(float3 o [[origin]], float3 d [[direction]], float lo [[min_distance]], float hi [[max_distance]], uint prim [[primitive_id]], uint geo [[geometry_id]], constant World &w [[buffer(0)]]) { float t = 0, least = 1; const bool hit = sphere(w.b[w.geo[geo].y + prim], o, d, lo, hi, t, least, false); return {hit, true, t}; }
#endif
#if INST
#define RKID(h) w.which[h.instance_id]
#else
#define RKID(h) 0u
#endif
#define SETUP(Z) Z.set_triangle_cull_mode(triangle_cull_mode(p.tcull)); Z.set_geometry_cull_mode(geometry_cull_mode(p.ccw >> 16)); Z.set_opacity_cull_mode(opacity_cull_mode(p.ocull)); Z.force_opacity(forced_opacity(p.force)); Z.assume_geometry_type(GEO(p)); Z.set_triangle_front_facing_winding(p.ccw & 1 ? winding::counterclockwise : winding::clockwise); Z.accept_any_intersection(p.any != 0);
#define FKERNEL(NAME, ...) kernel void NAME(AST as [[buffer(0)]], device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], constant World &w [[buffer(4)]], TABLE(__VA_ARGS__) table [[buffer(5)]], uint i [[thread_position_in_grid]])
#define FSTART TOut o = {}; o.least = 1; const TRay r = rays[i]; const ray q(r.o, r.d, r.lo, r.hi); FPay pay = {0, 0, 0, 1, rays + i, p.policy};
#define FEND o.type = uint(h.type); o.t = h.distance; if (o.type) { o.prim = h.primitive_id; o.geo = h.geometry_id; if (h.type == intersection_type::triangle) { o.front = h.triangle_front_facing; o.u = h.triangle_barycentric_coord.x; o.v = h.triangle_barycentric_coord.y; } const uint2 g = w.geo[RKID(h) * 8 + o.geo]; if (h.primitive_data ? o.type != 2 || g.x != 1 || *(device const uint *)h.primitive_data != o.prim * 65537u + o.geo : o.type == 2 && g.x == 1) pay.bad |= 2048; } o.cand = pay.calls; o.sum = pay.sum; if (p.policy) o.cand = o.sum = 0; o.bad = pay.bad; o.least = pay.least;
#if INST
FKERNEL(table_plain, triangle_data) { FSTART intersector<instancing, triangle_data> z; SETUP(z) auto h = z.intersect(q, as, p.mask, table, pay); FEND if (o.type) { o.inst = h.instance_id; o.user = h.user_instance_id; } out[i] = o; }
FKERNEL(table_limits, triangle_data, extended_limits) { FSTART intersector<instancing, triangle_data, extended_limits> z; SETUP(z) auto h = z.intersect(q, as, p.mask, table, pay); FEND if (o.type) { o.inst = h.instance_id; o.user = h.user_instance_id; } out[i] = o; }
FKERNEL(table_world, triangle_data, world_space_data) { FSTART intersector<instancing, triangle_data, world_space_data> z; SETUP(z) auto h = z.intersect(q, as, p.mask, table, pay); FEND if (o.type) { o.inst = h.instance_id; o.user = h.user_instance_id; for (uint k = 0; k < 12; ++k) { o.m[k] = h.object_to_world_transform[k / 3][k % 3]; o.m[12 + k] = h.world_to_object_transform[k / 3][k % 3]; } } out[i] = o; }
#else
FKERNEL(table_plain, triangle_data) { FSTART intersector<triangle_data> z; SETUP(z) auto h = z.intersect(q, as, table, pay); FEND out[i] = o; }
kernel void table_bare(AST as [[buffer(0)]], device const TRay *rays [[buffer(1)]], constant TPar &p [[buffer(2)]], device TOut *out [[buffer(3)]], intersection_function_table<> table [[buffer(5)]], uint i [[thread_position_in_grid]]) {
  TOut o = {}; o.least = 1; const TRay r = rays[i]; intersector<> z; SETUP(z) auto h = z.intersect(ray(r.o, r.d, r.lo, r.hi), as, table); o.type = uint(h.type); o.t = h.distance; if (o.type) { o.prim = h.primitive_id; o.geo = h.geometry_id; } out[i] = o; }
#endif
