// SPDX-License-Identifier: MIT
// "mixed" and "mixwide": the same kernels written by hand, for one thread and for 16; "mix22", "mix31": fuzzmix.py with that seed and 24. Behind each source the sums an Apple M3 gets.
{"mixed", R"METAL(// SPDX-License-Identifier: MIT
// One variable for pointers to device and to threadgroup memory: structs, unions, arrays, loops, copies, function arguments, numbers.
#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct Set { device M *p[4]; threadgroup M *t; uint n; };
struct Two { device uint *d; threadgroup uint *t; };
union Any { device uint *d; threadgroup uint *t; };
struct Tag { Any at; uint kind; };
struct Tg4 { threadgroup uint *t[4]; device uint *d[2]; };
struct Work { device uint *in; device uint *out; device uint *x; device uint *y; threadgroup uint *stack; uint top; };
#define COMMON device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], uint i [[thread_position_in_grid]], threadgroup M *tg [[threadgroup(0)]]
// each thread has places of its own, and other numbers in u, so that threads of a group go different ways
#define TU a += i * 64; b += i * 64; u += i; tg += i * 16; threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint q = 0; q < 128; q++) tu[q] = q * 7 + 1
static uint get(Tag g, uint j) { return g.kind ? g.at.t[j] : g.at.d[j]; }
static void put(Tag g, uint j, uint v) { if (g.kind) g.at.t[j] = v; else g.at.d[j] = v; }
static uint add(Tag g, uint j, uint v) { return g.kind ? atomic_fetch_add_explicit((threadgroup atomic_uint *)(g.at.t + j), v, memory_order_relaxed) : atomic_fetch_add_explicit((device atomic_uint *)(g.at.d + j), v, memory_order_relaxed); }
__attribute__((noinline)) static uint get2(thread Tag &g, uint j) { return g.kind ? g.at.t[j] : g.at.d[j]; }
__attribute__((noinline)) static void put2(thread Tag &g, uint j, uint v) { if (g.kind) g.at.t[j] = v; else g.at.d[j] = v; }
__attribute__((noinline)) static threadgroup uint *stackof(Work w, uint n) { return w.stack + n; }
__attribute__((noinline)) static void push(thread Work &w, uint v) { w.stack[w.top++] = v; w.out[w.top] ^= v; }
__attribute__((noinline)) static uint pop(thread Work &w) { return w.top ? w.stack[--w.top] : 0; }

kernel void m_if(COMMON) { TU; Tag g; if (u[i] & 1) { g.at.t = tu + 3; g.kind = 1; } else { g.at.d = au + 5; g.kind = 0; } put(g, 2, get(g, 1) + 9); bu[0] = get(g, 2); bu[1] = tu[5]; }
kernel void m_ifnot(COMMON) { TU; Tag g; if (u[i + 1] & 8) { g.at.t = tu + 3; g.kind = 1; } else { g.at.d = au + 5; g.kind = 0; } put(g, 2, get(g, 1) + 9); bu[0] = get(g, 2); bu[1] = tu[5]; }
kernel void m_loop(COMMON) { TU; Tag g; g.at.d = au; g.kind = 0; for (uint j = 0; j < k.x * 4; j++) { put(g, j, get(g, j + 1) + j); if (u[j] & 1) { g.at.t = tu + (u[j] & 3); g.kind = 1; } else if (u[j] & 2) { g.at.d = bu + u[j]; g.kind = 0; } } for (uint q = 0; q < 64; q++) au[100 + q] = tu[q]; }
kernel void m_select(COMMON) { TU; Tag x, y; x.at.d = au + 9; x.kind = 0; y.at.t = tu + 11; y.kind = 1; for (uint j = 0; j < 8; j++) { Tag g = (u[j] & 1) ? x : y; put(g, j, get(g, j + 8) * 3); bu[j] = add(g, j, 5); } for (uint q = 0; q < 64; q++) au[100 + q] = tu[q]; }
kernel void m_array(COMMON) { TU; Tag g[4]; for (uint j = 0; j < 4; j++) { if (u[j] & 1) { g[j].at.t = tu + j * 8; g[j].kind = 1; } else { g[j].at.d = au + j * 8; g[j].kind = 0; } } for (uint j = 0; j < 16; j++) { put(g[u[j] & 3], j & 7, get(g[u[j + 1] & 3], 7 - (j & 7)) + j); } for (uint q = 0; q < 64; q++) bu[100 + q] = tu[q]; }
kernel void m_call(COMMON) { TU; Tag g; if (u[i] & 1) { g.at.t = tu + 3; g.kind = 1; } else { g.at.d = au + 5; g.kind = 0; } for (uint j = 0; j < 9; j++) { put2(g, j, get2(g, j + 1) + 2); if (j == 4) { g.at.d = bu; g.kind = 0; } if (j == 6) { g.at.t = tu; g.kind = 1; } } for (uint q = 0; q < 64; q++) bu[100 + q] = tu[q]; }
kernel void m_atomic(COMMON) { TU; Tag g; g.at.t = tu; g.kind = 1; uint s = 0; for (uint j = 0; j < 12; j++) { s = s * 5 + add(g, j & 3, u[j] + 1); if (u[j] & 1) { g.at.d = au + j; g.kind = 0; } else { g.at.t = tu + j; g.kind = 1; } } bu[0] = s; for (uint q = 0; q < 64; q++) bu[100 + q] = tu[q]; }
kernel void m_set(COMMON) { TU; Set s; for (uint j = 0; j < 4; j++) s.p[j] = (u[j] & 1) ? a + j : b + j; s.t = tg; s.n = k.x; for (uint j = 0; j < 8; j++) { s.p[(j + k.y) & 3][j] = s.t[j & 3]; s.t[j & 3] = s.p[(j + k.z) & 3][j + 9]; if (u[j] & 2) s.t = tg + (j & 3); } for (uint j = 0; j < 4; j++) a[50 + j] = tg[j]; }
kernel void m_setcopy(COMMON) { TU; Set s[3]; for (uint q = 0; q < 3; q++) { for (uint j = 0; j < 4; j++) s[q].p[j] = (u[j + q] & 1) ? a + j : b + j; s[q].t = tg + q; s[q].n = q; } Set c = s[0]; for (uint j = 0; j < 8; j++) { c.p[j & 3][j] = c.t[c.n]; c.t[1] = c.p[u[j] & 3][j + 9]; if (u[j] & 2) s[u[j + 1] % 3] = c; c = s[u[j] % 3]; } for (uint j = 0; j < 4; j++) a[50 + j] = tg[j]; }
kernel void m_work(COMMON) { TU; Work w = { au, bu, u, au + 200, tu, 0 }; for (uint j = 0; j < 20; j++) { if (w.in[j] & 1) push(w, w.in[j]); else w.y[j] = pop(w); if (j == 9) { w.in = w.x; w.stack = tu + 32; } } *stackof(w, 40) = 77; for (uint q = 0; q < 80; q++) bu[300 + q] = tu[q]; }
kernel void m_worktwo(COMMON) { TU; Work w[2] = { { au, bu, u, au + 200, tu, 0 }, { bu, au, u, bu + 200, tu + 32, 0 } }; for (uint j = 0; j < 24; j++) { thread Work &x = w[u[j] & 1]; if (x.in[j] & 1) { x.stack[x.top++] = x.in[j]; } else { x.y[j] = x.top ? x.stack[--x.top] : 5; } threadgroup uint *t = x.stack; for (uint q = 0; q < u[j]; q++) t = t[q] & 1 ? w[0].stack : w[1].stack; t[j & 7] += 3; } for (uint q = 0; q < 80; q++) bu[300 + q] = tu[q]; }
kernel void m_tg4(COMMON) { TU; Tg4 s; for (uint j = 0; j < 4; j++) s.t[j] = tu + 16 * j; s.d[0] = au; s.d[1] = bu; for (uint j = 0; j < 20; j++) { threadgroup uint *t = s.t[u[j] & 3]; device uint *d = s.d[u[j + 1] & 1]; for (uint q = 0; q < 3; q++) { t[q] += d[q + j]; d[q] = t[q + 1]; t = s.t[(u[j] + q) & 3]; if (u[q] & 1) d = s.d[q & 1]; } } for (uint q = 0; q < 64; q++) bu[300 + q] = tu[q]; }
kernel void m_two(COMMON) { threadgroup uint all[32 * 16]; threadgroup uint *own = all + 32 * i; TU; for (uint q = 0; q < 32; q++) own[q] = q + 1000; Two s[2] = { { au, tu }, { bu, own } }; threadgroup uint *t = own; for (uint j = 0; j < 20; j++) { t[j] += s[u[j] & 1].t[j] + s[u[j + 1] & 1].d[j]; t = s[u[j + 2] & 1].t; if (u[j] == 3) s[0].t = own + 2; if (u[j] == 5) s[1] = s[0]; } for (uint q = 0; q < 32; q++) { bu[300 + q] = tu[q]; bu[340 + q] = own[q]; } }
kernel void m_number(COMMON) { TU; device uint *d = au + 4; ulong x = (ulong)d; for (uint j = 0; j < 6; j++) x += u[j] * 4ul; *(device uint *)x = 6; Tag g; g.at.d = (device uint *)x; g.kind = 0; if (u[2] & 1) { g.at.t = tu + 7; g.kind = 1; } put(g, 1, 99); bu[0] = tu[8]; }
kernel void m_swap(COMMON) { TU; Two p = { au, tu }, q = { bu, tu + 32 }; for (uint j = 0; j < 12; j++) { p.t[j] ^= q.d[j]; q.d[j + 1] = p.t[j + 1]; if (u[j] & 1) { Two s = p; p = q; q = s; } if (u[j] & 2) { p.t = q.t + 1; } } for (uint z = 0; z < 64; z++) bu[300 + z] = tu[z]; }
kernel void m_none(COMMON) { TU; Two p = { nullptr, nullptr }; for (uint j = 0; j < 12; j++) { if (p.t) p.t[j] += 4; if (p.d) p.d[j] += 5; if (u[j] & 1) p.t = tu + j; else p.d = au + j; if (u[j] == 6) p = { nullptr, nullptr }; } for (uint z = 0; z < 64; z++) bu[300 + z] = tu[z]; }
)METAL", {{"m_array", 0xa02d2af67f24b131ull}, {"m_atomic", 0x72b12eb2c8215b33ull}, {"m_call", 0xd59fa1d3fb36329full}, {"m_if", 0xfbec9e303d8a2e7bull}, {"m_ifnot", 0x6779d707b456a19dull}, {"m_loop", 0xbb507a6e8b55e766ull}, {"m_none", 0x98a8e4ffc4ca9048ull}, {"m_number", 0xc8f4aa8a19ec9596ull}, {"m_select", 0x6a13357acec84956ull}, {"m_set", 0x3347480fb362c659ull}, {"m_setcopy", 0x19fc30265d34dcafull}, {"m_swap", 0x319fab300d922ff4ull}, {"m_tg4", 0xc417a9cadf826bccull}, {"m_two", 0xe8f0c0757a2c1f0full}, {"m_work", 0xefe4b614a2ebfd7aull}, {"m_worktwo", 0x9e210b04a25d3591ull}}},
{"mixwide", R"METAL(// SPDX-License-Identifier: MIT
// One variable for pointers to device and to threadgroup memory: structs, unions, arrays, loops, copies, function arguments, numbers.
#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct Set { device M *p[4]; threadgroup M *t; uint n; };
struct Two { device uint *d; threadgroup uint *t; };
union Any { device uint *d; threadgroup uint *t; };
struct Tag { Any at; uint kind; };
struct Tg4 { threadgroup uint *t[4]; device uint *d[2]; };
struct Work { device uint *in; device uint *out; device uint *x; device uint *y; threadgroup uint *stack; uint top; };
#define COMMON device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], uint i [[thread_position_in_grid]], threadgroup M *tg [[threadgroup(0)]]
// each thread has places of its own, and other numbers in u, so that threads of a group go different ways
#define TU a += i * 64; b += i * 64; u += i; tg += i * 16; threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint q = 0; q < 128; q++) tu[q] = q * 7 + 1
static uint get(Tag g, uint j) { return g.kind ? g.at.t[j] : g.at.d[j]; }
static void put(Tag g, uint j, uint v) { if (g.kind) g.at.t[j] = v; else g.at.d[j] = v; }
static uint add(Tag g, uint j, uint v) { return g.kind ? atomic_fetch_add_explicit((threadgroup atomic_uint *)(g.at.t + j), v, memory_order_relaxed) : atomic_fetch_add_explicit((device atomic_uint *)(g.at.d + j), v, memory_order_relaxed); }
__attribute__((noinline)) static uint get2(thread Tag &g, uint j) { return g.kind ? g.at.t[j] : g.at.d[j]; }
__attribute__((noinline)) static void put2(thread Tag &g, uint j, uint v) { if (g.kind) g.at.t[j] = v; else g.at.d[j] = v; }
__attribute__((noinline)) static threadgroup uint *stackof(Work w, uint n) { return w.stack + n; }
__attribute__((noinline)) static void push(thread Work &w, uint v) { w.stack[w.top++] = v; w.out[w.top] ^= v; }
__attribute__((noinline)) static uint pop(thread Work &w) { return w.top ? w.stack[--w.top] : 0; }

kernel void m_if(COMMON) { TU; Tag g; if (u[i] & 1) { g.at.t = tu + 3; g.kind = 1; } else { g.at.d = au + 5; g.kind = 0; } put(g, 2, get(g, 1) + 9); bu[0] = get(g, 2); bu[1] = tu[5]; }
kernel void m_ifnot(COMMON) { TU; Tag g; if (u[i + 1] & 8) { g.at.t = tu + 3; g.kind = 1; } else { g.at.d = au + 5; g.kind = 0; } put(g, 2, get(g, 1) + 9); bu[0] = get(g, 2); bu[1] = tu[5]; }
kernel void m_loop(COMMON) { TU; Tag g; g.at.d = au; g.kind = 0; for (uint j = 0; j < k.x * 4; j++) { put(g, j, get(g, j + 1) + j); if (u[j] & 1) { g.at.t = tu + (u[j] & 3); g.kind = 1; } else if (u[j] & 2) { g.at.d = bu + u[j]; g.kind = 0; } } for (uint q = 0; q < 64; q++) au[100 + q] = tu[q]; }
kernel void m_select(COMMON) { TU; Tag x, y; x.at.d = au + 9; x.kind = 0; y.at.t = tu + 11; y.kind = 1; for (uint j = 0; j < 8; j++) { Tag g = (u[j] & 1) ? x : y; put(g, j, get(g, j + 8) * 3); bu[j] = add(g, j, 5); } for (uint q = 0; q < 64; q++) au[100 + q] = tu[q]; }
kernel void m_array(COMMON) { TU; Tag g[4]; for (uint j = 0; j < 4; j++) { if (u[j] & 1) { g[j].at.t = tu + j * 8; g[j].kind = 1; } else { g[j].at.d = au + j * 8; g[j].kind = 0; } } for (uint j = 0; j < 16; j++) { put(g[u[j] & 3], j & 7, get(g[u[j + 1] & 3], 7 - (j & 7)) + j); } for (uint q = 0; q < 64; q++) bu[100 + q] = tu[q]; }
kernel void m_call(COMMON) { TU; Tag g; if (u[i] & 1) { g.at.t = tu + 3; g.kind = 1; } else { g.at.d = au + 5; g.kind = 0; } for (uint j = 0; j < 9; j++) { put2(g, j, get2(g, j + 1) + 2); if (j == 4) { g.at.d = bu; g.kind = 0; } if (j == 6) { g.at.t = tu; g.kind = 1; } } for (uint q = 0; q < 64; q++) bu[100 + q] = tu[q]; }
kernel void m_atomic(COMMON) { TU; Tag g; g.at.t = tu; g.kind = 1; uint s = 0; for (uint j = 0; j < 12; j++) { s = s * 5 + add(g, j & 3, u[j] + 1); if (u[j] & 1) { g.at.d = au + j; g.kind = 0; } else { g.at.t = tu + j; g.kind = 1; } } bu[0] = s; for (uint q = 0; q < 64; q++) bu[100 + q] = tu[q]; }
kernel void m_set(COMMON) { TU; Set s; for (uint j = 0; j < 4; j++) s.p[j] = (u[j] & 1) ? a + j : b + j; s.t = tg; s.n = k.x; for (uint j = 0; j < 8; j++) { s.p[(j + k.y) & 3][j] = s.t[j & 3]; s.t[j & 3] = s.p[(j + k.z) & 3][j + 9]; if (u[j] & 2) s.t = tg + (j & 3); } for (uint j = 0; j < 4; j++) a[50 + j] = tg[j]; }
kernel void m_setcopy(COMMON) { TU; Set s[3]; for (uint q = 0; q < 3; q++) { for (uint j = 0; j < 4; j++) s[q].p[j] = (u[j + q] & 1) ? a + j : b + j; s[q].t = tg + q; s[q].n = q; } Set c = s[0]; for (uint j = 0; j < 8; j++) { c.p[j & 3][j] = c.t[c.n]; c.t[1] = c.p[u[j] & 3][j + 9]; if (u[j] & 2) s[u[j + 1] % 3] = c; c = s[u[j] % 3]; } for (uint j = 0; j < 4; j++) a[50 + j] = tg[j]; }
kernel void m_work(COMMON) { TU; Work w = { au, bu, u, au + 200, tu, 0 }; for (uint j = 0; j < 20; j++) { if (w.in[j] & 1) push(w, w.in[j]); else w.y[j] = pop(w); if (j == 9) { w.in = w.x; w.stack = tu + 32; } } *stackof(w, 40) = 77; for (uint q = 0; q < 80; q++) bu[300 + q] = tu[q]; }
kernel void m_worktwo(COMMON) { TU; Work w[2] = { { au, bu, u, au + 200, tu, 0 }, { bu, au, u, bu + 200, tu + 32, 0 } }; for (uint j = 0; j < 24; j++) { thread Work &x = w[u[j] & 1]; if (x.in[j] & 1) { x.stack[x.top++] = x.in[j]; } else { x.y[j] = x.top ? x.stack[--x.top] : 5; } threadgroup uint *t = x.stack; for (uint q = 0; q < u[j]; q++) t = t[q] & 1 ? w[0].stack : w[1].stack; t[j & 7] += 3; } for (uint q = 0; q < 80; q++) bu[300 + q] = tu[q]; }
kernel void m_tg4(COMMON) { TU; Tg4 s; for (uint j = 0; j < 4; j++) s.t[j] = tu + 16 * j; s.d[0] = au; s.d[1] = bu; for (uint j = 0; j < 20; j++) { threadgroup uint *t = s.t[u[j] & 3]; device uint *d = s.d[u[j + 1] & 1]; for (uint q = 0; q < 3; q++) { t[q] += d[q + j]; d[q] = t[q + 1]; t = s.t[(u[j] + q) & 3]; if (u[q] & 1) d = s.d[q & 1]; } } for (uint q = 0; q < 64; q++) bu[300 + q] = tu[q]; }
kernel void m_two(COMMON) { threadgroup uint all[32 * 16]; threadgroup uint *own = all + 32 * i; TU; for (uint q = 0; q < 32; q++) own[q] = q + 1000; Two s[2] = { { au, tu }, { bu, own } }; threadgroup uint *t = own; for (uint j = 0; j < 20; j++) { t[j] += s[u[j] & 1].t[j] + s[u[j + 1] & 1].d[j]; t = s[u[j + 2] & 1].t; if (u[j] == 3) s[0].t = own + 2; if (u[j] == 5) s[1] = s[0]; } for (uint q = 0; q < 32; q++) { bu[300 + q] = tu[q]; bu[340 + q] = own[q]; } }
kernel void m_number(COMMON) { TU; device uint *d = au + 4; ulong x = (ulong)d; for (uint j = 0; j < 6; j++) x += u[j] * 4ul; *(device uint *)x = 6; Tag g; g.at.d = (device uint *)x; g.kind = 0; if (u[2] & 1) { g.at.t = tu + 7; g.kind = 1; } put(g, 1, 99); bu[0] = tu[8]; }
kernel void m_swap(COMMON) { TU; Two p = { au, tu }, q = { bu, tu + 32 }; for (uint j = 0; j < 12; j++) { p.t[j] ^= q.d[j]; q.d[j + 1] = p.t[j + 1]; if (u[j] & 1) { Two s = p; p = q; q = s; } if (u[j] & 2) { p.t = q.t + 1; } } for (uint z = 0; z < 64; z++) bu[300 + z] = tu[z]; }
kernel void m_none(COMMON) { TU; Two p = { nullptr, nullptr }; for (uint j = 0; j < 12; j++) { if (p.t) p.t[j] += 4; if (p.d) p.d[j] += 5; if (u[j] & 1) p.t = tu + j; else p.d = au + j; if (u[j] == 6) p = { nullptr, nullptr }; } for (uint z = 0; z < 64; z++) bu[300 + z] = tu[z]; }
)METAL", {{"m_array", 0x1c219a8ade43e9e5ull}, {"m_atomic", 0xd31add0d0fb1734aull}, {"m_call", 0x99b997cfb7a543ecull}, {"m_if", 0xdea286264c4d0407ull}, {"m_ifnot", 0x3b3258914570aae6ull}, {"m_loop", 0x980eb3be1c291eb7ull}, {"m_none", 0x2762ca0f9a974285ull}, {"m_number", 0x5cff8e1485fed632ull}, {"m_select", 0xd58a3be23075adfeull}, {"m_set", 0x69f59c0f74843eb8ull}, {"m_setcopy", 0xedf0f39201fca04cull}, {"m_swap", 0xc2ba9f8f08c0cb52ull}, {"m_tg4", 0x87f9e45ba9791834ull}, {"m_two", 0xb84a0bdcfe2f19fcull}, {"m_work", 0x7860f7964bcba0f6ull}, {"m_worktwo", 0x9547339b988cd1aeull}}},
{"mix22", R"METAL(#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
union Any { device uint *d; threadgroup uint *t; ulong z; };
struct Tag { Any at; uint kind; }; // 0 none, 1 threadgroup, 2 device
struct W { device uint *d; threadgroup uint *t; Tag g; uint n; device uint *e; };
struct V { uint k; threadgroup uint *t; float4 pad; W w[2]; };
static uint get(Tag g, uint j) { return g.kind == 0 ? j : g.kind == 1 ? g.at.t[j] : g.at.d[j]; }
static void put(Tag g, uint j, uint v) { if (g.kind == 1) g.at.t[j] = v; else if (g.kind == 2) g.at.d[j] = v; }
static uint add(Tag g, uint j, uint v) { return g.kind == 0 ? v : g.kind == 1 ? atomic_fetch_add_explicit((threadgroup atomic_uint *)(g.at.t + j), v, memory_order_relaxed) : atomic_fetch_add_explicit((device atomic_uint *)(g.at.d + j), v, memory_order_relaxed); }
static Tag T(threadgroup uint *t) { Tag g; g.at.t = t; g.kind = 1; return g; }
static Tag D(device uint *d) { Tag g; g.at.d = d; g.kind = 2; return g; }
static Tag None() { Tag g; g.at.d = nullptr; g.kind = 0; return g; }
static Tag up(Tag g, uint n) { if (g.kind == 1) g.at.t += n; else if (g.kind == 2) g.at.d += n; return g; }
static Tag num(Tag g, uint n) { if (g.kind) g.at.z += n * 4ul; return g; }
static Tag cast(Tag g) { if (g.kind == 1) { ulong z = (ulong)g.at.t; g.at.t = (threadgroup uint *)z; } else if (g.kind == 2) { ulong z = (ulong)g.at.d; g.at.d = (device uint *)z; } return g; }
__attribute__((noinline)) static uint get2(thread Tag &g, uint j) { return get(g, j); }
__attribute__((noinline)) static void put2(thread Tag &g, uint j, uint v) { put(g, j, v); }
__attribute__((noinline)) static Tag pick(Tag x, Tag y, uint n) { for (uint j = 0; j < n; j++) { if (get(x, j) & 1) return y; x = j & 1 ? y : up(x, 1); } return x; }
__attribute__((noinline)) static void work(thread W &w, uint n) { for (uint j = 0; j < n; j++) { w.t[j] += w.d[j + 1]; if (w.t[j] & 1) { w.g = T(w.t + 1); w.d = w.e; } else { w.e = w.d + 1; } w.n += get(w.g, j); } }
__attribute__((noinline)) static threadgroup uint *own(W w, uint n) { return n & 1 ? w.t : w.t + (n & 7); }
kernel void f0(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  w.t[((u[k.z])&7)] ^= v.w[((3)&1)].d[((u[j])&7)];
  g = D(bu + ((u[i])&15));
  v.w[0].d = au + ((s)&15);
  s = s * 3 + get(q[((u[j])&3)], ((3)&7));
  put(w.g, ((3)&7), 1);
  q[((u[j])&3)] = num(g, ((j)&3));
  v.w[((s)&1)] = ((u[((u[i])&7)] ^ s) & 1 ? v.w[((u[j])&1)] : v.w[0]);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f1(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  if (g.at.z) s++;
  *((v.w[0].e + ((k.y)&3))) = s;
  w.t = v.t;
  h = D((w.e + ((1)&3)));
  work(w, ((1)&3));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f2(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  put(qq[(u[i])%3], ((1)&7), s);
  g = T(own(v.w[0], ((j)&7)));
  if (u[((k.x)&7)] > 3) {
    s = s * 3 + get(g, ((1)&7));
    *((v.w[((u[j+1])&1)].t + ((u[k.z])&3))) = s;
  } else {
    if (u[((k.y)&7)] == 2) {
      Tag g1 = (u[((j)&7)] == 2 ? h : v.w[((k.x)&1)].g);
      *(v.w[((s)&1)].d) = s;
      g1 = D(w.d);
      if (u[((j)&7)] & 1) {
        Tag g2 = (u[((k.y)&7)] == 2 ? qq[(k.x)%3] : h);
      }
      g1 = T(((u[((2)&7)] ^ s) & 1 ? w.t : tu + 32));
    } else {
      w.t[((u[k.z])&7)] ^= v.w[((j)&1)].d[((u[j])&7)];
    }
    w.d = au + ((2)&15);
    put(w.g, ((k.x)&7), u[j]);
    s += get2(g, ((k.x)&7));
  }
  s = s * 3 + get(qq[(2)%3], ((s)&7));
  q[((k.x)&3)] = T(own(v.w[((3)&1)], ((3)&7)));
  s = s * 3 + get(h, ((u[j+1])&7));
  s += get2(g, ((j)&7));
  s = s * 3 + get(v.w[((u[j])&1)].g, ((3)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f3(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  w1 = (u[((3)&7)] == 2 ? w1 : v.w[((k.y)&1)]);
  q[((3)&3)] = up(g, ((j)&3));
  v.w[0].t[((u[j])&7)] ^= v.w[((u[k.z])&1)].d[((2)&7)];
  s ^= add(g, ((j)&7), u[k.z]);
  put(g, ((3)&7), u[j]);
  Tag g2 = ((u[((u[j])&7)] ^ s) & 1 ? q[((u[j+1])&3)] : g);
  for (uint j = 0; j < 6; j++) {
    q[((u[j])&3)] = up(q[((2)&3)], ((u[k.z])&3));
    w.t[((k.x)&7)] ^= v.w[0].d[((2)&7)];
    q[((j)&3)] = (u[((s)&7)] & 1 ? w.g : q[((u[i])&3)]);
  }
  v.t = v.w[((k.y)&1)].t;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f4(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  if (h.at.z) s++;
  g = (u[((k.x)&7)] == 2 ? v.w[0].g : v.w[0].g);
  q[((k.x)&3)] = ((u[((u[j])&7)] ^ s) & 1 ? v.w[0].g : h);
  if (u[((2)&7)] & 1) {
    g = D(bu + ((u[i])&15));
    h = T(((u[((u[i])&7)] ^ s) & 1 ? v.w[0].t : tu + 32));
    work(w1, ((1)&3));
  } else {
    put(g, ((k.x)&7), 2);
    s = s * 3 + get(v.w[((s)&1)].g, ((j)&7));
    if ((u[((k.x)&7)] ^ s) & 1) {
      Tag g2 = (u[((u[k.z])&7)] == 2 ? g : h);
    } else {
      v.w[0].t = own(v.w[((u[k.z])&1)], ((2)&7));
    }
    v.w[0].d = w.e;
  }
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f5(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  work(w1, ((1)&3));
  s ^= add(w.g, ((u[k.z])&7), k.y);
  for (uint j = 0; j < u[i]; j++) {
    w = (u[((j)&7)] == 2 ? v.w[0] : v.w[0]);
    *(w1.e) = s;
    h = h;
    s = s * 3 + get(h, ((3)&7));
    put(v.w[0].g, ((u[j+1])&7), u[j]);
  }
  if (h.at.z) s++;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f6(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  put2(h, ((1)&7), s);
  v.w[0].d = au + ((s)&15);
  Tag g2 = T(own(w, ((u[j+1])&7)));
  w1.d = v.w[((k.x)&1)].d;
  for (uint j = 0; j < u[i]; j++) {
    put(w.g, ((3)&7), 3);
  }
  s = s * 3 + get(g2, ((u[i])&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f7(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  if (u[((j)&7)] > 3) {
    v.t = (u[((u[j])&7)] & 1 ? w.t : tu + 32);
    w = w;
  } else {
    v.w[((j)&1)].t = (u[((3)&7)] > 3 ? v.w[((s)&1)].t : tu + 32);
    if (u[((k.x)&7)] > 3) {
      for (uint j = 0; j < 4; j++) {
        v = v2;
      }
      for (uint j = 0; j < 6; j++) {
        work(w, ((1)&3));
        h = h;
        for (uint j = 0; j < u[i]; j++) {
          s ^= add(g, ((s)&7), 1);
          s += get2(g, ((u[k.z])&7));
        }
        qq[(u[k.z])%3] = T(v.t);
        v.w[0].d = bu + ((2)&15);
      }
      if (u[((1)&7)] == 2) {
        if (u[((2)&7)] & 1) {
          s = s * 3 + get(g, ((3)&7));
          put2(g, ((1)&7), u[i]);
          w.d = au + ((k.x)&15);
          w.t[((2)&7)] ^= v.w[((j)&1)].d[((k.x)&7)];
        }
        v.w[((s)&1)] = v.w[((j)&1)];
        s = s * 3 + get(g, ((u[k.z])&7));
      } else {
        *(((u[((1)&7)] ^ s) & 1 ? v.w[((s)&1)].d : bu)) = s;
        if (u[((j)&7)] & 1) {
          v2 = v;
          put2(g, ((3)&7), u[i]);
        } else {
          s = s * 3 + get(g, ((u[j+1])&7));
          s ^= add(g, ((k.x)&7), 3);
          g = {};
        }
        v.w[0].g = q[((s)&3)];
        put(v.w[0].g, ((j)&7), j);
      }
    } else {
      s ^= add(h, ((u[k.z])&7), j);
    }
    v.t = ((u[((j)&7)] ^ s) & 1 ? v.w[0].t : tu + 32);
    put2(g, ((1)&7), 2);
  }
  put(g, ((s)&7), u[j]);
  v.w[0].t[((1)&7)] ^= v.w[((1)&1)].d[((u[k.z])&7)];
  if (u[((j)&7)] > 3) {
    put(h, ((2)&7), 1);
    s ^= add(h, ((u[j])&7), k.x);
    s += get2(h, ((u[j+1])&7));
    Tag g1 = up(h, ((1)&3));
  } else {
    g = {};
    v.w[0].t[((u[k.z])&7)] ^= v.w[0].d[((u[k.z])&7)];
    put(q[((3)&3)], ((3)&7), u[j]);
  }
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f8(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  q[((u[i])&3)] = ((u[((u[j+1])&7)] ^ s) & 1 ? g : h);
  s = s * 3 + get(h, ((k.y)&7));
  s = s * 3 + get(h, ((1)&7));
  *((v.w[0].t + ((k.x)&3))) = s;
  w1.g = ((u[((j)&7)] ^ s) & 1 ? qq[(u[k.z])%3] : q[((1)&3)]);
  if (u[((u[j+1])&7)] & 1) {
    q[((1)&3)] = q[((s)&3)];
  } else {
    if (h.at.z) s++;
    for (uint j = 0; j < 4; j++) {
      qq[(j)%3] = T(own(v.w[0], ((k.x)&7)));
      put(v.w[0].g, ((3)&7), u[j]);
    }
    put2(g, ((k.x)&7), 2);
    h = D(bu + ((u[i])&15));
  }
  s = s * 3 + get(w1.g, ((k.y)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f9(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  s += get2(g, ((u[i])&7));
  v.w[((k.x)&1)].d = v.w[0].e;
  s = s * 3 + get(h, ((k.y)&7));
  put2(g, ((j)&7), k.x);
  put(g, ((1)&7), u[j+1]);
  h = None();
  v2 = v;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f10(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  put(h, ((k.x)&7), 3);
  s ^= add(q[((s)&3)], ((k.x)&7), u[j+1]);
  if (u[((j)&7)] & 1) {
    q[((k.y)&3)] = (u[((k.y)&7)] > 3 ? q[((k.y)&3)] : q[((s)&3)]);
    work(w1, ((u[k.z])&3));
    w.t = tu + ((2)&15);
  } else {
    if (g.at.z) s++;
    put2(h, ((u[j])&7), 2);
    s ^= add(g, ((k.x)&7), u[j]);
  }
  g = None();
  v.w[((k.x)&1)] = ((u[((s)&7)] ^ s) & 1 ? v.w[0] : v.w[((1)&1)]);
  *(v.w[((k.y)&1)].t) = s;
  w1.g = pick(q[((u[j+1])&3)], w.g, ((u[j])&3));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f11(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  h = {};
  s ^= add(g, ((u[k.z])&7), s);
  g = {};
  s = s * 3 + get(q[((k.x)&3)], ((s)&7));
  for (uint j = 0; j < 4; j++) {
    q[((1)&3)] = T(v.w[0].t);
    for (uint j = 0; j < k.x; j++) {
      h = {};
      w.t = ((u[((u[i])&7)] ^ s) & 1 ? v.w[((1)&1)].t : tu + 32);
    }
    s += get2(g, ((2)&7));
  }
  w.e = w.e;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f12(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  v.w[((j)&1)].t[((u[j])&7)] ^= v.w[((u[j])&1)].d[((j)&7)];
  work(w, ((2)&3));
  v.w[((1)&1)] = v.w[0];
  s ^= add(v.w[0].g, ((2)&7), j);
  w.t[((3)&7)] ^= w.d[((1)&7)];
  if ((u[((u[j+1])&7)] ^ s) & 1) {
    v.w[0] = v.w[0];
    if (u[((2)&7)] > 3) {
      put(qq[(u[j])%3], ((k.y)&7), k.x);
      put(g, ((u[i])&7), k.x);
      v = v2;
    } else {
      put2(h, ((k.y)&7), u[i]);
      if (u[((3)&7)] & 1) {
        put(h, ((u[k.z])&7), 1);
        for (uint j = 0; j < k.x; j++) {
          put(g, ((j)&7), u[i]);
          *(tu + ((u[k.z])&15)) = s;
        }
        qq[(u[i])%3] = (u[((u[i])&7)] > 3 ? w.g : qq[(u[i])%3]);
        if (g.at.z) s++;
        if (u[((u[j+1])&7)] > 3) {
          put(qq[(k.x)%3], ((u[i])&7), u[k.z]);
        }
      } else {
        s = s * 3 + get(g, ((s)&7));
        Tag g1 = num(g, ((u[k.z])&3));
        put2(g, ((1)&7), u[k.z]);
        put(g, ((u[i])&7), 2);
      }
    }
    put(g, ((u[i])&7), 3);
    v = v2;
    if (g.at.z) s++;
  } else {
    v.w[((2)&1)].d = au + ((k.x)&15);
    h = {};
    if (u[((u[k.z])&7)] == 2) {
      *(v.w[((j)&1)].t) = s;
    } else {
      s = s * 3 + get(g, ((k.y)&7));
      g = (u[((k.y)&7)] & 1 ? h : q[((1)&3)]);
    }
    s ^= add(g, ((u[i])&7), 3);
  }
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f13(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  for (uint j = 0; j < 4; j++) {
    s ^= add(q[((u[j+1])&3)], ((u[j+1])&7), u[i]);
    Tag g1 = T(own(v.w[0], ((s)&7)));
    q[((1)&3)] = up(v.w[((u[j+1])&1)].g, ((u[j])&3));
    if (u[((3)&7)] & 1) {
      *(((u[((u[j])&7)] ^ s) & 1 ? v.w[0].t : tu + 32)) = s;
      q[((3)&3)] = (u[((u[k.z])&7)] > 3 ? g1 : w.g);
    } else {
      if (u[((1)&7)] & 1) {
        *((u[((k.y)&7)] & 1 ? v.w[0].t : tu + 32)) = s;
        put(g, ((s)&7), k.x);
        v.t = (u[((u[k.z])&7)] & 1 ? w.t : tu + 32);
        work(w, ((u[i])&3));
      } else {
        if ((u[((u[k.z])&7)] ^ s) & 1) {
          s = s * 3 + get(v.w[0].g, ((k.y)&7));
          s = s * 3 + get(v.w[0].g, ((j)&7));
          g = {};
        } else {
          v.t = (w.t + ((2)&3));
          put(g, ((k.y)&7), 2);
        }
        for (uint j = 0; j < 6; j++) {
          v.w[((2)&1)].e = bu + ((1)&15);
        }
        for (uint j = 0; j < 4; j++) {
          v.t = w.t;
          g1 = (u[((s)&7)] > 3 ? q[((j)&3)] : h);
        }
      }
    }
  }
  s = s * 3 + get(w.g, ((u[k.z])&7));
  if (u[((u[j+1])&7)] & 1) {
    if (u[((k.y)&7)] == 2) {
      q[((u[i])&3)] = D(v.w[0].e);
      put(h, ((3)&7), u[k.z]);
      if (u[((k.x)&7)] & 1) {
        h = ((u[((1)&7)] ^ s) & 1 ? h : g);
        v2 = v;
        *(v.w[0].t) = s;
        s = s * 3 + get(g, ((u[k.z])&7));
        for (uint j = 0; j < 6; j++) {
          work(w, ((u[i])&3));
          s = s * 3 + get(h, ((k.y)&7));
          s = s * 3 + get(q[((1)&3)], ((s)&7));
          s = s * 3 + get(g, ((k.y)&7));
        }
      } else {
        Tag g2 = D((u[((u[j+1])&7)] & 1 ? w.d : bu));
        put2(g2, ((u[j+1])&7), s);
      }
    } else {
      if (g.at.z) s++;
    }
  }
  s = s * 3 + get(g, ((1)&7));
  s ^= add(v.w[((u[j])&1)].g, ((2)&7), 1);
  s += get2(g, ((3)&7));
  Tag g3 = pick(h, v.w[((1)&1)].g, ((u[k.z])&3));
  put(q[((u[j])&3)], ((3)&7), s);
  if (h.at.z) s++;
  work(w, ((k.y)&3));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f14(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  *((u[((s)&7)] > 3 ? w.d : bu)) = s;
  w.t[((u[j])&7)] ^= v.w[0].d[((u[j])&7)];
  put2(g, ((s)&7), 2);
  s = s * 3 + get(g, ((u[j+1])&7));
  for (uint j = 0; j < u[i]; j++) {
    Tag g2 = D((u[((u[j])&7)] & 1 ? w1.d : bu));
  }
  s = s * 3 + get(h, ((u[j+1])&7));
  if (g.at.z) s++;
  for (uint j = 0; j < u[i]; j++) {
    if ((u[((k.y)&7)] ^ s) & 1) {
      g = D((v.w[((2)&1)].e + ((u[j+1])&3)));
      s = s * 3 + get(v.w[0].g, ((u[k.z])&7));
      if (u[((u[j])&7)] > 3) {
        for (uint j = 0; j < 4; j++) {
          w1 = w;
          put2(h, ((k.y)&7), k.y);
        }
        w1.t[((1)&7)] ^= w.d[((k.y)&7)];
        v.w[((1)&1)].g = num(h, ((s)&3));
        h = None();
        put(w.g, ((u[j])&7), 3);
      } else {
        put(h, ((k.y)&7), k.x);
        Tag g3 = pick(g, q[((j)&3)], ((k.x)&3));
        w.g = g3;
        w1.t[((s)&7)] ^= w1.d[((u[j])&7)];
      }
      v.w[((3)&1)].t[((k.x)&7)] ^= w1.d[((u[i])&7)];
      if (u[((k.x)&7)] == 2) {
        h = {};
      } else {
        if (u[((s)&7)] & 1) {
          h = up(v.w[0].g, ((u[j+1])&3));
          *(tu + ((u[i])&15)) = s;
          g = (u[((u[i])&7)] == 2 ? w.g : w.g);
          *(w1.t) = s;
          if (h.at.z) s++;
        } else {
          work(w, ((u[i])&3));
        }
        *((w.e + ((u[j])&3))) = s;
      }
    }
    s = s * 3 + get(h, ((u[j])&7));
    s ^= add(q[((u[i])&3)], ((3)&7), u[k.z]);
    w1 = (u[((s)&7)] == 2 ? w : w1);
  }
  put(h, ((3)&7), j);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f15(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  if (g.at.z) s++;
  for (uint j = 0; j < 6; j++) {
    Tag g2 = up(qq[(3)%3], ((u[j+1])&3));
    if (u[((s)&7)] == 2) {
      v.w[((u[k.z])&1)] = w1;
      if ((u[((u[k.z])&7)] ^ s) & 1) {
        qq[(s)%3] = cast(h);
        for (uint j = 0; j < u[i]; j++) {
          s = s * 3 + get(g, ((u[j+1])&7));
        }
        put(g, ((s)&7), u[k.z]);
        if (u[((2)&7)] > 3) {
          Tag g3 = T(own(w1, ((3)&7)));
          w.t[((1)&7)] ^= w1.d[((s)&7)];
          h = num(g2, ((j)&3));
        } else {
          w.g = None();
        }
      } else {
        put(w1.g, ((s)&7), u[k.z]);
        v.w[0].t = w.t;
        v.w[0].e = (w.e + ((k.x)&3));
        s = s * 3 + get(v.w[0].g, ((u[j])&7));
      }
      s = s * 3 + get(h, ((u[j])&7));
      if ((u[((3)&7)] ^ s) & 1) {
        Tag g4 = D(bu + ((2)&15));
      }
      put(h, ((u[k.z])&7), 1);
    } else {
      g = (u[((k.y)&7)] == 2 ? h : w1.g);
      work(w1, ((u[j])&3));
    }
  }
  for (uint j = 0; j < 4; j++) {
    w.d = (v.w[((2)&1)].e + ((2)&3));
    if (u[((3)&7)] > 3) {
      g = {};
      s ^= add(qq[(j)%3], ((k.x)&7), k.y);
    }
    put(g, ((k.x)&7), u[j+1]);
    w.d = v.w[0].d;
  }
  g = D((u[((u[k.z])&7)] > 3 ? w.d : bu));
  for (uint j = 0; j < u[i]; j++) {
    Tag g5 = None();
    put(g5, ((j)&7), u[i]);
    s = s * 3 + get(qq[(k.x)%3], ((s)&7));
  }
  for (uint j = 0; j < 6; j++) {
    for (uint j = 0; j < k.x; j++) {
      s = s * 3 + get(h, ((2)&7));
      s = s * 3 + get(h, ((u[j])&7));
      g = ((u[((j)&7)] ^ s) & 1 ? qq[(s)%3] : g);
      v.w[0].d = (v.w[0].e + ((1)&3));
      v.t = v.t;
    }
  }
  put(g, ((3)&7), 3);
  if (u[((2)&7)] & 1) {
    w1.d = au + ((k.x)&15);
    put(w.g, ((k.y)&7), k.x);
  }
  v.t = tu + ((u[j])&15);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f16(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  w.t[((s)&7)] ^= v.w[0].d[((k.x)&7)];
  *((w.t + ((k.x)&3))) = s;
  put(q[((u[j+1])&3)], ((k.y)&7), k.x);
  s += get2(g, ((3)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f17(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  for (uint j = 0; j < u[i]; j++) {
    if (g.at.z) s++;
    if (u[((2)&7)] > 3) {
      g = cast(v.w[((1)&1)].g);
      Tag g2 = D((u[((u[k.z])&7)] == 2 ? v.w[((u[j])&1)].d : bu));
      s = s * 3 + get(h, ((u[j])&7));
    }
    g = {};
  }
  s ^= add(g, ((k.y)&7), 3);
  if (h.at.z) s++;
  v.t = tu + ((u[i])&15);
  qq[(u[i])%3] = (u[((u[k.z])&7)] == 2 ? h : w1.g);
  h = D((v.w[0].e + ((1)&3)));
  put2(h, ((k.y)&7), 2);
  v.t = (v.w[0].t + ((u[k.z])&3));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f18(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  w.d = au + ((k.x)&15);
  if (g.at.z) s++;
  q[((k.x)&3)] = None();
  if (u[((u[j+1])&7)] == 2) {
    put(h, ((2)&7), j);
  } else {
    qq[(u[k.z])%3] = D(((u[((k.x)&7)] ^ s) & 1 ? w.d : bu));
    if (h.at.z) s++;
    if (u[((u[j])&7)] == 2) {
      s = s * 3 + get(h, ((u[k.z])&7));
      s = s * 3 + get(h, ((3)&7));
    } else {
      if ((u[((u[j+1])&7)] ^ s) & 1) {
        s += get2(g, ((1)&7));
        Tag g1 = D(v.w[0].d);
      }
      work(w, ((j)&3));
      put(qq[(j)%3], ((k.y)&7), u[k.z]);
      *(v.w[0].t) = s;
    }
    h = cast(v.w[((1)&1)].g);
  }
  v2 = v;
  if (u[((2)&7)] & 1) {
    s += get2(h, ((j)&7));
    v.w[0] = (u[((k.y)&7)] & 1 ? v.w[0] : w);
    v.w[((1)&1)].g = T(tu + ((2)&15));
    put(h, ((u[i])&7), j);
    if (h.at.z) s++;
  }
  v.w[((1)&1)].t[((u[i])&7)] ^= v.w[0].d[((3)&7)];
  g = T((u[((u[i])&7)] > 3 ? v.w[0].t : tu + 32));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f19(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  if (g.at.z) s++;
  h = {};
  s ^= add(q[((u[j+1])&3)], ((u[k.z])&7), 3);
  s += get2(h, ((k.x)&7));
  v.t = own(v.w[((k.x)&1)], ((3)&7));
  for (uint j = 0; j < 4; j++) {
    h = D(((u[((j)&7)] ^ s) & 1 ? w1.d : bu));
    s = s * 3 + get(g, ((u[i])&7));
  }
  s = s * 3 + get(q[((2)&3)], ((1)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f20(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  if (h.at.z) s++;
  if (u[((1)&7)] & 1) {
    work(w, ((s)&3));
  }
  v.w[0] = v.w[((u[i])&1)];
  put(g, ((s)&7), s);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f21(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  for (uint j = 0; j < 4; j++) {
    if ((u[((k.x)&7)] ^ s) & 1) {
      v.w[((k.y)&1)].d = au + ((k.y)&15);
      s ^= add(h, ((u[k.z])&7), k.x);
      g = D(bu + ((u[j+1])&15));
      v.t = v.t;
      s = s * 3 + get(v.w[0].g, ((j)&7));
    } else {
      if (u[((j)&7)] & 1) {
        if (g.at.z) s++;
        v.t = v.t;
        if (u[((u[i])&7)] == 2) continue;
        put(q[((k.x)&3)], ((u[j+1])&7), u[j+1]);
      }
      put(v.w[((3)&1)].g, ((u[j])&7), u[j+1]);
      put2(g, ((u[i])&7), u[k.z]);
      put(h, ((k.x)&7), 2);
    }
  }
  g = pick(w.g, g, ((k.y)&3));
  v2 = v;
  if (u[((j)&7)] == 2) {
    s = s * 3 + get(h, ((3)&7));
    q[((s)&3)] = num(q[((s)&3)], ((u[j])&3));
    g = D(au + ((u[i])&15));
    h = num(q[((k.x)&3)], ((u[j])&3));
  } else {
    v.w[((3)&1)].g = h;
    put(w.g, ((k.y)&7), u[i]);
  }
  q[((u[i])&3)] = T(w.t);
  put2(g, ((u[k.z])&7), u[k.z]);
  put(q[((k.y)&3)], ((s)&7), j);
  for (uint j = 0; j < 4; j++) {
    if (u[((k.x)&7)] & 1) continue;
  }
  put(w.g, ((u[j])&7), 2);
  s = s * 3 + get(w.g, ((k.x)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f22(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  v.w[0].t[((j)&7)] ^= w.d[((u[k.z])&7)];
  h = {};
  put(g, ((k.y)&7), 3);
  w1.d = (w1.e + ((k.x)&3));
  h = up(g, ((u[k.z])&3));
  put(w1.g, ((j)&7), 2);
  put2(h, ((k.y)&7), u[j+1]);
  if (h.at.z) s++;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f23(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  s ^= add(g, ((2)&7), u[i]);
  v.w[0].t = v.t;
  s ^= add(g, ((u[i])&7), s);
  for (uint j = 0; j < 4; j++) {
    put(g, ((1)&7), k.x);
  }
  g = q[((k.y)&3)];
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
)METAL", {{"f0", 0xf68569be7a594626ull}, {"f1", 0xb64e8aca933702f6ull}, {"f2", 0xbca1e2d2e8d67f95ull}, {"f3", 0xcda425376d103d1cull}, {"f4", 0x18019ca972c4efaaull}, {"f5", 0x42894e5001cc42f8ull}, {"f6", 0x22f5842e4abfc3a7ull}, {"f7", 0x79f50a0346bb5a00ull}, {"f8", 0x4a288112e70ead1cull}, {"f9", 0xee61d1c1e408460cull}, {"f10", 0xe7c0e5bab7871b94ull}, {"f11", 0xf1d425dca78d83a2ull}, {"f12", 0x432bc801f110e742ull}, {"f13", 0xff30f6fae34ab4abull}, {"f14", 0x7fb38701fdd5a735ull}, {"f15", 0x9779388e03da35f2ull}, {"f16", 0x2fe68b51ac0cef6cull}, {"f17", 0x0f2eb6893bebb307ull}, {"f18", 0xfde077cf44ff4c2full}, {"f19", 0x4ee7ea0401d6c539ull}, {"f20", 0xff67b01f61e978f0ull}, {"f21", 0xbc0c8d15424e437aull}, {"f22", 0x9ec6bcea2eda2b54ull}, {"f23", 0x77b7abea785c95faull}}},
{"mix31", R"METAL(#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
union Any { device uint *d; threadgroup uint *t; ulong z; };
struct Tag { Any at; uint kind; }; // 0 none, 1 threadgroup, 2 device
struct W { device uint *d; threadgroup uint *t; Tag g; uint n; device uint *e; };
struct V { uint k; threadgroup uint *t; float4 pad; W w[2]; };
static uint get(Tag g, uint j) { return g.kind == 0 ? j : g.kind == 1 ? g.at.t[j] : g.at.d[j]; }
static void put(Tag g, uint j, uint v) { if (g.kind == 1) g.at.t[j] = v; else if (g.kind == 2) g.at.d[j] = v; }
static uint add(Tag g, uint j, uint v) { return g.kind == 0 ? v : g.kind == 1 ? atomic_fetch_add_explicit((threadgroup atomic_uint *)(g.at.t + j), v, memory_order_relaxed) : atomic_fetch_add_explicit((device atomic_uint *)(g.at.d + j), v, memory_order_relaxed); }
static Tag T(threadgroup uint *t) { Tag g; g.at.t = t; g.kind = 1; return g; }
static Tag D(device uint *d) { Tag g; g.at.d = d; g.kind = 2; return g; }
static Tag None() { Tag g; g.at.d = nullptr; g.kind = 0; return g; }
static Tag up(Tag g, uint n) { if (g.kind == 1) g.at.t += n; else if (g.kind == 2) g.at.d += n; return g; }
static Tag num(Tag g, uint n) { if (g.kind) g.at.z += n * 4ul; return g; }
static Tag cast(Tag g) { if (g.kind == 1) { ulong z = (ulong)g.at.t; g.at.t = (threadgroup uint *)z; } else if (g.kind == 2) { ulong z = (ulong)g.at.d; g.at.d = (device uint *)z; } return g; }
__attribute__((noinline)) static uint get2(thread Tag &g, uint j) { return get(g, j); }
__attribute__((noinline)) static void put2(thread Tag &g, uint j, uint v) { put(g, j, v); }
__attribute__((noinline)) static Tag pick(Tag x, Tag y, uint n) { for (uint j = 0; j < n; j++) { if (get(x, j) & 1) return y; x = j & 1 ? y : up(x, 1); } return x; }
__attribute__((noinline)) static void work(thread W &w, uint n) { for (uint j = 0; j < n; j++) { w.t[j] += w.d[j + 1]; if (w.t[j] & 1) { w.g = T(w.t + 1); w.d = w.e; } else { w.e = w.d + 1; } w.n += get(w.g, j); } }
__attribute__((noinline)) static threadgroup uint *own(W w, uint n) { return n & 1 ? w.t : w.t + (n & 7); }
kernel void f0(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  put2(h, ((u[k.z])&7), j);
  put(g, ((k.x)&7), j);
  put(qq[(u[j])%3], ((2)&7), u[i]);
  s += get2(h, ((j)&7));
  put(g, ((u[j+1])&7), 2);
  h = {};
  *((w.t + ((u[j+1])&3))) = s;
  s ^= add(g, ((u[k.z])&7), 2);
  v.w[0].g = (u[((s)&7)] & 1 ? q[((2)&3)] : h);
  g = D(au + ((3)&15));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f1(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  s ^= add(h, ((u[i])&7), j);
  qq[(1)%3] = ((u[((1)&7)] ^ s) & 1 ? g : v.w[((u[k.z])&1)].g);
  Tag g1 = T(w.t);
  if (u[((u[k.z])&7)] == 2) {
    if (u[((s)&7)] == 2) {
      if (u[((u[i])&7)] > 3) {
        g1 = cast(g1);
        if (u[((j)&7)] > 3) {
        } else {
        }
        h = {};
        for (uint j = 0; j < k.x; j++) {
          s ^= add(h, ((k.y)&7), k.y);
          *((u[((1)&7)] > 3 ? v.w[0].d : bu)) = s;
        }
        g1 = ((u[((u[k.z])&7)] ^ s) & 1 ? v.w[0].g : g1);
      }
    }
    for (uint j = 0; j < 6; j++) {
      q[((2)&3)] = T(tu + ((1)&15));
      w.e = v.w[((k.y)&1)].d;
      if (u[((u[j])&7)] > 3) {
        s += get2(g, ((u[j+1])&7));
        g = D((v.w[((k.y)&1)].e + ((s)&3)));
      } else {
        put2(g1, ((u[k.z])&7), u[j]);
        if (u[((u[i])&7)] & 1) {
          w = v.w[((3)&1)];
          v = v2;
        } else {
          v.t = (u[((1)&7)] > 3 ? v.w[((j)&1)].t : tu + 32);
          Tag g2 = pick(g, q[((u[j])&3)], ((j)&3));
        }
        if (u[((k.x)&7)] & 1) {
          Tag g3 = None();
          w.g = pick(g3, v.w[0].g, ((u[j+1])&3));
          h = D(bu + ((k.x)&15));
          v.w[0].g = pick(h, q[((u[i])&3)], ((k.x)&3));
          w.t = v.t;
        }
      }
      for (uint j = 0; j < 4; j++) {
        g1 = up(g1, ((u[j+1])&3));
        s = s * 3 + get(q[((u[i])&3)], ((3)&7));
        if (u[((1)&7)] == 2) {
          put2(g, ((u[j])&7), s);
          Tag g4 = D(w.e);
        }
        Tag g5 = (u[((u[j+1])&7)] > 3 ? v.w[0].g : h);
        w.t[((k.y)&7)] ^= v.w[0].d[((2)&7)];
      }
    }
  } else {
    g1 = num(v.w[((j)&1)].g, ((s)&3));
    put(g, ((1)&7), u[i]);
    put2(g, ((k.x)&7), k.y);
    put(g1, ((u[j+1])&7), 1);
  }
  s = s * 3 + get(g, ((u[i])&7));
  v.w[0] = v.w[((1)&1)];
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f2(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  q[((u[j])&3)] = T((u[((u[k.z])&7)] > 3 ? v.w[((s)&1)].t : tu + 32));
  s = s * 3 + get(g, ((k.x)&7));
  Tag g2 = D((w.e + ((j)&3)));
  v.w[0].g = up(q[((u[i])&3)], ((2)&3));
  v.t = (v.w[0].t + ((1)&3));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f3(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  *(own(v.w[((2)&1)], ((k.x)&7))) = s;
  put(v.w[0].g, ((3)&7), 1);
  v.w[((k.y)&1)].d = v.w[((2)&1)].d;
  put(h, ((u[j])&7), k.x);
  s = s * 3 + get(q[((2)&3)], ((k.x)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f4(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag g2 = up(g, ((3)&3));
  work(w, ((u[j])&3));
  v.w[((2)&1)].g = D(w1.d);
  put2(g2, ((2)&7), s);
  *(v.w[((s)&1)].d) = s;
  g = (u[((2)&7)] == 2 ? h : v.w[0].g);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f5(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  put2(g, ((k.y)&7), u[i]);
  v = v2;
  put(g, ((1)&7), 3);
  Tag g2 = T((v.w[((2)&1)].t + ((u[j])&3)));
  if (u[((k.y)&7)] > 3) {
    s ^= add(qq[(j)%3], ((u[j+1])&7), s);
    s ^= add(w1.g, ((1)&7), u[j]);
    Tag g3 = g;
  } else {
    s = s * 3 + get(g2, ((3)&7));
    work(w, ((u[j])&3));
    w.d = (v.w[0].e + ((u[i])&3));
    w.t[((j)&7)] ^= w1.d[((u[k.z])&7)];
  }
  v.w[0].g = T(v.w[0].t);
  for (uint j = 0; j < 4; j++) {
    s += get2(h, ((1)&7));
    v.t = tu + ((u[i])&15);
    if (u[((u[j+1])&7)] > 3) {
      h = {};
      put(g, ((3)&7), j);
    } else {
      for (uint j = 0; j < 4; j++) {
        q[((u[i])&3)] = cast(h);
        if (u[((u[j])&7)] == 2) break;
        put(h, ((2)&7), k.y);
        if (u[((2)&7)] > 3) break;
      }
      if (u[((s)&7)] & 1) {
        for (uint j = 0; j < 4; j++) {
          s ^= add(g, ((u[j+1])&7), 2);
          put(q[((1)&3)], ((1)&7), 1);
          v.w[((u[k.z])&1)].t[((j)&7)] ^= w1.d[((k.y)&7)];
          Tag g4 = ((u[((u[k.z])&7)] ^ s) & 1 ? g : q[((2)&3)]);
        }
        Tag g5 = T((w1.t + ((u[j+1])&3)));
        v.w[0] = ((u[((k.y)&7)] ^ s) & 1 ? w : v.w[((u[k.z])&1)]);
      }
    }
    if ((u[((k.x)&7)] ^ s) & 1) {
      for (uint j = 0; j < k.x; j++) {
        v.t = (v.w[0].t + ((u[i])&3));
      }
      q[((1)&3)] = g;
      put2(g2, ((s)&7), 3);
      h = None();
      h = D((u[((u[k.z])&7)] == 2 ? w1.d : bu));
    } else {
      w.g = up(qq[(3)%3], ((1)&3));
      work(w1, ((3)&3));
    }
  }
  s ^= add(q[((s)&3)], ((s)&7), 2);
  s ^= add(g, ((s)&7), k.x);
  s ^= add(h, ((u[i])&7), u[k.z]);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f6(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  s = s * 3 + get(q[((u[j+1])&3)], ((3)&7));
  if (u[((s)&7)] & 1) {
    h = T(tu + ((s)&15));
    v.w[((u[j+1])&1)] = (u[((k.x)&7)] == 2 ? w1 : v.w[((u[k.z])&1)]);
    g = T(tu + ((3)&15));
    if (u[((u[j])&7)] > 3) {
      put(g, ((k.x)&7), u[j+1]);
      g = {};
    } else {
      work(w1, ((u[j+1])&3));
    }
    if (h.at.z) s++;
  }
  v.w[((s)&1)].t[((2)&7)] ^= v.w[((2)&1)].d[((1)&7)];
  w1.e = (u[((u[k.z])&7)] == 2 ? w.d : bu);
  s += get2(g, ((u[j+1])&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f7(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  if (u[((u[j+1])&7)] > 3) {
    if (u[((1)&7)] > 3) {
      s = s * 3 + get(g, ((k.x)&7));
    } else {
      v = v2;
      for (uint j = 0; j < 4; j++) {
        v.t = tu + ((3)&15);
        for (uint j = 0; j < u[i]; j++) {
          put2(h, ((j)&7), u[k.z]);
          g = {};
          w = w1;
        }
        v.w[0].t[((2)&7)] ^= w1.d[((k.x)&7)];
      }
    }
    if ((u[((1)&7)] ^ s) & 1) {
      Tag g2 = None();
      put(q[((u[j])&3)], ((u[k.z])&7), k.y);
      g = {};
      Tag g3 = D(v.w[0].d);
    } else {
      q[((u[j])&3)] = g;
      v.w[((k.x)&1)].e = au + ((s)&15);
      h = {};
      v.w[((1)&1)].t[((s)&7)] ^= w1.d[((2)&7)];
    }
    put2(h, ((u[j+1])&7), 1);
  } else {
    v.w[((u[j+1])&1)].t = v.t;
    g = num(w.g, ((u[j])&3));
  }
  if (h.at.z) s++;
  work(w1, ((u[j+1])&3));
  if (u[((s)&7)] & 1) {
    q[((u[i])&3)] = D(au + ((u[i])&15));
    w1 = (u[((k.y)&7)] & 1 ? v.w[0] : v.w[((2)&1)]);
    for (uint j = 0; j < 4; j++) {
      s ^= add(h, ((2)&7), s);
      v2 = v;
      v.w[0].g = cast(q[((k.x)&3)]);
    }
  } else {
    s = s * 3 + get(h, ((u[j+1])&7));
  }
  g = v.w[((s)&1)].g;
  *(bu + ((2)&15)) = s;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f8(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  for (uint j = 0; j < k.x; j++) {
    if (u[((u[i])&7)] > 3) continue;
  }
  s = s * 3 + get(q[((u[j+1])&3)], ((u[k.z])&7));
  s = s * 3 + get(w1.g, ((u[i])&7));
  s = s * 3 + get(w.g, ((s)&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f9(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  w.g = T((v.w[((1)&1)].t + ((u[i])&3)));
  h = D((u[((j)&7)] > 3 ? w.d : bu));
  put(g, ((1)&7), u[k.z]);
  if ((u[((u[i])&7)] ^ s) & 1) {
    s = s * 3 + get(h, ((j)&7));
    put(q[((k.y)&3)], ((u[j])&7), 1);
    s = s * 3 + get(q[((1)&3)], ((j)&7));
  }
  g = {};
  w = (u[((3)&7)] > 3 ? w : v.w[((u[j+1])&1)]);
  put(q[((3)&3)], ((2)&7), u[j]);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f10(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  g = {};
  s = s * 3 + get(q[((s)&3)], ((s)&7));
  w.d = au + ((u[j])&15);
  v.w[0].e = au + ((u[k.z])&15);
  if (g.at.z) s++;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f11(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  Tag qq[3] = { g, h, g };
  v.w[0] = ((u[((u[j])&7)] ^ s) & 1 ? v.w[0] : v.w[((2)&1)]);
  v.w[0] = (u[((u[i])&7)] & 1 ? v.w[0] : v.w[((u[j])&1)]);
  v.t = v.w[((s)&1)].t;
  h = D(bu + ((u[j+1])&15));
  v2 = v;
  qq[(u[j+1])%3] = pick(v.w[0].g, q[((u[j+1])&3)], ((k.x)&3));
  s ^= add(g, ((u[i])&7), s);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f12(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  h = num(q[((u[j+1])&3)], ((k.y)&3));
  w1.g = T(v.t);
  g = D(au + ((j)&15));
  v.w[0] = v.w[((k.x)&1)];
  if (u[((k.x)&7)] > 3) {
    v.w[0] = (u[((1)&7)] > 3 ? w1 : w1);
  } else {
    v.w[0].t = (v.w[0].t + ((s)&3));
    for (uint j = 0; j < 4; j++) {
      s = s * 3 + get(q[((2)&3)], ((k.x)&7));
      g = T((u[((1)&7)] & 1 ? v.w[0].t : tu + 32));
      w1.g = (u[((u[j])&7)] == 2 ? q[((u[i])&3)] : g);
    }
    s += get2(g, ((u[j])&7));
  }
  for (uint j = 0; j < u[i]; j++) {
    g = {};
    h = T((u[((j)&7)] & 1 ? w.t : tu + 32));
    if (u[((s)&7)] > 3) break;
    Tag g2 = cast(q[((u[k.z])&3)]);
    put(v.w[0].g, ((s)&7), k.y);
  }
  s = s * 3 + get(g, ((2)&7));
  w1.g = ((u[((s)&7)] ^ s) & 1 ? q[((j)&3)] : w.g);
  *(v.w[0].e) = s;
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f13(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  q[((u[k.z])&3)] = num(w1.g, ((u[j])&3));
  g = D(((u[((u[i])&7)] ^ s) & 1 ? w1.d : bu));
  if (u[((k.y)&7)] == 2) {
    v.t = tu + ((s)&15);
    s = s * 3 + get(q[((u[j])&3)], ((u[i])&7));
    w1.d = w.d;
    s ^= add(q[((u[j+1])&3)], ((1)&7), k.y);
  }
  g = {};
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f14(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag g1 = up(v.w[0].g, ((1)&3));
  g = {};
  if (u[((u[i])&7)] & 1) {
    Tag g2 = D((u[((u[j+1])&7)] & 1 ? w.d : bu));
    q[((k.x)&3)] = D(v.w[((u[j])&1)].d);
    if (u[((1)&7)] > 3) {
      v.w[((3)&1)] = w;
      h = up(q[((1)&3)], ((k.x)&3));
      work(w, ((1)&3));
    } else {
      if ((u[((k.y)&7)] ^ s) & 1) {
        put(v.w[((1)&1)].g, ((k.y)&7), s);
        v = v2;
        if (g1.at.z) s++;
        if (u[((u[k.z])&7)] > 3) {
          w.e = ((u[((k.x)&7)] ^ s) & 1 ? w.d : bu);
          g2 = D((v.w[((1)&1)].e + ((u[j])&3)));
        } else {
          s = s * 3 + get(w.g, ((u[i])&7));
          s = s * 3 + get(h, ((k.x)&7));
          v.w[0].e = w.e;
        }
        put(q[((k.x)&3)], ((k.y)&7), 2);
      } else {
        v.w[((1)&1)] = v.w[((u[j])&1)];
        v.w[0].t[((u[j])&7)] ^= v.w[((u[j+1])&1)].d[((u[i])&7)];
        for (uint j = 0; j < k.x; j++) {
          v.t = own(v.w[0], ((s)&7));
          v.w[0].d = v.w[((j)&1)].d;
          work(w, ((k.y)&3));
          v.w[((k.y)&1)].g = num(q[((s)&3)], ((2)&3));
        }
        put(h, ((u[j])&7), 2);
      }
      s ^= add(w.g, ((1)&7), u[j+1]);
    }
    w.e = w.d;
    h = num(h, ((k.x)&3));
  }
  h = g;
  h = ((u[((j)&7)] ^ s) & 1 ? g : g1);
  v.w[0].g = T((u[((u[k.z])&7)] > 3 ? v.w[((s)&1)].t : tu + 32));
  s += get2(g, ((j)&7));
  h = T(w.t);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f15(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  h = D(v.w[((u[j+1])&1)].e);
  if (g.at.z) s++;
  for (uint j = 0; j < 6; j++) {
    h = D((u[((k.x)&7)] == 2 ? v.w[0].d : bu));
    q[((3)&3)] = None();
    for (uint j = 0; j < u[i]; j++) {
      put(h, ((2)&7), 2);
      if (u[((2)&7)] > 3) {
        put(v.w[((u[k.z])&1)].g, ((s)&7), s);
        s += get2(h, ((2)&7));
        put2(h, ((u[j])&7), u[k.z]);
      }
      put(h, ((u[i])&7), u[k.z]);
      v.t = (w.t + ((k.y)&3));
    }
    Tag g2 = pick(g, g, ((u[j])&3));
  }
  work(w1, ((u[j])&3));
  h = T(tu + ((u[i])&15));
  put(h, ((u[k.z])&7), u[k.z]);
  s += get2(g, ((u[k.z])&7));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f16(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  if ((u[((j)&7)] ^ s) & 1) {
    s = s * 3 + get(w.g, ((k.x)&7));
  } else {
    if ((u[((1)&7)] ^ s) & 1) {
      g = ((u[((u[k.z])&7)] ^ s) & 1 ? h : g);
    }
    if (h.at.z) s++;
    s = s * 3 + get(h, ((1)&7));
  }
  put(g, ((s)&7), j);
  *(v.t) = s;
  if (h.at.z) s++;
  put(g, ((u[k.z])&7), u[j]);
  work(w, ((u[j])&3));
  put(h, ((u[j+1])&7), u[k.z]);
  for (uint j = 0; j < 4; j++) {
    for (uint j = 0; j < 4; j++) {
      if (u[((k.x)&7)] & 1) {
        v.w[((2)&1)].t[((u[i])&7)] ^= v.w[((u[i])&1)].d[((k.x)&7)];
        s ^= add(g, ((1)&7), 3);
        if (u[((2)&7)] == 2) {
        } else {
          v.w[0].g = T(v.t);
        }
        Tag g1 = pick(v.w[0].g, v.w[((u[k.z])&1)].g, ((u[i])&3));
        put2(g1, ((3)&7), u[k.z]);
      }
      w.t[((u[k.z])&7)] ^= w.d[((u[i])&7)];
      v.w[0].t = v.t;
      s = s * 3 + get(q[((u[j+1])&3)], ((j)&7));
      if (u[((u[i])&7)] == 2) {
        put(v.w[0].g, ((u[i])&7), u[i]);
        g = up(h, ((u[k.z])&3));
      } else {
        q[((s)&3)] = D(bu + ((u[i])&15));
      }
    }
    put(h, ((u[k.z])&7), u[k.z]);
    v.w[((k.y)&1)].t[((3)&7)] ^= w.d[((k.x)&7)];
    work(w, ((1)&3));
    w = v.w[((3)&1)];
  }
  s = s * 3 + get(h, ((s)&7));
  v.t = (u[((u[j+1])&7)] & 1 ? v.w[0].t : tu + 32);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f17(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  v.t = (u[((u[k.z])&7)] > 3 ? w1.t : tu + 32);
  put(w1.g, ((1)&7), k.y);
  if (u[((1)&7)] == 2) {
    q[((u[i])&3)] = (u[((u[j+1])&7)] & 1 ? g : w.g);
  }
  w1.t = ((u[((1)&7)] ^ s) & 1 ? w1.t : tu + 32);
  if (u[((s)&7)] & 1) {
    v.t = (u[((k.x)&7)] == 2 ? v.w[((k.x)&1)].t : tu + 32);
    w1 = v.w[0];
    s ^= add(v.w[((k.x)&1)].g, ((j)&7), u[j+1]);
  } else {
    s = s * 3 + get(g, ((k.y)&7));
  }
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f18(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  w.g = q[((1)&3)];
  w = (u[((j)&7)] & 1 ? w1 : v.w[0]);
  for (uint j = 0; j < 6; j++) {
    for (uint j = 0; j < u[i]; j++) {
      v.t = (v.w[((u[j])&1)].t + ((u[k.z])&3));
      if (u[((3)&7)] & 1) break;
      put2(h, ((u[j])&7), 1);
      v.w[0].g = D(v.w[0].d);
      put(w.g, ((j)&7), u[k.z]);
    }
    if (u[((3)&7)] == 2) {
      if (g.at.z) s++;
      w.t[((3)&7)] ^= v.w[0].d[((u[k.z])&7)];
      if (u[((k.x)&7)] == 2) {
        s += get2(g, ((s)&7));
        s = s * 3 + get(q[((j)&3)], ((u[j+1])&7));
        g = T((u[((j)&7)] > 3 ? w1.t : tu + 32));
        w = w;
        if (h.at.z) s++;
      }
      if (u[((k.y)&7)] == 2) {
        w = w1;
      } else {
        for (uint j = 0; j < k.x; j++) {
          *((u[((k.y)&7)] & 1 ? w1.t : tu + 32)) = s;
          q[((u[j])&3)] = T(v.t);
          *((u[((u[i])&7)] & 1 ? w1.t : tu + 32)) = s;
          s ^= add(q[((u[k.z])&3)], ((s)&7), 1);
        }
        s ^= add(w.g, ((1)&7), u[k.z]);
        h = D((u[((k.y)&7)] == 2 ? w1.d : bu));
        put(q[((u[j+1])&3)], ((u[j+1])&7), u[i]);
      }
      g = pick(v.w[((j)&1)].g, h, ((u[i])&3));
    } else {
      if (g.at.z) s++;
    }
    work(w, ((u[j+1])&3));
    h = D(bu + ((k.x)&15));
  }
  put(g, ((j)&7), 2);
  h = T((u[((2)&7)] == 2 ? v.w[((u[j+1])&1)].t : tu + 32));
  put2(g, ((2)&7), j);
  work(w1, ((1)&3));
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f19(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = T(tu), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  put(g, ((u[i])&7), j);
  put(g, ((u[j+1])&7), u[j]);
  if (g.at.z) s++;
  for (uint j = 0; j < k.x; j++) {
    put(v.w[0].g, ((u[j])&7), k.x);
    put(q[((3)&3)], ((u[j])&7), k.y);
    v.w[0].e = au + ((k.x)&15);
    v.w[((3)&1)].g = num(w.g, ((3)&3));
    for (uint j = 0; j < k.x; j++) {
      s ^= add(h, ((3)&7), u[k.z]);
      s += get2(h, ((k.x)&7));
      if (u[((1)&7)] > 3) continue;
      s = s * 3 + get(q[((u[j])&3)], ((u[j])&7));
      put2(g, ((3)&7), s);
    }
  }
  v.w[0].d = au + ((u[k.z])&15);
  for (uint j = 0; j < 4; j++) {
    s ^= add(v.w[((2)&1)].g, ((1)&7), u[j+1]);
    v.t = v.w[((u[k.z])&1)].t;
    s ^= add(g, ((1)&7), 3);
    for (uint j = 0; j < u[i]; j++) {
      s += get2(h, ((2)&7));
      put2(h, ((1)&7), s);
    }
    w.t[((s)&7)] ^= v.w[0].d[((1)&7)];
  }
  q[((k.y)&3)] = (u[((1)&7)] > 3 ? q[((j)&3)] : v.w[((u[k.z])&1)].g);
  v.w[((1)&1)].t[((u[k.z])&7)] ^= v.w[0].d[((k.x)&7)];
  put(g, ((u[j+1])&7), u[k.z]);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f20(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = T(tu + 5), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  for (uint j = 0; j < 4; j++) {
    for (uint j = 0; j < 4; j++) {
      put(h, ((j)&7), u[j]);
      if (u[((u[j])&7)] == 2) {
        w = v.w[0];
        w1 = w;
        w1.t[((2)&7)] ^= w1.d[((k.x)&7)];
        put2(h, ((u[j+1])&7), 3);
      }
    }
    w1.t = w1.t;
    s ^= add(g, ((j)&7), u[i]);
    if (u[((s)&7)] & 1) continue;
  }
  Tag g2 = ((u[((1)&7)] ^ s) & 1 ? g : g);
  h = None();
  s ^= add(w.g, ((j)&7), 2);
  s += get2(g, ((3)&7));
  g = {};
  h = {};
  put(q[((u[k.z])&3)], ((2)&7), 2);
  h = T(v.w[((u[j+1])&1)].t);
  put(g2, ((u[j])&7), k.y);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f21(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  for (uint j = 0; j < u[i]; j++) {
    put(w.g, ((2)&7), j);
  }
  v.t = own(v.w[((u[j])&1)], ((s)&7));
  w.g = q[((1)&3)];
  g = ((u[((2)&7)] ^ s) & 1 ? q[((u[k.z])&3)] : g);
  put2(g, ((k.x)&7), u[j+1]);
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f22(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = None(), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  Tag qq[3] = { g, h, g };
  v.w[0].g = up(g, ((j)&3));
  for (uint j = 0; j < u[i]; j++) {
    for (uint j = 0; j < 4; j++) {
      put(g, ((k.x)&7), u[j]);
      w.g = g;
      s += get2(g, ((s)&7));
    }
    put(q[((2)&3)], ((2)&7), 1);
    *(own(v.w[0], ((k.x)&7))) = s;
    *(v.w[((u[k.z])&1)].t) = s;
  }
  for (uint j = 0; j < u[i]; j++) {
    s = s * 3 + get(v.w[0].g, ((u[i])&7));
    put(q[((u[i])&3)], ((u[i])&7), 2);
    if (u[((1)&7)] == 2) continue;
    if (u[((k.x)&7)] == 2) {
      s = s * 3 + get(qq[(1)%3], ((s)&7));
      put(v.w[((3)&1)].g, ((u[i])&7), j);
      put(qq[(u[j])%3], ((3)&7), u[j]);
      s += get2(g, ((k.y)&7));
      w = w;
    } else {
      work(w, ((k.x)&3));
      v.w[((3)&1)] = v.w[((3)&1)];
      if (u[((u[j+1])&7)] & 1) {
        v2 = v;
        v.w[0].t[((u[j+1])&7)] ^= v.w[0].d[((k.x)&7)];
        v.t = own(v.w[0], ((u[k.z])&7));
      } else {
        s = s * 3 + get(g, ((u[i])&7));
        w.d = ((u[((1)&7)] ^ s) & 1 ? v.w[0].d : bu);
      }
    }
  }
  put(h, ((1)&7), k.y);
  for (uint j = 0; j < 6; j++) {
    v.w[0].t[((k.x)&7)] ^= v.w[0].d[((3)&7)];
    s += get2(g, ((k.x)&7));
    v.w[0].t[((u[j+1])&7)] ^= v.w[0].d[((u[j+1])&7)];
    s = s * 3 + get(h, ((j)&7));
  }
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
kernel void f23(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]]) {
  threadgroup uint *tu = (threadgroup uint *)tg; device uint *au = (device uint *)a, *bu = (device uint *)b; for (uint z = 0; z < 4096; z++) tu[z] = z * 7 + 1; uint s = 1, j = 1;
  Tag g = D(au), h = D(bu), q[4]; for (uint z = 0; z < 4; z++) { if (u[z] & 1) q[z] = T(tu + z * 8); else if (u[z] & 2) q[z] = D(au + z); else q[z] = None(); }
  W w = { au, tu + 40, g, 0, bu + 3 }; V v; v.k = 1; v.t = tu + 64; v.pad = 1; v.w[0] = w; v.w[1] = { bu + 9, tu + 80, h, 1, au + 90 }; V v2 = v;
  W w1 = { au + 1, tu + 1, h, 5, bu };
  v.t = v.t;
  work(w1, ((1)&3));
  if (h.at.z) s++;
  s = s * 3 + get(h, ((u[j])&7));
  s ^= add(g, ((u[k.z])&7), u[k.z]);
  w1.g = cast(g);
  q[((u[k.z])&3)] = T(v.w[0].t);
  w.t[((u[j])&7)] ^= v.w[0].d[((3)&7)];
  w1.t = (w1.t + ((2)&3));
  for (uint j = 0; j < k.x; j++) {
    for (uint j = 0; j < u[i]; j++) {
      g = q[((1)&3)];
    }
    s = s * 3 + get(w1.g, ((2)&7));
    v.w[0] = (u[((k.x)&7)] > 3 ? v.w[((u[i])&1)] : v.w[0]);
  }
  put(g, 1, s); bu[600] = s; for (uint z = 0; z < 256; z++) bu[700 + z] = tu[z];
}
)METAL", {{"f0", 0xfac110f2591aa50bull}, {"f1", 0x522b74a0a64b012aull}, {"f2", 0xe5a22fe6c6f49098ull}, {"f3", 0x2e96bd30a91cc979ull}, {"f4", 0x3009da3d5b3977a8ull}, {"f5", 0xdc12ea4b98cecf1dull}, {"f6", 0x3a1f5ad5faa4c602ull}, {"f7", 0xce2623516ed5375dull}, {"f8", 0x387f6702a5b2fc82ull}, {"f9", 0xa17fb114397de1c0ull}, {"f10", 0xd70f4ebd6ce3355full}, {"f11", 0x6f3dac1c20b198b3ull}, {"f12", 0xcfea6dc30e456a34ull}, {"f13", 0xad36d28dac225f19ull}, {"f14", 0x8c6753a85325d0faull}, {"f15", 0x2e98c750fac3c874ull}, {"f16", 0x3ebe03124f610a4full}, {"f17", 0x2222fcfe0849d2cbull}, {"f18", 0x67e78ac76800e08dull}, {"f19", 0x3684c377bb5166bcull}, {"f20", 0xbaba43e50b851e9bull}, {"f21", 0xd4f99c6f6ba1628bull}, {"f22", 0xf69e821f0b005f0full}, {"f23", 0x14e6dd5d044b88bdull}}},
