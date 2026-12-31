// rttest.m - one fixed scene (330 triangles in two geometries, two instances, the second mirrored), four ways to trace it:
//   cpu    every triangle tested in double precision: the truth, independent of any graphics driver
//   own    our own box tree and traversal in a plain compute shader: needs no ray tracing support at all
//   query  intersection_query        (needs ray tracing)
//   inter  intersector<>             (needs ray tracing)
// Three sets of rays: primary (directions not of length 1), mask (only the first instance visible), shadow (any hit, towards a light).
// Build: clang -O2 -fobjc-arc rttest.m -o rttest -framework Metal -framework Foundation
// Use:   ./rttest [-save FILE] [-ref FILE] [-force]      -force: try ray tracing although the device says it has none
//        RT_DUMP=DIR writes the shader sources there.
// Ends with 0 all right, 1 differences, 2 the device lacks ray tracing (what could run was right), 3 no device or bad use.
#import <Metal/Metal.h>
#include <math.h>
#include <simd/simd.h>
typedef struct { float t; unsigned prim, inst, geo; float u, v; unsigned type, front; } R;          // 32 bytes, also in the shaders
typedef struct { float lo[3]; unsigned a; float hi[3]; unsigned n; } Node;                          // n = 0: children a, a+1; else n triangles from a
typedef struct { float o2w[12], w2o[12]; unsigned mask, pad[3]; } Inst;                             // rows of 3x4 matrices
enum { W = 96, H = 64, N = W * H, SETS = 3, MU = 16, MV = 10, NG0 = MU * MV * 2, NG1 = 10, NT = NG0 + NG1 };
static const char *setName[SETS] = {"primary", "mask", "shadow"};
static float vtx[NT * 3][3]; static unsigned order[NT]; static Node node[NT * 2]; static int nodes = 1; static Inst inst[2];
static id<MTLDevice> dev; static id<MTLCommandQueue> que;

// ---- scene
static void tri(int i, const float *a, const float *b, const float *c) { memcpy(vtx[i * 3], a, 12); memcpy(vtx[i * 3 + 1], b, 12); memcpy(vtx[i * 3 + 2], c, 12); }
static void ring(int i, int j, float *p) { double a = 2 * M_PI * (i % MU) / MU + 0.1, b = 2 * M_PI * (j % MV) / MV + 0.05, r = 0.36 + 0.05 * sin(3 * a);
  p[0] = (1 + r * cos(b)) * cos(a); p[1] = (1 + r * cos(b)) * sin(a); p[2] = r * sin(b); }
static void scene(void) { int k = 0; for (int i = 0; i < MU; i++) for (int j = 0; j < MV; j++) { float p[4][3]; ring(i, j, p[0]); ring(i + 1, j, p[1]); ring(i + 1, j + 1, p[2]); ring(i, j + 1, p[3]); tri(k++, p[0], p[1], p[2]); tri(k++, p[0], p[2], p[3]); }
  // second geometry: an open box (five sides) inside the ring
  static const int q[5][4] = {{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4}};
  for (int s = 0; s < 5; s++) { float p[4][3]; for (int c = 0; c < 4; c++) { int m = q[s][c]; p[c][0] = (m & 1 ? 0.31f : -0.29f); p[c][1] = (m & 2 ? 0.27f : -0.33f); p[c][2] = (m & 4 ? 0.45f : -0.41f); } tri(k++, p[0], p[1], p[2]); tri(k++, p[0], p[2], p[3]); }
  for (int n = 0; n < 2; n++) { double a = n ? -0.7 : 0.5, b = n ? 0.9 : -0.35, s[3] = {n ? -0.9 : 1.0, n ? 0.7 : 1.1, n ? 0.8 : 1.0}, T[3] = {n ? 1.25 : -1.2, n ? 0.35 : -0.15, n ? -0.6 : 0.0};
    simd_double3x3 rz = {{{cos(a), sin(a), 0}, {-sin(a), cos(a), 0}, {0, 0, 1}}}, rx = {{{1, 0, 0}, {0, cos(b), sin(b)}, {0, -sin(b), cos(b)}}}; simd_double3x3 m = simd_mul(rx, rz);
    for (int c = 0; c < 3; c++) m.columns[c] *= s[c]; simd_double3x3 v = simd_inverse(m); simd_double3 t = {T[0], T[1], T[2]}, it = -simd_mul(v, t);
    for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) { inst[n].o2w[r * 4 + c] = c < 3 ? m.columns[c][r] : t[r]; inst[n].w2o[r * 4 + c] = c < 3 ? v.columns[c][r] : it[r]; }
    inst[n].mask = 1u << n; } }
static int axisNow; static int byMiddle(const void *a, const void *b) { float x = 0, y = 0; for (int c = 0; c < 3; c++) { x += vtx[*(unsigned *)a * 3 + c][axisNow]; y += vtx[*(unsigned *)b * 3 + c][axisNow]; } return x < y ? -1 : x > y; }
static void tree(int me, int from, int n) { Node *d = &node[me]; for (int k = 0; k < 3; k++) { d->lo[k] = INFINITY; d->hi[k] = -INFINITY; for (int i = from; i < from + n; i++) for (int c = 0; c < 3; c++) { float x = vtx[order[i] * 3 + c][k]; d->lo[k] = fminf(d->lo[k], x); d->hi[k] = fmaxf(d->hi[k], x); } }
  if (n <= 2) { d->a = from; d->n = n; return; } axisNow = 0; for (int k = 1; k < 3; k++) if (d->hi[k] - d->lo[k] > d->hi[axisNow] - d->lo[axisNow]) axisNow = k;
  qsort(order + from, n, 4, byMiddle); int kids = nodes; nodes += 2; d->a = kids; d->n = 0; tree(kids, from, n / 2); tree(kids + 1, from + n / 2, n - n / 2); }

// ---- the truth. Front side: measured on an Apple M3, clockwise seen from the ray, judged before the instance's transform (a mirrored instance does not swap it)
static R exact(const double *o, const double *d, double lo, double hi, unsigned mask, int any) { R r = {INFINITY}; double best = hi;
  for (int n = 0; n < 2; n++) if (inst[n].mask & mask) { double q[3], e[3]; for (int k = 0; k < 3; k++) { const float *m = inst[n].w2o + k * 4; q[k] = m[0] * o[0] + m[1] * o[1] + m[2] * o[2] + m[3]; e[k] = m[0] * d[0] + m[1] * d[1] + m[2] * d[2]; }
    simd_double3 O = {q[0], q[1], q[2]}, D = {e[0], e[1], e[2]};
    for (int i = 0; i < NT; i++) { simd_double3 a = {vtx[i*3][0], vtx[i*3][1], vtx[i*3][2]}, b = {vtx[i*3+1][0], vtx[i*3+1][1], vtx[i*3+1][2]}, c = {vtx[i*3+2][0], vtx[i*3+2][1], vtx[i*3+2][2]};
      simd_double3 x = b - a, y = c - a, p = simd_cross(D, y); double det = simd_dot(x, p); if (det == 0) continue; simd_double3 s = O - a; double u = simd_dot(s, p) / det; if (u < 0 || u > 1) continue; simd_double3 z = simd_cross(s, x); double v = simd_dot(D, z) / det; if (v < 0 || u + v > 1) continue;
      double t = simd_dot(y, z) / det; if (t < lo || t > best) continue; best = t; r = (R){t, i < NG0 ? i : i - NG0, n, i >= NG0, u, v, 1, det > 0}; if (any) return r; } }
  return r; }
static const double light[3] = {2.0, 4.0, 5.0};
static void eye(int i, double *o, double *d) { o[0] = 0.1; o[1] = 0.2; o[2] = 6; double s = 1.5; d[0] = ((i % W + 0.5) / W * 2 - 1) * 0.62 * s; d[1] = ((i / W + 0.5) / H * 2 - 1) * 0.42 * s; d[2] = -s; }

// ---- shaders
static NSString *head = @"#include <metal_stdlib>\nusing namespace metal;\nstruct R{float t;uint prim,inst,geo;float2 uv;uint type,front;};\n"
 "static void eye(uint i,thread float3&o,thread float3&d){o=float3(0.1,0.2,6);d=float3(((i%96+0.5f)/96*2-1)*0.62f,((i/96+0.5f)/64*2-1)*0.42f,-1)*1.5f;}\n"
 // the shadow ray starts from the primary hit in the results (already written), a little towards the light
 "static bool shade(device const R*o,uint i,thread float3&p,thread float3&d){if(o[i].type==0)return false;float3 q,e;eye(i,q,e);p=q+e*(o[i].t*0.999f);d=float3(2,4,5)-p;return true;}\n";
static NSString *own = @"struct Node{packed_float3 lo;uint a;packed_float3 hi;uint n;};struct Inst{float4 o2w[3],w2o[3];uint mask,p0,p1,p2;};\n"
 "static R walk(float3 O,float3 D,float lo,float hi,uint mask,bool any,device const Node*nd,device const packed_float3*vt,device const uint*ord,device const Inst*in){R r={INFINITY,0,0,0,float2(0),0,0};\n"
 " for(uint n=0;n<2;n++){if(!(in[n].mask&mask))continue;float3 o,d;for(int k=0;k<3;k++){o[k]=dot(in[n].w2o[k],float4(O,1));d[k]=dot(in[n].w2o[k].xyz,D);}float3 inv=1/d;uint st[32];int sp=0;st[sp++]=0;\n"
 "  while(sp>0){device const Node&b=nd[st[--sp]];float3 x=(float3(b.lo)-o)*inv,y=(float3(b.hi)-o)*inv,mn=min(x,y),mx=max(x,y);float t0=max(max3(mn.x,mn.y,mn.z),lo),t1=min(min3(mx.x,mx.y,mx.z)*1.0000004f,hi);if(!(t0<=t1))continue;\n"
 "   if(b.n==0){st[sp++]=b.a;st[sp++]=b.a+1;continue;}\n"
 "   for(uint j=b.a;j<b.a+b.n;j++){uint i=ord[j];float3 a=vt[i*3],e1=float3(vt[i*3+1])-a,e2=float3(vt[i*3+2])-a,p=cross(d,e2);float det=dot(e1,p);if(det==0)continue;float q=1/det;float3 s=o-a;float u=dot(s,p)*q;if(!(u>=0&&u<=1))continue;float3 z=cross(s,e1);float v=dot(d,z)*q;if(!(v>=0&&u+v<=1))continue;float t=dot(e2,z)*q;\n"
 "    if(!(t>=lo&&t<=hi))continue;hi=t;bool g=i>=320;r=R{t,g?i-320:i,n,uint(g),float2(u,v),1,uint(det>0)};if(any)return r;}}}\n return r;}\n"
 "kernel void own(device R*o[[buffer(0)]],device const Node*nd[[buffer(1)]],device const packed_float3*vt[[buffer(2)]],device const uint*ord[[buffer(3)]],device const Inst*in[[buffer(4)]],constant uint&set[[buffer(5)]],uint i[[thread_position_in_grid]]){\n"
 " float3 p,d;R r={INFINITY,0,0,0,float2(0),0,0};if(set<2){eye(i,p,d);r=walk(p,d,0,INFINITY,set?1:~0u,false,nd,vt,ord,in);}else if(shade(o,i,p,d))r=walk(p,d,0,1,~0u,true,nd,vt,ord,in);o[set*6144+i]=r;}\n";
static NSString *hard = @"#include <metal_raytracing>\nusing namespace raytracing;\n"
 "kernel void query(device R*o[[buffer(0)]],instance_acceleration_structure as[[buffer(1)]],constant uint&set[[buffer(5)]],uint i[[thread_position_in_grid]]){\n"
 " float3 p,d;R r={INFINITY,0,0,0,float2(0),0,0};bool go=true;if(set<2)eye(i,p,d);else go=shade(o,i,p,d);\n"
 " if(go){intersection_params ip;ip.assume_geometry_type(geometry_type::triangle);ip.force_opacity(forced_opacity::opaque);ip.accept_any_intersection(set==2);intersection_query<triangle_data,instancing> q;q.reset(ray(p,d,0,set==2?1.0f:INFINITY),as,set==1?1u:~0u,ip);while(q.next()){}\n"
 "  if(q.get_committed_intersection_type()==intersection_type::triangle)r=R{q.get_committed_distance(),q.get_committed_primitive_id(),q.get_committed_instance_id(),q.get_committed_geometry_id(),q.get_committed_triangle_barycentric_coord(),1,uint(q.is_committed_triangle_front_facing())};}\n"
 " o[set*6144+i]=r;}\n"
 "kernel void inter(device R*o[[buffer(0)]],instance_acceleration_structure as[[buffer(1)]],constant uint&set[[buffer(5)]],uint i[[thread_position_in_grid]]){\n"
 " float3 p,d;R r={INFINITY,0,0,0,float2(0),0,0};bool go=true;if(set<2)eye(i,p,d);else go=shade(o,i,p,d);\n"
 " if(go){intersector<triangle_data,instancing> t;t.assume_geometry_type(geometry_type::triangle);t.force_opacity(forced_opacity::opaque);t.accept_any_intersection(set==2);auto h=t.intersect(ray(p,d,0,set==2?1.0f:INFINITY),as,set==1?1u:~0u);\n"
 "  if(h.type==intersection_type::triangle)r=R{h.distance,h.primitive_id,h.instance_id,h.geometry_id,h.triangle_barycentric_coord,1,uint(h.triangle_front_facing)};}\n"
 " o[set*6144+i]=r;}\n";

static id<MTLComputePipelineState> pso(NSString *src, NSString *name) { const char *dump = getenv("RT_DUMP"); if (dump) [src writeToFile:[NSString stringWithFormat:@"%s/%@.metal", dump, name] atomically:NO encoding:4 error:nil];
  NSError *e = nil; id<MTLLibrary> l = [dev newLibraryWithSource:src options:nil error:&e]; if (!l) { printf("%-6s LACKS: shader does not compile: %.300s\n", name.UTF8String, e.localizedDescription.UTF8String); return nil; }
  id<MTLFunction> f = [l newFunctionWithName:name]; id<MTLComputePipelineState> p = f ? [dev newComputePipelineStateWithFunction:f error:&e] : nil; if (!p) printf("%-6s LACKS: no pipeline: %.300s\n", name.UTF8String, e.localizedDescription.UTF8String); return p; }
static id<MTLBuffer> buf(const void *p, size_t n) { return [dev newBufferWithBytes:p length:n options:0]; }
@protocol Ways - (NSUInteger)nmRayWays; @end // our driver says by which way the rays went
static void way(id<MTLDevice> d, const char *what) { if (![(id)d respondsToSelector:@selector(nmRayWays)]) return; const NSUInteger w = [(id<Ways>)d nmRayWays]; if (w) printf("%-6s went by %s\n", what, w == 1 ? "the chip" : w & 1 ? "the chip, some rays in software" : "software"); }
static int finish(id<MTLCommandBuffer> c, const char *what) { [c commit]; [c waitUntilCompleted]; way(c.device, what); if (c.error) { printf("%-6s FAILED on the GPU: %.300s\n", what, c.error.localizedDescription.UTF8String); return 0; } return 1; }
static int trace(id<MTLComputePipelineState> p, id<MTLBuffer> out, NSArray *bufs, id<MTLAccelerationStructure> as, id<MTLAccelerationStructure> below, const char *what) {
  for (unsigned set = 0; set < SETS; set++) { id<MTLCommandBuffer> c = [que commandBuffer]; id<MTLComputeCommandEncoder> e = [c computeCommandEncoder]; [e setComputePipelineState:p]; [e setBuffer:out offset:0 atIndex:0]; int k = 1; for (id<MTLBuffer> b in bufs) [e setBuffer:b offset:0 atIndex:k++];
    if (as) { [e setAccelerationStructure:as atBufferIndex:1]; [e useResource:below usage:MTLResourceUsageRead]; } [e setBytes:&set length:4 atIndex:5]; [e dispatchThreads:MTLSizeMake(N, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [e endEncoding]; if (!finish(c, what)) return 0; } return 1; }
static id<MTLAccelerationStructure> build(MTLAccelerationStructureDescriptor *d, const char *what) { MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:d];
  if (!z.accelerationStructureSize) { printf("%s structure LACKS: size query says 0\n", what); return nil; } id<MTLAccelerationStructure> a = [dev newAccelerationStructureWithSize:z.accelerationStructureSize]; if (!a) { printf("%s structure LACKS: device returns none\n", what); return nil; }
  id<MTLBuffer> s = [dev newBufferWithLength:MAX(z.buildScratchBufferSize, 16) options:MTLResourceStorageModePrivate]; id<MTLCommandBuffer> c = [que commandBuffer]; id<MTLAccelerationStructureCommandEncoder> e = [c respondsToSelector:@selector(accelerationStructureCommandEncoder)] ? [c accelerationStructureCommandEncoder] : nil;
  if (!e) { printf("%s structure LACKS: no encoder for acceleration structures\n", what); return nil; } [e buildAccelerationStructure:a descriptor:d scratchBuffer:s scratchBufferOffset:0]; [e endEncoding]; if (!finish(c, what)) return nil;
  printf("%s structure built: %lu bytes, scratch %lu\n", what, (unsigned long)z.accelerationStructureSize, (unsigned long)z.buildScratchBufferSize); return a; }

// ---- comparing: a ray that passes an edge or a corner may name the neighbour, and a grazing ray may just miss; counted apart, at most 1 in 200
static int near0(const R *r) { return r->u < 2e-3f || r->v < 2e-3f || r->u + r->v > 1 - 2e-3f; }
static int compare(const R *a, const R *b, const char *what, const char *with) { int all = 0; for (int s = 0; s < SETS; s++) { int wrong = 0, edge = 0, hits = 0; float dt = 0, duv = 0; int first = -1;
    for (int i = s * N; i < s * N + N; i++) { const R *x = a + i, *y = b + i; hits += y->type != 0; int bad = 0;
      if (x->type != y->type) { if (s == 2) edge++; else if (near0(x->type ? x : y)) edge++; else bad = 1; }
      else if (x->type && s < 2) { float e = fabsf(x->t - y->t) / y->t; if (x->prim != y->prim || x->inst != y->inst || x->geo != y->geo) { if (near0(x) && near0(y)) edge++; else bad = 1; } else { if (!(e < 1e-4f) || x->front != y->front) bad = 1; else dt = fmaxf(dt, e); float m = fmaxf(fabsf(x->u - y->u), fabsf(x->v - y->v)); if (!(m < 5e-3f)) bad = 1; else duv = fmaxf(duv, m); } }
      if (bad && first < 0) first = i; wrong += bad; }
    if (edge > N / 200) wrong += edge; all += wrong; printf("%-6s against %-4s %-8s %s  %d wrong, %d at edges, %d hits of %d, distance off by %.1e, place by %.1e\n", what, with, setName[s], wrong ? "WRONG" : "ok   ", wrong, edge, hits, N, dt, duv);
    if (first >= 0) { const R *x = a + first, *y = b + first; printf("   first: ray %d  type %u prim %u inst %u geo %u t %.6g uv %.4f %.4f front %u  should be  type %u prim %u inst %u geo %u t %.6g uv %.4f %.4f front %u\n", first - s * N, x->type, x->prim, x->inst, x->geo, x->t, x->u, x->v, x->front, y->type, y->prim, y->inst, y->geo, y->t, y->u, y->v, y->front); } }
  return all; }
// checksum: names only for hits clear of edges, distance as a rounded mean; an aid for the eye, compare() decides
static void sum(const R *r, const char *what) { printf("%-6s", what); for (int s = 0; s < SETS; s++) { unsigned h = 2166136261u; int n = 0; double t = 0; for (int i = s * N; i < s * N + N; i++) if (r[i].type) { n++; if (s == 2) continue; t += r[i].t; if (r[i].u > .02f && r[i].v > .02f && r[i].u + r[i].v < .98f) h = (h ^ (r[i].prim | r[i].inst << 16 | r[i].geo << 20 | r[i].front << 24 | (unsigned)(i - s * N) << 25)) * 16777619u; }
    printf("  %s %d hits", setName[s], n); if (s < 2) { int f = 0; for (int i = s * N; i < s * N + N; i++) f += r[i].type && r[i].front; printf(" (%d front) mean %.3f sum %08x", f, n ? t / n : 0, h); } } printf("\n"); }

int main(int c, char **v) { @autoreleasepool { setvbuf(stdout, 0, _IOLBF, 0); const char *save = 0, *ref = 0; int force = 0; for (int i = 1; i < c; i++) if (!strcmp(v[i], "-save") && i + 1 < c) save = v[++i]; else if (!strcmp(v[i], "-ref") && i + 1 < c) ref = v[++i]; else if (!strcmp(v[i], "-force")) force = 1; else { printf("use: rttest [-save FILE] [-ref FILE] [-force]\n"); return 3; }
  dev = MTLCreateSystemDefaultDevice(); que = [dev newCommandQueue]; if (!que) { puts("LACKS: no Metal device"); return 3; }
  int rt = dev.supportsRaytracing; printf("%s: ray tracing %s, from render stages %s, motion %s, function pointers %s, families Apple6 %d Apple9 %d Metal3 %d Metal4 %d\n", dev.name.UTF8String, rt ? "yes" : "NO", dev.supportsRaytracingFromRender ? "yes" : "NO", dev.supportsPrimitiveMotionBlur ? "yes" : "NO", dev.supportsFunctionPointers ? "yes" : "NO", [dev supportsFamily:MTLGPUFamilyApple6], [dev supportsFamily:MTLGPUFamilyApple9], [dev supportsFamily:MTLGPUFamilyMetal3], [dev supportsFamily:(MTLGPUFamily)5002]);
  scene(); for (int i = 0; i < NT; i++) order[i] = i; tree(0, 0, NT); size_t bytes = sizeof(R) * N * SETS; int bad = 0, lacks = 0;
  R *cpu = calloc(1, bytes); for (int i = 0; i < N; i++) { double o[3], d[3]; eye(i, o, d); cpu[i] = exact(o, d, 0, INFINITY, ~0u, 0); cpu[N + i] = exact(o, d, 0, INFINITY, 1, 0); cpu[2 * N + i].t = INFINITY; if (cpu[i].type) { double p[3], l[3]; for (int k = 0; k < 3; k++) { p[k] = o[k] + d[k] * cpu[i].t * 0.999; l[k] = light[k] - p[k]; } cpu[2 * N + i] = exact(p, l, 0, 1, ~0u, 1); } }
  sum(cpu, "cpu"); id<MTLBuffer> out = [dev newBufferWithLength:bytes options:0]; R *r = out.contents; R *old = 0;
  if (ref) { NSData *d = [NSData dataWithContentsOfFile:@(ref)]; if (d.length != bytes) { printf("reference file %s missing or of the wrong size\n", ref); return 3; } old = malloc(bytes); memcpy(old, d.bytes, bytes); sum(old, "file"); }
  id<MTLComputePipelineState> p = pso([head stringByAppendingString:own], @"own"); if (!p) lacks = 1; else { memset(r, 0, bytes); if (!trace(p, out, @[buf(node, sizeof(Node) * nodes), buf(vtx, sizeof vtx), buf(order, sizeof order), buf(inst, sizeof inst)], nil, nil, "own")) bad++; else { sum(r, "own"); bad += compare(r, cpu, "own", "cpu"); if (old) bad += compare(r, old, "own", "file"); } }
  if (!rt && !force) { puts("LACKS: this device reports no ray tracing; query and inter skipped (-force tries anyway)"); lacks = 1; }
  else @try {
    MTLAccelerationStructureTriangleGeometryDescriptor *g[2]; id<MTLBuffer> vb = buf(vtx, sizeof vtx); for (int k = 0; k < 2; k++) { g[k] = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; g[k].vertexBuffer = vb; g[k].vertexBufferOffset = k ? NG0 * 36 : 0; g[k].vertexStride = 12; g[k].vertexFormat = MTLAttributeFormatFloat3; g[k].triangleCount = k ? NG1 : NG0; g[k].opaque = YES; }
    MTLPrimitiveAccelerationStructureDescriptor *pd = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; pd.geometryDescriptors = @[g[0], g[1]]; id<MTLAccelerationStructure> low = build(pd, "triangle"), top = nil;
    if (low) { MTLAccelerationStructureInstanceDescriptor di[2]; memset(di, 0, sizeof di); for (int n = 0; n < 2; n++) { for (int col = 0; col < 4; col++) for (int row = 0; row < 3; row++) di[n].transformationMatrix.columns[col].elements[row] = inst[n].o2w[row * 4 + col]; di[n].mask = inst[n].mask; di[n].options = MTLAccelerationStructureInstanceOptionOpaque; }
      MTLInstanceAccelerationStructureDescriptor *id_ = [MTLInstanceAccelerationStructureDescriptor descriptor]; id_.instancedAccelerationStructures = @[low]; id_.instanceCount = 2; id_.instanceDescriptorBuffer = buf(di, sizeof di); top = build(id_, "instance"); }
    if (!top) lacks = 1; else for (NSString *n in @[@"query", @"inter"]) { p = pso([head stringByAppendingString:hard], n); if (!p) { lacks = 1; continue; } memset(r, 0, bytes); const char *w = n.UTF8String; if (!trace(p, out, nil, top, low, w)) { bad++; continue; } sum(r, w); bad += compare(r, cpu, w, "cpu"); if (old) bad += compare(r, old, w, "file"); if (save && [n isEqual:@"inter"] && !bad) printf("reference %s\n", [[NSData dataWithBytes:r length:bytes] writeToFile:@(save) atomically:YES] ? "written" : "NOT written"); }
  } @catch (NSException *e) { printf("LACKS: %s\n", e.reason.UTF8String); lacks = 1; }
  printf("RESULT: %s%s\n", bad ? "DIFFERENCES" : "all that ran is right", lacks ? "; ray tracing is missing or incomplete" : ""); return bad ? 1 : lacks ? 2 : 0; } }
