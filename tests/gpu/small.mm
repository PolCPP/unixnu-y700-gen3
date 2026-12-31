// SPDX-License-Identifier: MIT
// small.mm - the small Metal features added by patch 0026: bfloat, barycentric coordinates, interpolate_at_*, get_sample_position.
// Each answer is calculated on the processor; no reference file, no window. The same program runs on a Mac and on the tablet.
//   ./small [-v] [bfloat|bary|places|each]      RESULT line at the end, exit code 0 if nothing is wrong
#import <Metal/Metal.h>
#include <math.h>
#include <string.h>
#include <vector>
#include <string>
typedef uint32_t U; typedef uint16_t H;
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static int bad, runs; static bool verbose;
static void say(const char *name, long wrong, long of, const char *more = "") { runs++; if (wrong || !of) bad++; printf("%-58s %s %ld of %ld%s%s\n", name, wrong || !of ? "WRONG" : "ok   ", wrong, of, *more ? "  " : "", more); fflush(stdout); }
static id<MTLBuffer> B(size_t n, const void *p = nullptr) { id<MTLBuffer> b = [dev newBufferWithLength:n options:0]; if (p) memcpy(b.contents, p, n); else memset(b.contents, 0, n); return b; }
static id<MTLLibrary> L(const std::string &s, bool fast = true) {
    NSError *e = nil; MTLCompileOptions *o = [MTLCompileOptions new]; o.languageVersion = MTLLanguageVersion3_1; o.mathMode = fast ? MTLMathModeFast : MTLMathModeSafe;
    id<MTLLibrary> l = [dev newLibraryWithSource:@(("#include <metal_stdlib>\nusing namespace metal;\n" + s).c_str()) options:o error:&e];
    if (!l) { bad++; printf("BUILD %.900s\n", e.localizedDescription.UTF8String); } return l; }
static bool done(id<MTLCommandBuffer> cb) { [cb commit]; [cb waitUntilCompleted]; if (cb.error) { bad++; printf("RUN %s\n", cb.error.localizedDescription.UTF8String); return false; } return true; }

// ---------------------------------------------------------------- bfloat
static float widened(H b) { U u = U(b) << 16; float f; memcpy(&f, &u, 4); return f; }
static H narrow(double d) { // to the nearest, ties to even, in one step from the exact value
    if (isnan(d)) return 0x7fc0;
    float f = (float)d; U u; memcpy(&u, &f, 4); U s = u >> 31 << 15; double a = fabs(d);
    if (a > 1e39) return H(s | 0x7f80);
    H lo = H(u >> 16 & 0x7fff); while (lo && widened(lo) > a) lo--; while (lo < 0x7f80 && widened(H(lo + 1)) <= a) lo++; // largest not above
    double l = widened(lo), h = lo + 1 >= 0x7f80 ? 0x1p128 : widened(H(lo + 1)); if (a - l > h - a || (a - l == h - a && (lo & 1))) lo++;
    return H(s | lo); }
static bool tiny(double d) { return d != 0 && fabs(d) < 0x1p-126; } // below the smallest normal number: GPUs may count these as zero
static bool same(H got, H want) { if ((want & 0x7fff) > 0x7f80) return (got & 0x7fff) > 0x7f80; return got == want || (((want & 0x7f80) == 0 && (got & 0x7fff) == 0)); }
static void bfloats() {
    const char *src = R"(
struct S{bfloat a;bfloat3 b;packed_bfloat3 c;bfloat2 d[2];};
#define AT device const bfloat*A[[buffer(0)]],device const bfloat*C[[buffer(1)]],device ushort*O[[buffer(2)]],device const uint2*W[[buffer(3)]],constant bfloat&K[[buffer(4)]],uint i[[thread_position_in_grid]]
#define PUT(k,v) O[(i)*16+(k)]=(v)
kernel void two(AT){bfloat a=A[i],b=C[i];
 PUT(0,as_type<ushort>(bfloat(a+b)));PUT(1,as_type<ushort>(bfloat(a-b)));PUT(2,as_type<ushort>(bfloat(a*b)));PUT(3,as_type<ushort>(bfloat(a/b)));
 PUT(4,(a<b?1:0)|(a<=b?2:0)|(a>b?4:0)|(a>=b?8:0)|(a==b?16:0)|(a!=b?32:0));PUT(5,as_type<ushort>(bfloat(-a)));PUT(6,as_type<ushort>(select(a,b,a>K)));PUT(7,as_type<ushort>(bfloat(a*b+K)));
 bfloat3 v=bfloat3(a,b,K);bfloat3 w=v.zxy*v+v;PUT(8,as_type<ushort>(w.x));PUT(9,as_type<ushort>(w.y));PUT(10,as_type<ushort>(w.z));bfloat z[4]={a,b,K,1.5bf};PUT(11,as_type<ushort>(z[i&3]));
 bfloat s=0;for(uint n=0;n<(i&7);n++)s+=A[(i+n)&65535];PUT(12,as_type<ushort>(s));PUT(13,(isnan(a)?1:0)|(isinf(a)?2:0)|(isfinite(a)?4:0)|(signbit(a)?8:0)|(bool(a)?16:0));}
kernel void conv(AT){float f=as_type<float>(W[i].x);bfloat a=A[i];ulong l=as_type<ulong>(W[i]);
 PUT(0,as_type<ushort>(bfloat(f)));PUT(1,as_type<ushort>(bfloat(int(W[i].x))));PUT(2,as_type<ushort>(bfloat(W[i].x)));PUT(3,as_type<ushort>(bfloat(l)));PUT(4,as_type<ushort>(bfloat(long(l))));PUT(5,as_type<ushort>(bfloat(ushort(W[i].x))));PUT(6,as_type<ushort>(bfloat(short(W[i].x))));PUT(7,as_type<ushort>(bfloat(char(W[i].x))));
 PUT(8,as_type<ushort>(bfloat(as_type<half2>(W[i].x).x)));PUT(9,as_type<ushort>(half(a)));uint g=as_type<uint>(float(a));PUT(10,g);PUT(11,g>>16);float c=clamp(float(a),-30000.0f,30000.0f);bfloat t=bfloat(c);int n=int(t);PUT(12,n);PUT(13,n>>16);PUT(14,ushort(bfloat(fabs(c))));PUT(15,uchar(bfloat(min(fabs(c),255.0f))));}
kernel void mem(device S*s[[buffer(0)]],device bfloat4*B[[buffer(1)]],device ushort*O[[buffer(2)]],uint i[[thread_position_in_grid]],uint l[[thread_index_in_threadgroup]]){threadgroup bfloat t[32];
 S x=s[i];t[l]=x.a;threadgroup_barrier(mem_flags::mem_threadgroup);bfloat other=t[(l+1)&31];s[i].b=bfloat3(x.c);s[i].c=packed_bfloat3(x.b);s[i].a=other;s[i].d[0]=x.d[1].yx;s[i].d[1]=x.d[0].yx;B[i].wz=B[i].xy;bfloat4 y=B[i];y[i&3]=x.a;B[i]=y;}
)";
    id<MTLLibrary> l[2] = {L(src, false), L(src, true)};
    if (!l[0] || !l[1]) return;
    enum { N = 65536 };
    std::vector<H> A(N), C(N); std::vector<U> W(2 * N); U r = 1; auto rnd = [&] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; };
    for (int i = 0; i < N; i++) { A[i] = H(i); U k = rnd(); C[i] = k & 3 ? H((i & 0x7f80) + (int(k >> 8 & 0xfff) - 0x800) & 0x7fff) | H(k >> 31 << 15) : H(k >> 4); }
    for (int i = 0; i < N; i++) { U k = rnd(), m = rnd(); W[2 * i] = i & 1 ? k >> (m & 31) : (k & 0xffff0000) | (0x7ffe + (m & 3)); W[2 * i + 1] = i % 3 ? rnd() >> (rnd() & 31) : 0; if (i % 5 == 0) W[2 * i] = (k & 0x80000000) | (0x47000000 + (k & 0x7fffff)); }
    H K = 0x3fc0; id<MTLBuffer> a = B(N * 2, A.data()), c = B(N * 2, C.data()), w = B(N * 8, W.data()), kb = B(256, &K);
    for (int fast = 0; fast < 2; fast++) for (NSString *fn in @[@"two", @"conv"]) {
        NSError *e = nil; id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:[l[fast] newFunctionWithName:fn] error:&e];
        if (!p) { bad++; printf("PIPELINE %s %.300s\n", fn.UTF8String, e.localizedDescription.UTF8String); continue; }
        id<MTLBuffer> o = B(N * 32); id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> ce = [cb computeCommandEncoder]; [ce setComputePipelineState:p]; int k = 0;
        for (id<MTLBuffer> b in @[a, c, o, w, kb]) [ce setBuffer:b offset:0 atIndex:k++]; [ce dispatchThreads:MTLSizeMake(N, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [ce endEncoding]; if (!done(cb)) continue;
        const H *O = (const H *)o.contents; long wrong[16] = {0}, of[16] = {0}; bool two = [fn isEqual:@"two"];
        for (int i = 0; i < N; i++) {
            const H *g = O + i * 16; double x = widened(A[i]), y = widened(C[i]), z = widened(K); double want[16], once[16]; bool skip[16] = {false}; int is_bits = 0; long bits[16] = {0};
            bool odd = !isfinite(x) || !isfinite(y) || tiny(x) || tiny(y);
            if (two) {
                want[0] = x + y; want[1] = x - y; want[2] = x * y; want[3] = x / y; want[5] = 0; want[6] = 0; want[7] = widened(narrow(x * y)) + z;
                bits[4] = (x < y) | (x <= y) << 1 | (x > y) << 2 | (x >= y) << 3 | (x == y) << 4 | (x != y) << 5; bits[5] = A[i] ^ 0x8000; bits[6] = x > z ? C[i] : A[i]; is_bits = 1 << 4 | 1 << 5 | 1 << 6 | 1 << 11 | 1 << 13;
                want[8] = widened(narrow(z * x)) + x; want[9] = widened(narrow(x * y)) + y; want[10] = widened(narrow(y * z)) + z; const H t[4] = {A[i], C[i], K, 0x3fc0}; bits[11] = t[i & 3];
                double s = 0; for (int n = 0; n < (i & 7); n++) s = widened(narrow(s + widened(A[(i + n) & 65535]))); want[12] = s;
                bits[13] = isnan(x) | isinf(x) << 1 | isfinite(x) << 2 | (A[i] >> 15) << 3 | (x != 0) << 4; want[14] = want[15] = want[4] = want[11] = want[13] = 0; for (int j = 0; j < 16; j++) once[j] = want[j]; once[7] = x * y + z; once[8] = z * x + x; once[9] = x * y + y; once[10] = y * z + z; skip[14] = skip[15] = true;
                for (int j = 0; j < 14; j++) if (j != 5 && j != 11 && odd && (fast || tiny(x) || tiny(y))) skip[j] = true;       // fast math promises nothing there
                if (fast) skip[3] = skip[7] = skip[8] = skip[9] = skip[10] = skip[12] = true;                                    // a reciprocal or one rounding for two is allowed
                for (int j : {0, 1, 2, 3, 7, 8, 9, 10}) if (tiny(want[j]) || tiny(x * y) || tiny(x * z) || tiny(y * z)) skip[j] = true;
                if (fast) for (int j : {0, 1, 2}) if (!isfinite(widened(narrow(want[j])))) skip[j] = true;
                if (!fast && (i & 0x7f80) == 0) skip[12] = true;
            } else {
                U u = W[2 * i]; float f; memcpy(&f, &u, 4); uint64_t q8 = uint64_t(W[2 * i + 1]) << 32 | u; __fp16 h; H hb = H(u); memcpy(&h, &hb, 2);
                want[0] = f; want[1] = int(u); want[2] = u; want[3] = 0; want[4] = 0; want[5] = H(u); want[6] = short(u); want[7] = (signed char)u; want[8] = h; for (int j = 9; j < 16; j++) want[j] = 0;
                auto whole = [&](uint64_t m) { // 64 bits do not fit a double: keep what is lost as an odd last digit
                    int cut = 0; while (m >> cut >= (1ull << 40)) cut++; return ldexp(double(m >> cut | ((m & ((1ull << cut) - 1)) ? 1 : 0)), cut); };
                want[3] = whole(q8); want[4] = int64_t(q8) < 0 ? -whole(0 - q8) : whole(q8); __fp16 hh = (__fp16)(float)x; memcpy(&hb, &hh, 2); bits[9] = hb; U xb = U(A[i]) << 16; bits[10] = xb & 0xffff; bits[11] = xb >> 16;
                double cl = fmin(fmax(x, -30000), 30000); cl = widened(narrow(cl)); int n = int(cl); bits[12] = n & 0xffff; bits[13] = n >> 16 & 0xffff; bits[14] = int(fabs(cl)); bits[15] = int(widened(narrow(fmin(fabs(x), 255)))) & 255; is_bits = 0xfe00;
                if (isnan(x)) for (int j = 9; j < 16; j++) skip[j] = true; if (tiny(x)) skip[9] = skip[10] = skip[11] = true; if (tiny(f)) skip[0] = true; if ((hb & 0x7c00) == 0 && (hb & 0x3ff)) skip[9] = true;
                H us = H(u); if ((us & 0x7c00) == 0 && (us & 0x3ff)) skip[8] = true; if (fast && !isfinite(f)) skip[0] = true; if (fast && !isfinite((float)h)) skip[8] = true; if (fast && !isfinite((float)hh)) skip[9] = true; if (fast && !isfinite(x)) skip[10] = skip[11] = skip[12] = skip[13] = skip[14] = skip[15] = true; if (fabs(x) > 65504 && !isinf(x)) skip[9] = skip[9] || fabs(x) < 65520;
            }
            if (!two) for (int j = 0; j < 16; j++) once[j] = want[j];
            for (int j = 0; j < 16; j++) if (!skip[j]) { of[j]++; bool ok = is_bits >> j & 1 ? g[j] == H(bits[j]) || (two && (j == 5 || j == 6 || j == 11) && same(g[j], H(bits[j]))) : same(g[j], narrow(want[j])) || same(g[j], narrow(once[j])); if (!ok) { if (verbose && wrong[j] < 4) printf("   %s %d: a %04x b %04x w %08x %08x got %04x want %04x (%g)\n", fn.UTF8String, j, A[i], C[i], W[2 * i], W[2 * i + 1], g[j], is_bits >> j & 1 ? H(bits[j]) : narrow(want[j]), want[j]); wrong[j]++; } }
        }
        static const char *n2[] = {"+", "-", "*", "/", "comparisons", "negation", "select", "a*b+c", "vector x", "vector y", "vector z", "own array", "sum in a loop", "isnan, isinf, sign"};
        static const char *nc[] = {"from float", "from int", "from uint", "from ulong", "from long", "from ushort", "from short", "from char", "from half", "to half", "to float, low", "to float, high", "to int, low", "to int, high", "to ushort", "to uchar"};
        for (int j = 0; j < (two ? 14 : 16); j++) if (of[j]) { char s[80]; snprintf(s, 80, "bfloat %s%s", two ? n2[j] : nc[j], fast ? ", fast math" : ""); say(s, wrong[j], of[j]); }
    }
    NSError *e = nil; id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:[l[0] newFunctionWithName:@"mem"] error:&e]; if (!p) { bad++; printf("PIPELINE mem %.300s\n", e.localizedDescription.UTF8String); return; }
    struct S { H a, p0[3], b[4], c[3], p1, d[2][2]; }; static_assert(sizeof(S) == 32); enum { M = 1024 }; std::vector<S> s(M); std::vector<H> v(4 * M);
    for (auto &x : s) { H *h = (H *)&x; for (int j = 0; j < 16; j++) h[j] = H(rnd()); } for (auto &x : v) x = H(rnd());
    id<MTLBuffer> sb = B(M * 32, s.data()), vb = B(M * 8, v.data()), ob = B(64); id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> ce = [cb computeCommandEncoder]; [ce setComputePipelineState:p]; [ce setBuffer:sb offset:0 atIndex:0]; [ce setBuffer:vb offset:0 atIndex:1]; [ce setBuffer:ob offset:0 atIndex:2]; [ce dispatchThreads:MTLSizeMake(M, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)]; [ce endEncoding]; if (!done(cb)) return;
    const S *g = (const S *)sb.contents; const H *gv = (const H *)vb.contents; long wr = 0;
    for (int i = 0; i < M; i++) { const S &x = s[i]; wr += !same(g[i].a, s[(i & ~31) | ((i + 1) & 31)].a); for (int j = 0; j < 3; j++) wr += !same(g[i].b[j], x.c[j]) + !same(g[i].c[j], x.b[j]); for (int j = 0; j < 2; j++) wr += !same(g[i].d[0][j], x.d[1][1 - j]) + !same(g[i].d[1][j], x.d[0][1 - j]);
        H y[4] = {v[4 * i], v[4 * i + 1], v[4 * i + 1], v[4 * i]}; y[i & 3] = x.a; for (int j = 0; j < 4; j++) wr += !same(gv[4 * i + j], y[j]); }
    say("bfloat in structures, packed, vectors, group memory", wr, M * 15);
}

// ---------------------------------------------------------------- pictures
enum { SZ = 128 };
struct Vert { float p[4], c[4], d[4]; };
struct Cell { float b[4], n[4], x[12][4]; U hit, prim, inst, front; };
static const char *kDraw = R"(
struct Vert{float4 p,c,d;};struct Cell{float4 b,n,x[12];uint hit,prim,inst,front;};
struct V{float4 p[[position]];float s[[point_size]];float4 c;float4 d[[center_no_perspective]];float4 same;uint i[[flat]];uint first[[flat]];};
struct P{float4 p[[position]];interpolant<float4,interpolation::perspective> c;interpolant<float4,interpolation::no_perspective> d;float4 same;uint i[[flat]];uint first[[flat]];};
vertex V v(uint i[[vertex_id]],uint n[[instance_id]],const device Vert*A[[buffer(0)]]){V o;o.p=A[i].p;o.p.x+=n*A[i].p.w*0.5f;o.s=9;o.c=A[i].c;o.d=A[i].d;o.same=A[i].c;o.i=n;o.first=i;return o;}
fragment float4 bary(V v[[stage_in]],float3 b[[barycentric_coord]],uint q[[primitive_id]],bool f[[front_facing]],device Cell*O[[buffer(0)]]){uint2 at=uint2(v.p.xy);device Cell&o=O[at.y*128+at.x];o.b=float4(b,1);o.x[0]=v.c;o.x[1]=v.d;o.x[2]=float(v.first);o.prim=q;o.inst=v.i;o.front=f;o.hit++;return float4(b,1);}
struct Q{float4 p[[position]];float3 b[[barycentric_coord,center_no_perspective]];};
fragment float4 only(Q z[[stage_in]],device Cell*O[[buffer(0)]]){uint2 at=uint2(z.p.xy);float3 b=z.b;device Cell&o=O[at.y*128+at.x];o.n=float4(b,1);o.hit++;return float4(b,1);}
fragment float4 onlyc(float3 b[[barycentric_coord]]){return float4(b,1);}
fragment float4 places(P v[[stage_in]],device Cell*O[[buffer(0)]],constant float2&at[[buffer(1)]]){uint2 z=uint2(v.p.xy);device Cell&o=O[z.y*128+z.x];o.x[0]=v.c.interpolate_at_center();o.x[1]=v.d.interpolate_at_center();o.x[2]=v.c.interpolate_at_offset(at);o.x[3]=v.d.interpolate_at_offset(at);
 uint n=get_num_samples();for(uint k=0;k<4;k++){o.x[4+k]=k<n?v.c.interpolate_at_sample(k):0;o.x[8+k]=float4(k<n?get_sample_position(k):0,0,0);}o.b=v.c.interpolate_at_centroid();o.n=v.d.interpolate_at_centroid();o.prim=n;o.hit++;return o.x[0];}
// once per sample: x[s] at the pixel's centre, x[4+s] at the sample by its number, x[8+s] at an offset; b, n: how far the ordinary per-sample input lies from it, and where the sample is
struct R{float4 p[[position]];interpolant<float4,interpolation::perspective> c;interpolant<float4,interpolation::no_perspective> d;float4 same[[sample_perspective]];};
fragment float4 each(R v[[stage_in]],uint s[[sample_id]],uint q[[primitive_id]],device Cell*O[[buffer(0)]],constant float2&at[[buffer(1)]]){uint2 z=uint2(v.p.xy);device Cell&o=O[z.y*128+z.x];o.x[s]=v.c.interpolate_at_center();float4 h=v.c.interpolate_at_sample(s);o.x[4+s]=h;o.x[8+s]=v.d.interpolate_at_offset(at);
 float4 t=abs(h-v.same);((device float*)&o.b)[s]=max(max(t.x,t.y),max(t.z,t.w));((device float*)&o.n)[s]=1;atomic_fetch_or_explicit((device atomic_uint*)&o.inst,1u<<s,memory_order_relaxed);atomic_fetch_add_explicit((device atomic_uint*)&o.front,1u,memory_order_relaxed);return h;}
)";
struct Shape { const char *name; MTLPrimitiveType type; std::vector<Vert> v; std::vector<H> index; int instances; };
static Vert vert(double px, double py, double z, double w, int k) { // a place in the picture, in pixels
    Vert o; double x = px / SZ * 2 - 1, y = 1 - py / SZ * 2; o.p[0] = x * w; o.p[1] = y * w; o.p[2] = z * w; o.p[3] = w; for (int j = 0; j < 4; j++) { o.c[j] = float(((k * 7 + j * 5) % 11) * 0.125 - 0.5); o.d[j] = float(((k * 3 + j * 9) % 13) * 0.0625); } return o; }
static std::vector<std::array<int, 3>> pieces(const Shape &s, int order) { // the vertices of each primitive; order 1: odd triangles of a strip begin with their second vertex
    int n = int(s.index.empty() ? s.v.size() : s.index.size()); std::vector<std::array<int, 3>> r; auto at = [&](int i) { return s.index.empty() ? i : int(s.index[i]); };
    if (s.type == MTLPrimitiveTypeTriangle) for (int i = 0; i + 2 < n; i += 3) r.push_back({at(i), at(i + 1), at(i + 2)});
    else if (s.type == MTLPrimitiveTypeTriangleStrip) for (int i = 0; i + 2 < n; i++) r.push_back(!(i & 1) || order == 0 ? std::array<int, 3>{at(i), at(i + 1), at(i + 2)} : order == 1 ? std::array<int, 3>{at(i + 1), at(i), at(i + 2)} : std::array<int, 3>{at(i), at(i + 2), at(i + 1)});
    return r; }
// Shares of the three vertices at a place of the picture; false if outside. Exact also when a vertex lies behind the viewer (homogeneous edge functions).
static bool shares(const Vert *t[3], double shift, double px, double py, double persp[3], double flat[3], double *edge) {
    double x = px / SZ * 2 - 1, y = 1 - py / SZ * 2, m[3][3], e[3]; for (int i = 0; i < 3; i++) { m[i][0] = t[i]->p[0] + shift * t[i]->p[3]; m[i][1] = t[i]->p[1]; m[i][2] = t[i]->p[3]; }
    for (int i = 0; i < 3; i++) { double *a = m[(i + 1) % 3], *b = m[(i + 2) % 3]; e[i] = (a[1] * b[2] - a[2] * b[1]) * x + (a[2] * b[0] - a[0] * b[2]) * y + (a[0] * b[1] - a[1] * b[0]); }
    double sum = e[0] + e[1] + e[2], ws = 0; if (sum == 0) return false; *edge = 1e9; double pw = 0;
    for (int i = 0; i < 3; i++) { persp[i] = e[i] / sum; pw += persp[i] * m[i][2]; *edge = fmin(*edge, persp[i]); }
    if (pw <= 0) return false; for (int i = 0; i < 3; i++) { flat[i] = persp[i] * m[i][2] / pw; ws += flat[i]; } (void)ws; return *edge >= 0; }
static std::vector<Shape> shapes() { std::vector<Shape> s;
    s.push_back({"one triangle", MTLPrimitiveTypeTriangle, {vert(10, 8, .5, 1, 0), vert(118, 20, .5, 1, 1), vert(36, 120, .5, 1, 2)}, {}, 1});
    s.push_back({"the other way round", MTLPrimitiveTypeTriangle, {vert(10, 8, .5, 1, 0), vert(36, 120, .5, 1, 1), vert(118, 20, .5, 1, 2)}, {}, 1});
    s.push_back({"deep: w 1, 4 and 0.5", MTLPrimitiveTypeTriangle, {vert(10, 8, .5, 1, 0), vert(118, 20, .5, 4, 1), vert(36, 120, .5, .5, 2)}, {}, 1});
    s.push_back({"cut by the near plane", MTLPrimitiveTypeTriangle, {vert(10, 8, .5, 1, 0), vert(118, 20, -.4, 2, 1), vert(36, 120, .5, 1.5, 2)}, {}, 1});
    s.push_back({"far beyond the picture", MTLPrimitiveTypeTriangle, {vert(-900, -700, .5, 1, 0), vert(1400, 30, .5, 1, 1), vert(40, 1500, .5, 1, 2)}, {}, 1});
    Vert behind = vert(64, -40, .5, 1, 2); behind.p[1] = 3; behind.p[3] = -0.5f; behind.p[2] = -0.1f; s.push_back({"a corner behind the viewer", MTLPrimitiveTypeTriangle, {vert(10, 100, .5, 1, 0), vert(110, 90, .5, 1, 1), behind}, {}, 1});
    Shape many{"64 triangles", MTLPrimitiveTypeTriangle, {}, {}, 1}; for (int i = 0; i < 64; i++) { int x = i % 8 * 16, y = i / 8 * 16, r = i % 3; double c[3][2] = {{x + 1., y + 1.}, {x + 15., y + 2.}, {x + 4., y + 15.}}; for (int k = 0; k < 3; k++) many.v.push_back(vert(c[(k + r) % 3][0], c[(k + r) % 3][1], .5, 1 + k * .5, i + k)); } s.push_back(many);
    Shape any{"64 triangles, any direction and depth", MTLPrimitiveTypeTriangle, {}, {}, 1}; U seed = 12345; auto r = [&](int n) { seed = seed * 1103515245 + 12345; return int(seed >> 16) % n; }; for (int i = 0; i < 64; i++) { int x = i % 8 * 16, y = i / 8 * 16, mirror = r(2), turn = r(3); double c[3][2] = {{x + 1. + r(3), y + 1. + r(3)}, {x + 15. - r(3), y + 1. + r(6)}, {x + 1. + r(14), y + 15. - r(3)}}; const double ws[4] = {1, 1, 2, .5};
        for (int k = 0; k < 3; k++) { int j = ((mirror ? 2 - k : k) + turn) % 3; any.v.push_back(vert(c[j][0], c[j][1], .5, ws[r(4)], i + k)); } } s.push_back(any);
    Shape ix{"with an index, corners shared", MTLPrimitiveTypeTriangle, {vert(8, 8, .5, 1, 0), vert(120, 8, .5, 1.5, 1), vert(120, 120, .5, 1, 2), vert(8, 120, .5, 2, 3), vert(64, 60, .5, 1, 4)}, {0, 1, 4, 1, 2, 4, 4, 2, 3, 3, 0, 4}, 1}; s.push_back(ix);
    Shape st{"strip", MTLPrimitiveTypeTriangleStrip, {}, {}, 1}; for (int i = 0; i < 9; i++) st.v.push_back(vert(6 + i * 14, i & 1 ? 110 : 12 + i, .5, 1 + (i % 3) * .5, i)); s.push_back(st);
    Shape sx = st; sx.name = "strip with an index"; for (int i = 0; i < 9; i++) sx.index.push_back(H(8 - i)); s.push_back(sx);
    s.push_back({"two instances", MTLPrimitiveTypeTriangle, {vert(4, 8, .5, 1, 0), vert(30, 20, .5, 2, 1), vert(16, 120, .5, 1, 2)}, {}, 2});
    return s; }
static id<MTLRenderPipelineState> pipe(id<MTLLibrary> l, NSString *fs, int samples, MTLPixelFormat f) { MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new]; d.vertexFunction = [l newFunctionWithName:@"v"]; d.fragmentFunction = [l newFunctionWithName:fs]; d.colorAttachments[0].pixelFormat = f; d.rasterSampleCount = samples; NSError *e = nil;
    id<MTLRenderPipelineState> p = [dev newRenderPipelineStateWithDescriptor:d error:&e]; if (!p) { bad++; printf("PIPELINE %s with %d samples: %.300s\n", fs.UTF8String, samples, e.localizedDescription.UTF8String); } return p; }
static const Cell *draw(id<MTLRenderPipelineState> p, const Shape &s, int samples, MTLPixelFormat f, const float at[2], std::vector<float> *colour) {
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:SZ height:SZ mipmapped:NO]; td.usage = MTLTextureUsageRenderTarget; td.storageMode = samples > 1 ? MTLStorageModePrivate : MTLStorageModeShared; if (samples > 1) { td.textureType = MTLTextureType2DMultisample; td.sampleCount = samples; }
    id<MTLTexture> t = [dev newTextureWithDescriptor:td]; static id<MTLBuffer> o; o = B(SZ * SZ * sizeof(Cell)); id<MTLBuffer> v = B(s.v.size() * sizeof(Vert), s.v.data()), ix = s.index.empty() ? nil : B(s.index.size() * 2, s.index.data());
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor new]; rp.colorAttachments[0].texture = t; rp.colorAttachments[0].loadAction = MTLLoadActionClear; rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0); rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:rp]; [e setRenderPipelineState:p]; [e setVertexBuffer:v offset:0 atIndex:0]; [e setFragmentBuffer:o offset:0 atIndex:0]; if (at) [e setFragmentBytes:at length:8 atIndex:1];
    if (ix) [e drawIndexedPrimitives:s.type indexCount:s.index.size() indexType:MTLIndexTypeUInt16 indexBuffer:ix indexBufferOffset:0 instanceCount:s.instances]; else [e drawPrimitives:s.type vertexStart:0 vertexCount:s.v.size() instanceCount:s.instances]; [e endEncoding]; if (!done(cb)) return nullptr;
    if (colour && samples == 1) { colour->resize(SZ * SZ * 4); [t getBytes:colour->data() bytesPerRow:SZ * 16 fromRegion:MTLRegionMake2D(0, 0, SZ, SZ) mipmapLevel:0]; }
    return (const Cell *)o.contents; }
static const int kPerm[6][3] = {{0, 1, 2}, {1, 2, 0}, {2, 0, 1}, {0, 2, 1}, {2, 1, 0}, {1, 0, 2}};
static long undivided; // an Apple M3 does not divide the shares by w if they are the only input of the function; the right values are asked of every other GPU
extern int kOrder;
static void barys() { bool apple = [dev supportsFamily:MTLGPUFamilyApple7]; id<MTLLibrary> l = L(kDraw); if (!l) return;
    for (int samples : {1, 4}) { MTLPixelFormat f = samples == 1 ? MTLPixelFormatRGBA32Float : MTLPixelFormatRGBA8Unorm; id<MTLRenderPipelineState> p = pipe(l, @"bary", samples, f), no = pipe(l, @"only", samples, f), oc = pipe(l, @"onlyc", samples, f); if (!p || !no || !oc) continue;
        for (const Shape &s : shapes()) { std::vector<float> col, col2; const Cell *g = draw(p, s, samples, f, nullptr, &col); if (!g) continue; std::vector<Cell> c(g, g + SZ * SZ); g = draw(no, s, samples, f, nullptr, nullptr); if (!g) continue; std::vector<Cell> c2(g, g + SZ * SZ); if (!draw(oc, s, samples, f, nullptr, &col2)) continue;
            // Which vertex does each share belong to? All six orders are tried, for even and odd triangles, and so the report says what the chip does if it is not the first.
            long wrong[2][3][6] = {{{0}}}, of[2] = {0}, cover = 0, other = 0, colours = 0, firsts = 0, pixels = 0; double worst = 0;
            for (int y = 0; y < SZ; y++) for (int x = 0; x < SZ; x++) { const Cell &k = c[y * SZ + x], &k2 = c2[y * SZ + x]; bool inside = false, near_edge = false;
                for (int n = 0; n < s.instances; n++) for (auto &t : pieces(s, 0)) { const Vert *v[3] = {&s.v[t[0]], &s.v[t[1]], &s.v[t[2]]}; double a[3], b[3], e; bool in = shares(v, n * .5, x + .5, y + .5, a, b, &e); double z = 0, w = 0; for (int i = 0; i < 3; i++) { z += a[i] * v[i]->p[2]; w += a[i] * v[i]->p[3]; }
                    if (fabs(e) < .02) near_edge = true; if (w > 0 && fabs(z) < .02 * w) near_edge = true; if (in && z >= 0 && z <= w) inside = true; }
                if (samples == 1 && !near_edge && inside != (k.hit != 0)) cover++; if (!k.hit) continue;
                auto ps = pieces(s, 0); if (k.prim >= ps.size() || k.inst >= U(s.instances)) { other++; continue; } if (samples == 1) { pixels++; firsts += k.x[2][0] != pieces(s, kOrder)[k.prim][0]; } if (near_edge) continue; if (samples > 1 && ps.size() * s.instances > 1) { auto t = ps[k.prim]; const Vert *v[3] = {&s.v[t[0]], &s.v[t[1]], &s.v[t[2]]}; double a[3], b[3], e; bool whole = true; for (int i = 0; i < 4; i++) whole &= shares(v, k.inst * .5, x + (i & 1), y + (i >> 1), a, b, &e); if (!whole) continue; } /* two triangles may share this pixel */ if (!k2.hit) { other++; continue; }
                for (int order = 0; order < 3; order++) { auto t = pieces(s, order)[k.prim]; const Vert *v[3] = {&s.v[t[0]], &s.v[t[1]], &s.v[t[2]]}; double a[3], b[3], e; if (!shares(v, k.inst * .5, x + .5, y + .5, a, b, &e)) { if (!order && samples == 1) other++; continue; }
                    for (int m = 0; m < 6; m++) { double d = 0; for (int i = 0; i < 3; i++) d = fmax(d, fmax(fabs(k.b[i] - a[kPerm[m][i]]), fabs(k2.n[i] - b[kPerm[m][i]]))); if (d > 2e-3) { if (verbose && !m && !order && wrong[k.prim & 1][0][0] < 2) printf("   %s (%d,%d) triangle %u: %.4f %.4f %.4f, wanted %.4f %.4f %.4f; without depth %.4f %.4f %.4f, wanted %.4f %.4f %.4f\n", s.name, x, y, k.prim, k.b[0], k.b[1], k.b[2], a[0], a[1], a[2], k2.n[0], k2.n[1], k2.n[2], b[0], b[1], b[2]); wrong[k.prim & 1][order][m]++; } else if (!m) worst = fmax(worst, d); } }
                of[k.prim & 1]++;
                { auto t = ps[k.prim]; double d = 0; for (int j = 0; j < 4; j++) { double r = 0; for (int i = 0; i < 3; i++) r += k.b[i] * s.v[t[i]].c[j]; d = fmax(d, fabs(r - k.x[0][j])); } (void)d; }
                if (samples == 1) for (int i = 0; i < 3; i++) { float c1 = col[(y * SZ + x) * 4 + i], c3 = col2[(y * SZ + x) * 4 + i]; bool w3 = fabsf(c1 - k.b[i]) > 1e-6f || (!apple && fabsf(c3 - k.b[i]) > 1e-5f); undivided += apple && fabsf(c3 - k.b[i]) > 1e-5f; if (w3 && verbose && colours < 2) printf("   %s (%d,%d) share %d: %.6f, in the picture %.6f, alone %.6f\n", s.name, x, y, i, k.b[i], c1, c3); colours += w3; } }
            // A strip's odd triangles: Metal keeps the winding, the order of the first two is what a Mac says (kOrder).
            extern int kOrder; char more[200] = ""; for (int odd = 0; odd < 2; odd++) if (of[odd] && wrong[odd][s.type == MTLPrimitiveTypeTriangleStrip ? kOrder : 0][0]) for (int order = 0; order < 3; order++) for (int m = 0; m < 6; m++) if (!wrong[odd][order][m]) snprintf(more + strlen(more), sizeof more - strlen(more), "%s triangles: order %d, shares are of vertices %d %d %d. ", odd ? "odd" : "even", order, kPerm[m][0], kPerm[m][1], kPerm[m][2]);
            int use = s.type == MTLPrimitiveTypeTriangleStrip ? kOrder : 0; char n[100]; snprintf(n, 100, "barycentric, %d sample%s: %s", samples, samples > 1 ? "s" : "", s.name); if (!*more) snprintf(more, sizeof more, "largest error %.1e", worst);
            say(n, wrong[0][use][0] + wrong[1][use][0], of[0] + of[1], more); if (samples == 1) { snprintf(n, 100, "[[flat]] is of the first vertex: %s", s.name); say(n, firsts, pixels); } if (cover + other + colours) { snprintf(n, 100, "   covered pixels %ld, strange numbers %ld, colours %ld", cover, other, colours); say(n, cover + other + colours, SZ * SZ); } } } }
int kOrder = 2; // measured on an Apple M3: an odd triangle i of a strip counts its vertices i, i+2, i+1
static const double kNear = 3e-4; // twice the largest error of an Apple M3
static void places(bool each) { id<MTLLibrary> l = L(kDraw); if (!l) return; MTLSamplePosition sp[4];
    for (int samples : {1, 2, 4}) { if (each && samples < 2) continue; if (![dev supportsTextureSampleCount:samples]) { printf("%d samples: not offered\n", samples); continue; } if (samples == 1) sp[0] = MTLSamplePositionMake(.5f, .5f); else [dev getDefaultSamplePositions:sp count:samples];
        MTLPixelFormat f = samples == 1 ? MTLPixelFormatRGBA32Float : MTLPixelFormatRGBA8Unorm; id<MTLRenderPipelineState> p;char m[100], e1[40]; auto put = [&](const char *t, long w, long o, double err) { snprintf(m, 100, "%d sample%s: %s", samples, samples > 1 ? "s" : "", t); if (err >= 0) snprintf(e1, 40, "largest error %.1e", err); else *e1 = 0; say(m, w, o, e1); }; long n = 0; double worst[3] = {0}; if (!each) { p = pipe(l, @"places", samples, f); if (!p) continue;
        const float ats[4][2] = {{.5f, .5f}, {0, 0}, {.9375f, .25f}, {.125f, .8125f}}; long wc = 0, wo = 0, ws = 0, wp = 0, we = 0, wn = 0;
        for (const Shape &s : shapes()) { if (s.instances > 1 || s.type != MTLPrimitiveTypeTriangle || s.v.size() != 3) continue; for (auto &at : ats) { const Cell *c = draw(p, s, samples, f, at, nullptr); if (!c) return; const Vert *v[3] = {&s.v[0], &s.v[1], &s.v[2]};
            for (int y = 0; y < SZ; y++) for (int x = 0; x < SZ; x++) { const Cell &k = c[y * SZ + x]; if (!k.hit) continue; double a[3], b[3], e; bool whole = true; for (int i = 0; i < 4; i++) whole &= shares(v, 0, x + (i & 1), y + (i >> 1), a, b, &e) && e > .01; if (!whole) { // on an edge: the centroid must still lie in the triangle, so no value beyond those of the corners
                    for (int j = 0; j < 4; j++) { double lo = 1e9, hi = -1e9; for (auto t : v) { lo = fmin(lo, t->c[j]); hi = fmax(hi, t->c[j]); } we += k.b[j] < lo - 2e-2 || k.b[j] > hi + 2e-2; } continue; }
                auto want = [&](double dx, double dy, double c4[4], double d4[4]) { double aa[3], bb[3], ee; shares(v, 0, x + dx, y + dy, aa, bb, &ee); for (int j = 0; j < 4; j++) { c4[j] = d4[j] = 0; for (int i = 0; i < 3; i++) { c4[j] += aa[i] * v[i]->c[j]; d4[j] += bb[i] * v[i]->d[j]; } } };
                double C[4], D[4]; n++; auto off = [&](const float *g, const double *w, int which) { double d = 0; for (int j = 0; j < 4; j++) d = fmax(d, fabs(g[j] - w[j])); worst[which] = fmax(worst[which], d); return d > kNear; };
                want(.5, .5, C, D); { int w4 = off(k.x[0], C, 0) | off(k.x[1], D, 0) << 1; if (s.v[1].p[2] >= 0 && s.v[2].p[3] > 0) w4 |= off(k.b, C, 0) << 2 | off(k.n, D, 0) << 3; /* a cut triangle becomes two, with centroids along the seam */ if (w4 && verbose && wc < 6) printf("   %s (%d,%d) which %d: %.4f %.4f %.4f %.4f, wanted %.4f %.4f\n", s.name, x, y, w4, k.x[0][0], k.x[1][0], k.b[0], k.n[0], C[0], D[0]); wc += w4 != 0; } want(at[0], at[1], C, D); bool w1 = off(k.x[2], C, 1) || off(k.x[3], D, 1); if (w1 && verbose && wo < 3) printf("   %s (%d,%d) at %.3f %.3f: %.4f %.4f, wanted %.4f %.4f; centre %.4f %.4f\n", s.name, x, y, at[0], at[1], k.x[2][0], k.x[3][0], C[0], D[0], k.x[0][0], k.x[1][0]); wo += w1;
                wn += k.prim != U(samples); for (int i = 0; i < samples; i++) { want(sp[i].x, sp[i].y, C, D); ws += off(k.x[4 + i], C, 2); bool w2 = fabsf(k.x[8 + i][0] - sp[i].x) > 1e-6f || fabsf(k.x[8 + i][1] - sp[i].y) > 1e-6f; if (w2 && verbose && wp < 4) printf("   sample %d of %d lies at %.4f %.4f, the device says %.4f %.4f\n", i, samples, k.x[8 + i][0], k.x[8 + i][1], sp[i].x, sp[i].y); wp += w2; } } } }
        put("interpolate_at_center, _centroid inside", wc, n, worst[0]); put("interpolate_at_centroid stays in the triangle", we, n, -1); put("interpolate_at_offset", wo, n, worst[1]); put("interpolate_at_sample", ws, n * samples, worst[2]); put("get_sample_position", wp, n * samples, -1); put("get_num_samples", wn, n, -1); continue; }
        p = pipe(l, @"each", samples, f); if (!p) continue; n = 0; long w[4] = {0}, missing = 0, inside = 0; double far = 0; worst[0] = worst[1] = worst[2] = 0; // once per sample
        for (const Shape &s : shapes()) { if (s.instances > 1 || s.type != MTLPrimitiveTypeTriangle || s.v.size() != 3) continue; const float at[2] = {.9375f, .25f}; const Cell *c = draw(p, s, samples, f, at, nullptr); if (!c) return; const Vert *v[3] = {&s.v[0], &s.v[1], &s.v[2]};
            for (int y = 0; y < SZ; y++) for (int x = 0; x < SZ; x++) { const Cell &k = c[y * SZ + x]; for (int i = 0; i < samples; i++) { { double a[3], b[3], e; bool in = shares(v, 0, x + sp[i].x, y + sp[i].y, a, b, &e) && e > .01; double z = 0, ww = 0; for (int g = 0; g < 3; g++) { z += a[g] * v[g]->p[2]; ww += a[g] * v[g]->p[3]; } if (in && z > .02 * ww) { inside++; bool gone = !(k.inst >> i & 1) || k.n[i] != 1; if (gone && verbose && missing < 3) printf("   %s (%d,%d) sample %d of %d did not run: samples seen %x, runs %u\n", s.name, x, y, i, samples, k.inst, k.front); missing += gone; } } if (k.n[i] != 1) continue; double aa[3], bb[3], e, W[3][4] = {{0}}; const double pl[3][2] = {{.5, .5}, {sp[i].x, sp[i].y}, {at[0], at[1]}}; bool fine = true;
                for (int m = 0; m < 3; m++) { fine &= shares(v, 0, x + pl[m][0], y + pl[m][1], aa, bb, &e); for (int j = 0; j < 4; j++) for (int g = 0; g < 3; g++) W[m][j] += m < 2 ? aa[g] * v[g]->c[j] : bb[g] * v[g]->d[j]; } if (!fine) continue; n++;
                for (int m = 0; m < 3; m++) { double d = 0; for (int j = 0; j < 4; j++) d = fmax(d, fabs(k.x[4 * m + i][j] - W[m][j])); worst[m] = fmax(worst[m], d); w[m] += d > kNear; } far = fmax(far, k.b[i]); w[3] += k.b[i] > kNear; } } }
        put("each sample runs", missing, inside, -1); put("each sample: interpolate_at_center", w[0], n, worst[0]); put("each sample: interpolate_at_sample", w[1], n, worst[1]); put("each sample: interpolate_at_offset", w[2], n, worst[2]); put("each sample: same as [[sample_perspective]]", w[3], n, far); } }

int main(int argc, char **argv) { @autoreleasepool { std::string only; for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) verbose = true; else only = argv[i];
    dev = MTLCreateSystemDefaultDevice(); if (!dev) { printf("RESULT no Metal device\n"); return 2; } q = [dev newCommandQueue]; printf("%s\n", dev.name.UTF8String);
    if (const char *o = getenv("STRIP_ORDER")) kOrder = atoi(o);
    if (only.empty() || only == "bfloat") bfloats(); if (only.empty() || only == "bary") barys(); if (only.empty() || only == "places") places(false); if (only.empty() || only == "each") places(true);
    if (undivided) printf("note: shares alone are not divided by w on this GPU (%ld values)\n", undivided);
    printf("RESULT %s: %d of %d checks wrong\n", bad ? "WRONG" : "ok", bad, runs); return bad != 0; } }
