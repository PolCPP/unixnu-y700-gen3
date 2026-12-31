// SPDX-License-Identifier: MIT
// enc.mm - argument encoders made from functions: length and alignment for many ways to declare an argument buffer. The right answers come from an Apple M3.
//   ./enc                exit code 0 if all are as on the M3
//   ./enc -p FUNCTION N  prints one, to make the list on the M3
#import <Metal/Metal.h>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
static const char *kSource = R"(#include <metal_stdlib>
using namespace metal;
#if __METAL_VERSION__ >= 310
using namespace raytracing;
#endif
struct Plain { float4 a; float3x3 m; uint n[4]; };
struct Tex { texture2d<float> t; sampler s; };
struct Ids { texture2d<float> t [[id(3)]]; sampler s [[id(5)]]; constant Plain *p [[id(7)]]; };
struct TexArr { array<texture2d<float>, 64> t; };
struct TexC { texture2d<float> t[16]; sampler s[4]; };
struct Ptrs { device uint4 *a; constant Plain *b; const device float *c[8]; };
struct Mixed { float4 k; texture2d<float> t; uint n; device uint *d; half3 h; bool f; };
struct Nested { Tex a; Tex b[3]; constant Tex *c; };
struct Deep { constant Ptrs *p; constant Nested *n[2]; };
struct Rw { texture2d<float, access::read_write> t; texture3d<uint, access::write> v; depth2d<float> d; texturecube_array<half> c; texture_buffer<float> b; };
struct Raw { ulong a; packed_float3 p; ushort2 q; };
struct Accel { instance_acceleration_structure s; device uint *d; primitive_acceleration_structure p; };
struct AccelArr { array<primitive_acceleration_structure, 8> s; };
struct One { texture2d<float> t; };
struct Icb { command_buffer c; };
struct Pso { render_pipeline_state p; compute_pipeline_state c; };
struct Tables { intersection_function_table<triangle_data, instancing> i; visible_function_table<float(float)> v; };
struct Empty { };
struct Vec { device float *p; vec<float, 3> v; float2x4 m; atomic_uint a; };
struct ArrW { array<texture2d<float>, 32> a; }; struct SmpW { array<sampler, 4> s; }; struct Smp { sampler s; }; struct InstW { instance_acceleration_structure s; }; struct PrimW { primitive_acceleration_structure s; }; struct UP { device uint *a; }; struct UPs { array<device uint *, 16> a; };
constant bool on [[function_constant(0)]];
struct V { float4 p [[position]]; float2 c; uint i [[flat]]; };
fragment float4 f0(V v [[stage_in]], constant Plain &p [[buffer(0)]], constant Tex &t [[buffer(1)]], constant Ids &ii [[buffer(2)]], constant TexArr &a [[buffer(3)]], constant TexC &c [[buffer(4)]], constant Ptrs &q [[buffer(5)]], constant Mixed &m [[buffer(6)]], constant Nested &n [[buffer(7)]], constant Deep &d [[buffer(8)]])
{ return p.a + t.t.sample(t.s, v.c) + ii.t.sample(ii.s, v.c) + a.t[v.i].sample(t.s, v.c) + c.t[v.i].sample(c.s[1], v.c) + float4(q.a[0]) + m.k + n.b[1].t.sample(t.s, v.c) + d.p->c[1][0] + m.d[0]; }
fragment float4 f1(V v [[stage_in]], constant ArrW &a [[buffer(0)]], constant SmpW &s [[buffer(1)]], constant One *o [[buffer(2)]], const device One *b [[buffer(3)]], constant Smp *x [[buffer(4)]], const device UP *w [[buffer(5)]], const device ArrW *y [[buffer(6)]], const device Tex *z [[buffer(8)]])
{ return a.a[v.i].sample(s.s[0], v.c) + o[v.i].t.sample(s.s[1], v.c) + b[v.i].t.sample(x[1].s, v.c) + w[v.i].a[0] + y[1].a[v.i].sample(s.s[0], v.c) + z[v.i].t.sample(z[2].s, v.c); }
fragment float4 f2(V v [[stage_in]], constant float4 *a [[buffer(0)]], const device float4 *b [[buffer(1)]], constant uint &c [[buffer(2)]], const device uint *d [[buffer(3)]], device Raw *e [[buffer(4)]], constant Tex &unused1 [[buffer(5)]], constant Plain &unused2 [[buffer(6)]], constant Tex &maybe [[buffer(7), function_constant(on)]])
{ float4 r = a[v.i] + b[v.i] + c + d[v.i] + e[0].p.x; if (on) r += maybe.t.sample(maybe.s, v.c); return r; }
struct P1 { float a; }; struct P2 { uint a[3]; }; struct P3 { float3 a; uint b; }; struct P4 { char a; float4 b; }; struct P5 { float a, b, c; }; struct P6 { float4x4 m[2]; float2 k; }; struct P7 { struct { float x; float2 y; } a[2]; uint z; }; struct P8 { float a [[id(3)]]; float b [[id(5)]]; }; struct P9 { half h; };
kernel void p0(constant P1 &a [[buffer(0)]], constant P2 *b [[buffer(1)]], constant P3 &c [[buffer(2)]], const device P4 &d [[buffer(3)]], constant P5 &e [[buffer(4)]], constant P6 &f [[buffer(5)]], constant P7 &g [[buffer(6)]], constant P8 &h [[buffer(7)]], constant P9 &k [[buffer(8)]], device float *o [[buffer(9)]], uint i [[thread_position_in_grid]]) { o[i] = a.a + b[i].a[1] + c.b + d.b.x + e.b + g.a[1].y.x + h.b; }
kernel void k0(constant Rw &r [[buffer(0)]], device Raw *w [[buffer(1)]], constant Vec &v [[buffer(3)]], constant Icb &c [[buffer(4)]], constant Accel &s [[buffer(6)]], constant AccelArr &t [[buffer(7)]], constant Tables &f [[buffer(8)]], constant Pso &p [[buffer(9)]], uint i [[thread_position_in_grid]])
{ r.t.write(r.t.read(uint2(i, 0)), uint2(i, 1)); w[i].a += uint(v.p[0]) + uint(v.m[0].x); render_command cmd(c.c, i); cmd.set_render_pipeline_state(p.p); cmd.draw_primitives(primitive_type::triangle, 0, 3, 1, 0); ray y; y.origin = 0; y.direction = 1; y.min_distance = 0; y.max_distance = 9; intersector<triangle_data, instancing> x; w[i].q.x = ushort(x.intersect(y, s.s, 0xff, f.i).primitive_id); w[i].q.y = is_null_primitive_acceleration_structure(t.s[i]) + ushort(f.v[0](1.0f)); }
kernel void k1(const device InstW *s [[buffer(0)]], constant PrimW &p [[buffer(2)]], constant UPs &a [[buffer(3)]], const device Ptrs *q [[buffer(4)]], device uint *o [[buffer(1)]], constant Nested *n [[buffer(5)]], device Deep *d [[buffer(6)]], uint i [[thread_position_in_grid]])
{ o[i] = is_null_instance_acceleration_structure(s[i].s) + is_null_primitive_acceleration_structure(p.s) + a.a[i][0] + q[i].a[0].x + n[i].a.t.get_width() + d[i].p->a[0].x; }
)";
struct Right { int first, second; std::string where; }; // length, alignment, and for plain structs INDEX:PLACE of constantDataAtIndex, as an M3 says
static const std::map<std::string, Right> kRight = {
#include "enc_m3.inc"
};
int main(int argc, char **argv) { @autoreleasepool { const bool print = argc > 1 && !strcmp(argv[1], "-p"); const char *only = argc > 3 ? argv[2] : nullptr; const int index = argc > 3 ? atoi(argv[3]) : 0; /* an index that is no argument buffer ends the program on a Mac */ id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); if (!dev) return 3; NSError *e = nil; MTLCompileOptions *co = [MTLCompileOptions new]; co.languageVersion = MTLLanguageVersion3_1; id<MTLLibrary> lib = [dev newLibraryWithSource:@(kSource) options:co error:&e];
    if (!lib) { printf("BUILD %.900s\n", e.localizedDescription.UTF8String); return 3; } int bad = 0, all = 0;
    for (const char *f : {"f0", "f1", "f2", "f2on", "k0", "k1", "p0"}) { MTLFunctionConstantValues *v = [MTLFunctionConstantValues new]; bool on = strstr(f, "on") != nullptr; [v setConstantValue:&on type:MTLDataTypeBool atIndex:0]; NSString *name = [@(f) substringToIndex:2]; id<MTLFunction> fn = f[1] == '2' ? [lib newFunctionWithName:name constantValues:v error:&e] : [lib newFunctionWithName:name]; if (!fn) { printf("FUNCTION %s: %s\n", f, e.localizedDescription.UTF8String); bad++; continue; }
        for (int i = 0; i < 10; i++) { if (only && (strcmp(f, only) || i != index)) continue; if (!only && !print && !kRight.count(std::string(f) + "/" + std::to_string(i))) continue; int len = -1, al = 0; std::string where; @try { id<MTLArgumentEncoder> x = [fn newArgumentEncoderWithBufferIndex:i]; if (x) { len = (int)x.encodedLength; al = (int)x.alignment; if (f[0] == 'p' && i < 9 && i != 2) { /* 2: which of the members with index 0 counts there follows no rule on the M3 */ id<MTLBuffer> b = [dev newBufferWithLength:4096 options:0]; [x setArgumentBuffer:b offset:0]; for (int j : {0, 1, 2, 3, 5}) if (i == 7 ? j == 3 || j == 5 : j < (i == 1 ? 3 : i == 5 || i == 6 ? 2 : 1)) { char *q = (char *)[x constantDataAtIndex:j]; where += " " + std::to_string(j) + ":" + (q ? std::to_string(q - (char *)b.contents) : "none"); } } } } @catch (NSException *n) { len = -2; }
            const std::string key = std::string(f) + "/" + std::to_string(i); if (print) { printf("{\"%s\", {%d, %d, \"%s\"}},\n", key.c_str(), len, al, where.c_str()); continue; } auto r = kRight.find(key); if (r == kRight.end()) continue; all++; const bool ok = r->second.first == len && (len < 0 || r->second.second == al) && where == r->second.where; bad += !ok; if (!ok) printf("%s: length %d alignment %d, right %d, %d; places%s, right%s\n", key.c_str(), len, al, r->second.first, r->second.second, where.c_str(), r->second.where.c_str()); } }
    if (!print) printf("RESULT %s: %d of %d wrong\n", bad ? "WRONG" : "ok", bad, all); return bad ? 1 : 0; } }
