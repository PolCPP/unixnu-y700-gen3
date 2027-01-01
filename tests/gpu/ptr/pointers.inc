// SPDX-License-Identifier: MIT
// "own": three kernels written by hand; "4", "20", "25": fuzz.py with that seed and 24. Behind each source the sums an Apple M3 gets.
{"own", R"METAL(#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct S1 { device M *x; device M *y; }; struct S2 { uint k; device M *x; float4 v; device M *y; }; struct S3 { S1 s[2]; S2 t; device M *x; device M *y; };
struct S4 { device M *l[8]; device M *x; device M *y; }; struct S5 { float4 pad[3]; device M *x; device M *y; };
static M val(uint i) { return { float4(i), float4(i+1), float4(i+2), float4(i+3) }; }
static uint side(uint x) { return x * 7u + 3u; }
__attribute__((noinline)) static device M *h1(device M *p, device M *q, device uint *u, uint n) { for (uint j = 0; j < n; j++) { if (u[j] == 5) return p + j; if (u[j] == 6) { q += 2; continue; } p = q + u[j]; } return n > 3 ? q : p; }
__attribute__((noinline)) static S1 h2(thread S1 &s, device M *q, uint n) { S1 t = s; if (n & 1) { s.x = q; t.y = s.x + 1; } else t.x = t.y; return t; }
__attribute__((noinline)) static void h3(thread S1 *s, uint n, uint i) { for (uint j = 0; j < n; j++) { s[j & 3].x[i] = val(j); s[j & 3].y = s[(j + 1) & 3].x; } }
static device M &h4(device M *p, uint n) { return p[n]; }
__attribute__((noinline)) static void h5(device M *p, uint n) { if (n > 8) return; p->a = float4(n); }

// what wrote to an address nobody had set: a struct of pointers copied out of memory, one replaced under a condition, the first one used otherwise
kernel void f0(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) { S1 t = *g; t = t; if (l) t.y = a; (t.y + 3)->b = float4(9); }
kernel void f1(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) { S1 t = *g; t = t; if (k.x == 5) t.y = a; (t.y + 3)->b = float4(8); }
kernel void f2(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) { S1 t = *g; for (uint j = 0; j < k.x; ++j) { (t.y + j)->b = float4(j); if (j == k.y) t.y = b; if (j == k.z) t = *g; } }
)METAL", {{"f0", 0x2e362fec38f2beb2ull}, {"f1", 0xea7bf79553059fbaull}, {"f2", 0xb5d1eea2308b5a0eull}}},
{"4", R"METAL(#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct S1 { device M *x; device M *y; }; struct S2 { uint k; device M *x; float4 v; device M *y; }; struct S3 { S1 s[2]; S2 t; device M *x; device M *y; };
struct S4 { device M *l[8]; device M *x; device M *y; }; struct S5 { float4 pad[3]; device M *x; device M *y; };
static M val(uint i) { return { float4(i), float4(i+1), float4(i+2), float4(i+3) }; }
static uint side(uint x) { return x * 7u + 3u; }
__attribute__((noinline)) static device M *h1(device M *p, device M *q, device uint *u, uint n) { for (uint j = 0; j < n; j++) { if (u[j] == 5) return p + j; if (u[j] == 6) { q += 2; continue; } p = q + u[j]; } return n > 3 ? q : p; }
__attribute__((noinline)) static S1 h2(thread S1 &s, device M *q, uint n) { S1 t = s; if (n & 1) { s.x = q; t.y = s.x + 1; } else t.x = t.y; return t; }
__attribute__((noinline)) static void h3(thread S1 *s, uint n, uint i) { for (uint j = 0; j < n; j++) { s[j & 3].x[i] = val(j); s[j & 3].y = s[(j + 1) & 3].x; } }
static device M &h4(device M *p, uint n) { return p[n]; }
__attribute__((noinline)) static void h5(device M *p, uint n) { if (n > 8) return; p->a = float4(n); }
kernel void f0(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S4 s1;
  s1.x = b; s1.y = ((u[3] & 1) ? a : a);
  S3 s2;
  s2.x = s1.x; s2.y = ((u[k.z]&7) < k.y ? s1.x : b);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (a + (u[k.z]&7))->b = float4((u[k.z]&7));
  (s1.y + u[i])->b = float4(i);
  device M *p3 = b;
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1.y = ((u[u[i]] & 1) ? g0.y : a);
}
kernel void f1(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  device M *q1[4]; for (uint j = 0; j < 4; j++) q1[j] = a;
  device M *q2[2]; for (uint j = 0; j < 2; j++) q2[j] = q1[(i)%4];
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(u[l]);
  device M *p3 = b;
  if (k.y > 2) {
    p3 = q1[(u[l])%4];
    for (uint j = k.w; j < u[i]; j++) {
      a[l] = val(i);
    }
    device M *p4 = h1(a, p3, u, j);
  }
}
kernel void f2(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = &h4(a, j);
  device M *q2[4]; for (uint j = 0; j < 4; j++) q2[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  b[k.y] = val(j);
  q1[(k.y)%8] = g0.x;
  for (uint j = 0; j < u[i]; j++) {
    if ((u[k.z]&7) < k.y) {
      switch (u[u[l]]) { case 0: g0.y[i] = val(1); break; case 5: { 
        (g0.y + l)->b = float4(u[i]);
        if (u[i] == (u[k.z]&7)) {
          if (j < k.y) return;
        } else {
          device M *p3 = (u[l] == (u[k.z]&7) ? a : q2[(3)%4]);
        }
        (q1[(0)%8] + l)->b = float4(j);
        (a + i)->b = float4(u[l]);
      } break; default: break; }
      device M *p4 = (l > 2 ? g0.y : q2[((u[k.z]&7))%4]);
      device M *p5 = b;
      (g0.x + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(k.y);
      h5(((u[3] & 1) ? b : p4), j);
    }
    q2[(l)%4] = (g0.x + 3);
    g0.x = ((u[i] & 1) ? b : b);
    if (0 < k.y) {
      for (uint j = k.w; j < 4; j++) {
        device M *p6 = a;
        g0.y = ((u[k.x] & 1) ? g0.x : p6);
        if (0 > 2) {
          device M *p7 = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y ? p6 : g0.x);
          if (3 > 2) continue;
          (g0.x + u[i])->b = float4(k.x);
        }
        (g0.x + k.x)->b = float4(3);
      }
      device M *p8 = ((u[u[i]] & 1) ? g0.x : q1[(l)%8]);
      g0.y = (p8 + u[i]);
    } else {
      q2[(l)%4] = q2[(0)%4];
      if ((u[k.x] & 1)) {
        if (3 < k.y) return;
      }
    }
  }
  g0.y[3] = val((u[k.z]&7));
}
kernel void f3(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = b; s1.y = (u[i] == u[i] ? a : a);
  device M *q2[4]; for (uint j = 0; j < 4; j++) q2[j] = ((u[k.z]&7) < k.y ? s1.y : b);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  for (uint j = k.w; j < 8; j++) {
    for (uint j = 0; j < 32; j++) {
      h3(w, i, l);
    }
    (b + l)->b = float4(k.x);
    if (u[3] == 0) {
      switch (u[u[i]]) { case 0: q2[(l)%4][i] = val(1); break; case 5: { 
        h5((q2[(i)%4] + j), k.x);
      } break; default: break; }
      s1 = s1;
      h5(q2[(l)%4], 3);
    }
  }
  s1.y = s1.y;
  s1 = s1;
  s1 = s1;
  b[l] = val(k.x);
}
kernel void f4(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  device M *q1[4]; for (uint j = 0; j < 4; j++) q1[j] = (i > 2 ? a : a);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = k.w; j < 32; j++) {
    a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(k.x);
    if ((u[u[i]] & 1)) {
      if (u[u[l]] == k.x) {
        if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) break;
        if ((u[3] & 1)) {
          (a + k.x)->b = float4(k.x);
          (q1[(0)%4] + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(u[l]);
          a[u[l]] = val(k.x);
        }
      } else {
        device M *p2 = b;
      }
      if (k.x > 2) {
        (q1[(j)%4] + i)->b = float4((u[k.z]&7));
        device M *p3 = q1[(k.x)%4];
        for (uint j = k.w; j < u[i]; j++) {
          if ((u[k.z]&7) < k.y) return;
        }
        h5(a, (u[k.z]&7));
      }
      (q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%4] + 3)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    }
    for (uint j = k.w; j < u[i]; j++) {
      (a + j)->b = float4(j);
    }
    for (uint j = 0; j < 4; j++) {
      a[3] = val(u[l]);
      for (uint j = 0; j < u[i]; j++) {
        (b + j)->b = float4(u[i]);
        q1[(k.x)%4] = a;
      }
    }
    (q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%4] + l)->b = float4((u[k.z]&7));
  }
  for (uint j = 0; j < 4; j++) {
    for (uint j = 0; j < 32; j++) {
      (q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%4] + k.x)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
      q1[(l)%4] = a;
      if (u[3] == u[l]) {
        h3(w, l, l);
        q1[(3)%4][atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val((u[k.z]&7));
        if (u[l] < k.y) {
          (a + 0)->b = float4(3);
          b[u[l]] = val(k.x);
        } else {
          q1[(u[i])%4][i] = val(3);
        }
        device M *p4 = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y ? b : b);
        (b + u[i])->b = float4(3);
      } else {
        device M *p5 = q1[((u[k.z]&7))%4];
      }
      if ((u[u[l]] & 1)) break;
      device M *p6 = a;
    }
  }
  (a + (u[k.z]&7))->b = float4(k.x);
  device M *p7 = q1[(l)%4];
  p7 = b;
  b[(u[k.z]&7)] = val(3);
}
kernel void f5(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S4 s1;
  s1.x = a; s1.y = (u[l] < k.y ? b : b);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = a;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = k.w; j < 32; j++) {
    if ((u[u[l]] & 1)) {
      if (k.x > 2) return;
      if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
        a[i] = val(j);
        if ((u[i] & 1)) {
          s1.x = h1(a, s1.x, u, k.x);
        } else {
          q2[(3)%32][j] = val(u[l]);
          s1 = s1;
        }
        if ((u[l] & 1)) continue;
      } else {
        for (uint j = k.w; j < k.x; j++) {
          if (u[i] == j) return;
        }
        if (3 < k.y) return;
      }
      if ((u[(u[k.z]&7)] & 1)) {
        (s1.y + l)->b = float4(k.x);
        a[(u[k.z]&7)] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        a[3] = val(l);
      }
      device M *p3 = q2[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32];
      device M *p4 = (s1.x + l);
    }
    (b + i)->b = float4(l);
    s1 = s1;
    (a + j)->b = float4(k.y);
  }
  s1.x = b;
  (s1.y + j)->b = float4(u[i]);
  threadgroup_barrier(mem_flags::mem_threadgroup);
}
kernel void f6(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S4 s1;
  s1.x = a; s1.y = (a + (u[k.z]&7));
  S5 s2;
  s2.x = (s1.y + k.y); s2.y = (s1.x + j);
  device M *q3[32]; for (uint j = 0; j < 32; j++) q3[j] = s2.x;
  device M *q4[2]; for (uint j = 0; j < 2; j++) q4[j] = h1(a, a, u, 3);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1 = s1;
  s2 = s2;
  for (uint j = k.w; j < 32; j++) {
    (a + j)->b = float4((u[k.z]&7));
    if (u[j] == 3) {
      s1.x = h1(b, a, u, i);
      (s1.x + k.x)->b = float4((u[k.z]&7));
    }
    for (uint j = k.w; j < k.x; j++) {
      s2.x = (u[u[i]] == u[i] ? a : s2.x);
      (a + (u[k.z]&7))->b = float4((u[k.z]&7));
    }
    if (k.x < k.y) {
      if (l < k.y) {
        if ((u[3] & 1)) {
          s2 = s2;
        }
        for (uint j = 0; j < u[i]; j++) {
          (b + j)->b = float4(u[i]);
          h3(w, 3, l);
          s1.y = (k.y > 2 ? q4[(0)%2] : q4[(0)%2]);
        }
        device M *p5 = s1.x;
      }
      device M *p6 = b;
      device M *p7 = (q4[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%2] + j);
    }
  }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s2.y = (j < k.y ? a : b);
}
kernel void f7(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = b;
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = (u[l] < k.y ? b : a);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = 0; j < 4; j++) {
    for (uint j = k.w; j < 4; j++) {
      if (j > 2) break;
    }
    for (uint j = k.w; j < 32; j++) {
      g0.x = (g0.x + 3);
      g0 = g0;
      if (j > 2) {
        (g0.x + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        (b + j)->b = float4(i);
        g0.y = q2[(u[i])%32];
        if (u[0] == 0) break;
      }
      for (uint j = 0; j < 4; j++) {
        a[k.x] = val(l);
        q1[((u[k.z]&7))%8] = g0.y;
      }
      for (uint j = k.w; j < 8; j++) {
        h5(h2(g0, g0.x, u[i]).x, j);
        g0.y = (u[j] == k.y ? a : a);
        h5(b, 3);
        (q1[(l)%8] + k.y)->b = float4((u[k.z]&7));
      }
    }
    g0.y = q1[(3)%8];
    g0.y = g0.y;
  }
  q2[((u[k.z]&7))%32] = &h4(g0.y, l);
  if (u[i] > 2) {
    g0 = g0;
    if (l > 2) {
      if (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == atomic_fetch_add_explicit(at,1u,memory_order_relaxed)) {
        (b + k.y)->b = float4(u[i]);
        g0 = g0;
        g0 = g0;
        q2[(j)%32] = a;
      } else {
        for (uint j = 0; j < 4; j++) {
          g0.y[i] = val(0);
          (a + j)->b = float4(k.x);
        }
      }
      (b + 3)->b = float4(i);
      switch (u[u[i]]) { case 0: g0.x[i] = val(1); break; case 5: { 
        device M *p3 = a;
      } break; default: break; }
      switch (u[3]) { case 0: q2[(3)%32][i] = val(1); break; case 5: { 
        (b + l)->b = float4(u[l]);
        g0.x = g0.y;
      } break; default: break; }
    }
    switch (u[i]) { case 0: b[i] = val(1); break; case 5: { 
      if (0 < k.y) {
        if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
          g0 = g0;
          q2[(k.x)%32][u[l]] = m[(0)&31]; m[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&31] = b[i];
          b[3] = val((u[k.z]&7));
        }
        if (u[(u[k.z]&7)] == 3) {
          a[0] = val(u[l]);
          g0.y = b;
          device M *p4 = q2[(0)%32];
        }
        q1[(0)%8] = a;
      }
      q2[(k.y)%32] = (q1[(0)%8] + u[l]);
    } break; default: break; }
  } else {
    (a + k.y)->b = float4(3);
    q1[(i)%8] = h2(g0, g0.x, atomic_fetch_add_explicit(at,1u,memory_order_relaxed)).x;
  }
  (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  h5((k.x > 2 ? a : b), k.y);
  g0.y[(u[k.z]&7)] = val(j);
}
kernel void f8(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S5 s1 = {};
  s1.x = a; s1.y = ((u[k.z]&7) > 2 ? a : a);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p2 = (a + 3);
  for (uint j = k.w; j < 32; j++) {
    (b + u[i])->b = float4(u[i]);
    a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(3);
    p2 = h1(p2, s1.y, u, k.x);
  }
  device M *p3 = a;
  if (0 < k.y) {
    s1 = s1;
  }
  s1 = s1;
}
kernel void f9(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = b;
  device M *q2[2]; for (uint j = 0; j < 2; j++) q2[j] = h1(b, b, u, u[i]);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (a + (u[k.z]&7))->b = float4(0);
  q2[(3)%2][j] = val(u[l]);
  for (uint j = 0; j < 4; j++) {
    q1[(k.x)%8] = h1(q2[(j)%2], b, u, u[l]);
    (a + j)->b = float4(3);
  }
  switch (u[k.x]) { case 0: a[i] = val(1); break; case 5: { 
    if (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == u[l]) {
      h5((a + k.x), i);
      for (uint j = k.w; j < 8; j++) {
        for (uint j = k.w; j < u[i]; j++) {
          q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8] = (u[l] == 0 ? a : a);
        }
      }
      device M *p3 = (k.y > 2 ? b : q2[(u[i])%2]);
      for (uint j = k.w; j < 32; j++) {
        device M *p4 = a;
        device M *p5 = &h4(b, u[i]);
        p3[k.y] = val((u[k.z]&7));
      }
    } else {
      (q2[(0)%2] + u[l])->b = float4(j);
      (b + j)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    }
    if (j < k.y) {
      if (u[k.y] == u[i]) {
        for (uint j = k.w; j < u[i]; j++) {
          q1[(u[i])%8][k.y] = val(k.x);
          (q1[(u[l])%8] + u[i])->b = float4(0);
          h5(((u[j] & 1) ? b : q2[(k.x)%2]), 3);
        }
      }
    } else {
      q2[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%2][(u[k.z]&7)] = val((u[k.z]&7));
      (a + 3)->b = float4(j);
      if (u[u[i]] == 0) return;
      if (u[0] == u[i]) return;
    }
  } break; default: break; }
  device M *p6 = h1(q2[(u[l])%2], a, u, l);
}
kernel void f10(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S1 s1 = {};
  s1.x = h1(a, b, u, (u[k.z]&7)); s1.y = h1(a, a, u, 0);
  S5 s2;
  s2.x = h2(s1, s1.y, i).x; s2.y = h1(s1.x, s1.y, u, u[i]);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s2.x = (b + i);
  if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y) {
    for (uint j = k.w; j < 4; j++) {
      for (uint j = k.w; j < u[i]; j++) {
        b[u[i]] = val(0);
        device M *p3 = h2(s1, a, u[l]).x;
        w[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&3] = s1; h3(w, atomic_fetch_add_explicit(at,1u,memory_order_relaxed), i);
        if ((u[l] & 1)) break;
      }
    }
  }
  s1 = s1;
  s2 = s2;
}
kernel void f11(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S4 s1 = {};
  s1.x = (3 < k.y ? a : a); s1.y = b;
  S5 s2 = {};
  s2.x = ((u[u[i]] & 1) ? b : b); s2.y = h1(s1.y, b, u, l);
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = b;
  device M *q4[8]; for (uint j = 0; j < 8; j++) q4[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  q3[(0)%2][j] = m[(3)&7]; m[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&7] = b[3];
  h3(w, i, l);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  h3(w, u[l], l);
  device M *p5 = q4[(3)%8];
  switch (u[(u[k.z]&7)]) { case 0: q4[(i)%8][i] = val(1); break; case 5: { 
    for (uint j = k.w; j < k.x; j++) {
      s1 = s1;
    }
    if (l < k.y) {
      s1 = s1;
      s2.x = p5;
      device M *p6 = q3[(u[l])%2];
      if (u[i] == 3) {
        p5 = (s2.x + i);
        h3(w, i, l);
        p6 = (s2.y + u[l]);
        h5(p6, (u[k.z]&7));
      }
      p6 = (a + 0);
    }
    q3[(u[i])%2] = q3[(k.x)%2];
    (b + k.y)->b = float4(u[l]);
  } break; default: break; }
}
kernel void f12(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S5 s1 = {};
  s1.x = (a + k.y); s1.y = a;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  a[k.y] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  b[(u[k.z]&7)] = m[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&3]; m[(k.y)&3] = s1.x[u[l]];
  b[(u[k.z]&7)] = val((u[k.z]&7));
  s1.x = h1(s1.y, b, u, i);
  s1.x[u[l]] = val(u[l]);
  (s1.y + 3)->b = float4((u[k.z]&7));
  b[i] = val(3);
}
kernel void f13(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S2 s1;
  s1.x = (a + k.y); s1.y = (b + k.x);
  S4 s2;
  s2.x = s1.x; s2.y = (s1.y + 0);
  device M *q3[32]; for (uint j = 0; j < 32; j++) q3[j] = h1(b, b, u, j);
  device M *q4[32]; for (uint j = 0; j < 32; j++) q4[j] = (a + i);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1.y = a;
  q3[((u[k.z]&7))%32][(u[k.z]&7)] = m[(l)&31]; m[(i)&31] = g0.x[3];
  q4[(k.y)%32][u[l]] = val(u[i]);
  (a + k.y)->b = float4(j);
  s1.x[(u[k.z]&7)] = val(k.x);
  for (uint j = k.w; j < u[i]; j++) {
    g0 = g0;
  }
  (b + j)->b = float4(l);
  (q4[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32] + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(k.y);
}
kernel void f14(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = b; s1.y = (a + (u[k.z]&7));
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = ((u[j] & 1) ? a : a);
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p4 = (u[k.x] == l ? a : q3[(3)%8]);
  for (uint j = 0; j < 32; j++) {
    for (uint j = k.w; j < 4; j++) {
      g0.y[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
      g0 = g0;
      (g0.x + u[i])->b = float4(3);
      p4 = g0.y;
      p4[3] = val(k.y);
    }
    s1.y = b;
  }
  b[3] = val(u[i]);
  g0 = g0;
  device M *p5 = g0.x;
  p4[k.x] = val((u[k.z]&7));
}
kernel void f15(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S3 s1;
  s1.x = (b + atomic_fetch_add_explicit(at,1u,memory_order_relaxed)); s1.y = a;
  S2 s2;
  s2.x = (b + j); s2.y = (j < k.y ? b : a);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = 0; j < k.x; j++) {
    s2 = s2;
    if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
      h5(a, j);
      h3(w, i, l);
      device M *p3 = s2.y;
      for (uint j = 0; j < 32; j++) {
        s2.x = s1.y;
        if ((u[i] & 1)) {
          s1.y = (s1.y + (u[k.z]&7));
          s2.x[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(k.x);
          s2.y = (p3 + l);
        }
        if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y) {
          a[j] = val(0);
          s1 = s1;
          (b + (u[k.z]&7))->b = float4(u[i]);
        }
      }
      if (u[l] == 3) return;
    } else {
      s1.x[k.x] = val(j);
      if (u[u[i]] == u[l]) return;
    }
    if ((u[k.x] & 1)) {
      for (uint j = k.w; j < 32; j++) {
        s2.x[0] = val((u[k.z]&7));
        for (uint j = k.w; j < 8; j++) {
        }
        if (3 > 2) {
          s1.x = b;
          device M *p4 = ((u[l] & 1) ? a : a);
        }
        (s1.x + u[i])->b = float4(k.y);
      }
    }
    if (u[i] < k.y) {
      s2.x[(u[k.z]&7)] = val(k.x);
    }
    for (uint j = k.w; j < 32; j++) {
      (s1.y + 0)->b = float4(j);
    }
  }
  device M *p5 = (k.y < k.y ? b : s1.x);
  s1 = s1;
  p5 = h1(b, s1.y, u, 3);
}
kernel void f16(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = b;
  device M *q2[2]; for (uint j = 0; j < 2; j++) q2[j] = ((u[l] & 1) ? a : b);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  for (uint j = 0; j < 32; j++) {
    (q1[(k.y)%8] + j)->b = float4(3);
    q1[(k.x)%8][i] = val(0);
    device M *p3 = (g0.x + 3);
  }
}
kernel void f17(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 s1;
  s1.x = &h4(a, (u[k.z]&7)); s1.y = ((u[k.y] & 1) ? a : b);
  S1 s2 = {};
  s2.x = ((u[k.z]&7) < k.y ? b : s1.x); s2.y = b;
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = (a + 0);
  device M *q4[2]; for (uint j = 0; j < 2; j++) q4[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s2.y = &h4(q4[(0)%2], j);
  switch (u[3]) { case 0: a[i] = val(1); break; case 5: { 
    q4[(k.y)%2] = a;
    if (3 < k.y) {
      a[k.y] = val(i);
      device M *p5 = b;
      device M *p6 = (s2.y + atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    }
  } break; default: break; }
  s2.y = b;
  device M *p7 = ((u[0] & 1) ? a : q4[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%2]);
  switch (u[0]) { case 0: q4[(j)%2][i] = val(1); break; case 5: { 
    if (u[j] == k.x) {
      for (uint j = 0; j < 4; j++) {
        p7 = q3[(j)%2];
      }
      device M *p8 = s1.x;
      if (u[3] == 3) return;
      if ((u[3] & 1)) {
        s1.x = b;
        p7[u[l]] = val(j);
      }
      q3[(k.y)%2] = (3 < k.y ? b : p8);
    }
    a[k.y] = val((u[k.z]&7));
    if (u[i] < k.y) {
      for (uint j = 0; j < 32; j++) {
        s1.x = q4[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%2];
        s2 = s1;
        for (uint j = 0; j < 4; j++) {
          p7 = h1(g0.y, p7, u, j);
          if (u[j] == 3) break;
          q3[(i)%2] = q4[(3)%2];
        }
      }
      s1 = s1;
      device M *p9 = q3[(k.y)%2];
      q4[(j)%2][l] = m[(k.y)&31]; m[(i)&31] = p9[3];
      for (uint j = 0; j < 8; j++) {
        if (k.y < k.y) {
          (q3[(l)%2] + l)->b = float4(3);
          (b + k.y)->b = float4(j);
          q4[((u[k.z]&7))%2] = s1.y;
          device M *p10 = q3[(j)%2];
        }
        if ((u[k.z]&7) > 2) {
        } else {
          s2.y[3] = val(u[i]);
        }
      }
    }
  } break; default: break; }
}
kernel void f18(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S5 s1 = {};
  s1.x = ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1) ? a : b); s1.y = b;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1 = s1;
  (b + 0)->b = float4(3);
  (a + 3)->b = float4((u[k.z]&7));
  if ((u[u[i]] & 1)) {
    if ((u[0] & 1)) {
      device M *p2 = h2(g0, g0.x, (u[k.z]&7)).y;
      a[k.x] = val(i);
      for (uint j = 0; j < 4; j++) {
        (g0.y + k.x)->b = float4(k.y);
        s1.y = b;
        p2 = (i > 2 ? s1.x : p2);
        g0.y = a;
      }
    }
    if (u[l] > 2) {
      device M *p3 = a;
      if (u[l] < k.y) {
        if (u[0] == k.y) {
          p3 = g0.x;
        }
        g0.y = (i > 2 ? g0.x : p3);
        s1.y = (s1.y + u[i]);
      } else {
        switch (u[j]) { case 0: p3[i] = val(1); break; case 5: { 
          if ((u[l] & 1)) return;
          s1.y = (u[j] == k.x ? g0.x : a);
        } break; default: break; }
      }
      p3 = (a + 0);
      (b + u[i])->b = float4(0);
      g0 = g0;
    } else {
      s1.x = a;
    }
    if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
      device M *p4 = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2 ? s1.x : g0.x);
      h5(h2(g0, g0.y, i).y, i);
      p4 = ((u[j] & 1) ? b : s1.x);
    } else {
      if (l > 2) {
        for (uint j = 0; j < 32; j++) {
          s1 = s1;
          s1.y[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(k.y);
        }
        device M *p5 = (g0.y + 3);
        s1.x = s1.y;
      }
      s1 = s1;
      if (k.x > 2) return;
      (b + 3)->b = float4(k.y);
    }
    g0.y[0] = val(u[i]);
  } else {
    for (uint j = k.w; j < u[i]; j++) {
      for (uint j = k.w; j < k.x; j++) {
        if (u[i] < k.y) {
          b[k.y] = val(u[i]);
        } else {
          s1.x = s1.y;
        }
        device M *p6 = s1.x;
        g0 = g0;
        p6[(u[k.z]&7)] = val(k.x);
      }
      h5((s1.x + 0), 3);
    }
    if (u[(u[k.z]&7)] == (u[k.z]&7)) {
      g0.y[0] = m[(l)&31]; m[(u[l])&31] = g0.y[0];
      (s1.x + u[i])->b = float4(3);
      s1.y = s1.y;
      device M *p7 = &h4(b, u[i]);
    }
    if (u[i] > 2) {
      for (uint j = 0; j < 4; j++) {
        g0.x[k.x] = val(i);
        a[0] = val(u[l]);
        s1 = s1;
        device M *p8 = (l < k.y ? b : g0.x);
        h5(g0.y, u[l]);
      }
      s1 = s1;
      if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
        s1.y[u[l]] = val(k.x);
        s1.y = a;
      }
      g0.y[u[l]] = val(u[l]);
    } else {
    }
    (s1.x + u[l])->b = float4(k.x);
  }
  s1.y = (j < k.y ? g0.x : b);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  g0 = g0;
}
kernel void f19(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S2 s1;
  s1.x = (a + k.x); s1.y = (u[i] < k.y ? b : a);
  S3 s2;
  s2.x = (k.y > 2 ? s1.y : s1.y); s2.y = ((u[k.x] & 1) ? b : b);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1.x[u[l]] = val(0);
  switch (u[l]) { case 0: g0.y[i] = val(1); break; case 5: { 
    device M *p3 = ((u[k.z]&7) < k.y ? s2.x : g0.x);
    for (uint j = k.w; j < 4; j++) {
      p3 = a;
      if (k.y < k.y) {
        s1 = s1;
      }
    }
    b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val((u[k.z]&7));
  } break; default: break; }
  (s1.y + 0)->b = float4(0);
  s2 = s2;
}
kernel void f20(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S5 s1;
  s1.x = b; s1.y = (u[k.x] == (u[k.z]&7) ? b : a);
  S3 s2 = {};
  s2.x = b; s2.y = (s1.y + j);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1.x = (l < k.y ? s2.x : a);
  device M *p3 = (s2.y + 0);
  (a + u[l])->b = float4(j);
  if (u[3] == j) {
    s1.y[i] = val(k.y);
  }
  (s2.y + 0)->b = float4((u[k.z]&7));
  s1.x = s1.x;
  p3[l] = val(k.y);
  s2 = s2;
  s1.y = (p3 + 3);
}
kernel void f21(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = (b + (u[k.z]&7));
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = 0; j < 32; j++) {
    q1[(u[l])%8] = a;
    for (uint j = 0; j < u[i]; j++) {
      b[u[l]] = m[(u[l])&31]; m[((u[k.z]&7))&31] = b[j];
      (q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8] + k.x)->b = float4(k.y);
      (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(l);
      q1[((u[k.z]&7))%8][l] = val(l);
      device M *p2 = (u[i] < k.y ? b : a);
    }
    device M *p3 = (b + k.y);
    switch (u[0]) { case 0: p3[i] = val(1); break; case 5: { 
      if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y) {
        (b + k.y)->b = float4(0);
        device M *p4 = p3;
        p4[3] = val((u[k.z]&7));
      } else {
        (p3 + l)->b = float4((u[k.z]&7));
      }
      q1[((u[k.z]&7))%8] = q1[(0)%8];
      if ((u[k.z]&7) < k.y) return;
    } break; default: break; }
  }
  switch (u[3]) { case 0: q1[(k.y)%8][i] = val(1); break; case 5: { 
    for (uint j = 0; j < u[i]; j++) {
      (a + u[l])->b = float4(3);
      q1[(0)%8] = q1[(i)%8];
      q1[((u[k.z]&7))%8] = (0 > 2 ? a : a);
      (a + (u[k.z]&7))->b = float4(j);
    }
    for (uint j = k.w; j < k.x; j++) {
      if ((u[(u[k.z]&7)] & 1)) {
        if (u[k.x] == u[i]) {
          h5(a, u[l]);
          device M *p5 = (3 > 2 ? b : q1[(3)%8]);
          (a + u[l])->b = float4(0);
          (b + i)->b = float4(0);
        } else {
          if (u[3] == 0) break;
        }
        for (uint j = k.w; j < 4; j++) {
          device M *p6 = b;
        }
        h5((u[k.x] == u[l] ? b : q1[(0)%8]), atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
      } else {
        device M *p7 = (a + l);
        if ((u[u[i]] & 1)) {
          p7 = (k.x > 2 ? a : p7);
          device M *p8 = a;
          device M *p9 = (u[l] < k.y ? b : q1[(j)%8]);
          p9[k.y] = val(k.y);
        } else {
          p7[(u[k.z]&7)] = val((u[k.z]&7));
        }
      }
    }
    if (u[l] == u[l]) {
      if ((u[k.z]&7) > 2) {
        device M *p10 = b;
        h5(((u[0] & 1) ? q1[(j)%8] : a), u[i]);
      } else {
        for (uint j = 0; j < k.x; j++) {
          (a + k.x)->b = float4(k.x);
          device M *p11 = (j > 2 ? b : a);
          (b + i)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        }
        q1[(u[i])%8][i] = val((u[k.z]&7));
        (q1[(l)%8] + i)->b = float4(i);
      }
      device M *p12 = (b + i);
      device M *p13 = (p12 + l);
      p13 = p13;
    } else {
      q1[((u[k.z]&7))%8] = (u[u[l]] == k.x ? b : q1[(i)%8]);
      if (l > 2) {
        for (uint j = 0; j < 32; j++) {
          (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(i);
          q1[(k.x)%8] = b;
        }
      }
      (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    }
    for (uint j = k.w; j < u[i]; j++) {
      for (uint j = 0; j < 32; j++) {
        q1[(i)%8] = h1(b, a, u, k.x);
        b[j] = m[((u[k.z]&7))&31]; m[(i)&31] = q1[(3)%8][l];
        device M *p14 = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y ? a : b);
        for (uint j = k.w; j < 8; j++) {
          (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(3);
          (q1[(l)%8] + j)->b = float4(0);
          (p14 + k.y)->b = float4(i);
          p14[k.y] = val((u[k.z]&7));
        }
        a[3] = m[(l)&31]; m[(u[l])&31] = a[(u[k.z]&7)];
      }
      a[u[i]] = val(l);
      a[u[l]] = val(u[l]);
      q1[(k.y)%8] = a;
    }
    switch (u[j]) { case 0: a[i] = val(1); break; case 5: { 
      if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y) {
        (q1[(3)%8] + 0)->b = float4(k.y);
      }
      h5(a, k.y);
      (a + k.y)->b = float4(j);
    } break; default: break; }
  } break; default: break; }
  device M *p15 = (q1[(k.y)%8] + k.y);
  device M *p16 = (a + 0);
}
kernel void f22(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S3 s1;
  s1.x = (u[i] == u[i] ? b : a); s1.y = a;
  S3 s2 = {};
  s2.x = ((u[u[l]] & 1) ? s1.y : a); s2.y = (j > 2 ? s1.y : s1.x);
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = s2.x;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = k.w; j < k.x; j++) {
    if (l < k.y) {
      device M *p4 = b;
      h5(q3[((u[k.z]&7))%8], u[l]);
    }
    device M *p5 = a;
    (a + j)->b = float4((u[k.z]&7));
  }
  for (uint j = 0; j < k.x; j++) {
    (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  }
  if (k.y > 2) {
    s1 = s1;
    if ((u[i] & 1)) {
      if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
        (b + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(k.x);
      }
      if (3 > 2) {
        if ((u[i] & 1)) {
          device M *p6 = (b + k.x);
          (a + k.x)->b = float4(u[l]);
          h3(w, l, l);
        }
        if (u[i] < k.y) {
          s1.x = q3[(u[i])%8];
          q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8][i] = val(3);
        }
        q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8][(u[k.z]&7)] = m[(u[l])&31]; m[(j)&31] = q3[(u[i])%8][i];
        device M *p7 = q3[(k.y)%8];
      } else {
        s1.x = q3[(j)%8];
        h3(w, u[l], l);
        h3(w, (u[k.z]&7), l);
        if (u[k.y] == atomic_fetch_add_explicit(at,1u,memory_order_relaxed)) {
          a[u[l]] = m[((u[k.z]&7))&31]; m[(3)&31] = s1.y[i];
          s1.x[l] = val((u[k.z]&7));
          if (3 > 2) return;
          (q3[(j)%8] + 0)->b = float4(0);
          s2 = s1;
        }
      }
      if ((u[0] & 1)) {
        h5(a, u[i]);
      } else {
        if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) return;
        s2.y = b;
        s2 = s2;
        h5((u[0] == i ? q3[((u[k.z]&7))%8] : b), atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
      }
      s1.y = b;
    } else {
      q3[(k.x)%8][u[i]] = m[(0)&31]; m[((u[k.z]&7))&31] = q3[(u[l])%8][u[i]];
      s2 = s1;
    }
    b[(u[k.z]&7)] = val(u[l]);
  }
  if ((u[u[i]] & 1)) {
    h3(w, atomic_fetch_add_explicit(at,1u,memory_order_relaxed), l);
    q3[(3)%8][u[l]] = m[(u[i])&31]; m[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&31] = s1.x[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)];
    if ((u[u[l]] & 1)) {
      if (j > 2) {
        for (uint j = 0; j < u[i]; j++) {
        }
        device M *p8 = (k.y > 2 ? a : b);
      }
      for (uint j = 0; j < 32; j++) {
        q3[(3)%8] = a;
      }
    } else {
      if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) return;
      s1.x = s1.y;
    }
    for (uint j = 0; j < 8; j++) {
      switch (u[0]) { case 0: s2.y[i] = val(1); break; case 5: { 
        b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(u[i]);
      } break; default: break; }
    }
  } else {
  }
  for (uint j = 0; j < 8; j++) {
    for (uint j = 0; j < 4; j++) {
      if (u[u[i]] == (u[k.z]&7)) {
        if ((u[j] & 1)) {
          s1 = s2;
        }
        device M *p9 = s2.x;
        device M *p10 = p9;
      }
      s1.y = ((u[l] & 1) ? q3[(u[i])%8] : q3[(u[l])%8]);
      s1.y[k.x] = m[(k.x)&31]; m[((u[k.z]&7))&31] = b[j];
      for (uint j = 0; j < k.x; j++) {
        (a + 3)->b = float4(k.x);
        for (uint j = k.w; j < 8; j++) {
          s2.y = q3[(0)%8];
          device M *p11 = h1(q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8], a, u, l);
        }
        if (k.y > 2) return;
        s2.x = (b + j);
      }
      s2 = s2;
    }
    device M *p12 = &h4(b, atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
      p12[k.x] = val(k.x);
      a[3] = val(0);
      s2.y = (u[u[l]] == j ? b : q3[(3)%8]);
      for (uint j = k.w; j < 8; j++) {
        if (k.y > 2) {
          p12 = ((u[3] & 1) ? p12 : p12);
          device M *p13 = p12;
        }
      }
    }
    q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8] = q3[(i)%8];
    b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(0);
  }
  q3[(j)%8][k.y] = val(u[l]);
  s2 = s2;
  switch (u[(u[k.z]&7)]) { case 0: b[i] = val(1); break; case 5: { 
    (q3[(u[l])%8] + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(j);
    device M *p14 = (q3[(u[l])%8] + (u[k.z]&7));
    a[u[i]] = val(j);
    s2.y = (b + k.x);
  } break; default: break; }
}
kernel void f23(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  a[u[l]] = m[(j)&31]; m[(j)&31] = b[3];
  b[(u[k.z]&7)] = val(3);
  if (i > 2) {
    if (3 < k.y) {
      for (uint j = 0; j < 8; j++) {
        device M *p1 = b;
        for (uint j = k.w; j < 32; j++) {
          p1 = (p1 + 0);
        }
      }
      if (k.x > 2) return;
      b[l] = val(k.x);
    }
    for (uint j = 0; j < 4; j++) {
      if (k.y > 2) {
        switch (u[l]) { case 0: a[i] = val(1); break; case 5: { 
          a[k.y] = val(3);
          if ((u[l] & 1)) return;
        } break; default: break; }
        (a + 0)->b = float4(i);
        if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
        }
      }
      if (u[i] == i) return;
      if (0 > 2) {
        device M *p2 = (b + 0);
      } else {
        if (u[(u[k.z]&7)] == (u[k.z]&7)) {
          (a + 0)->b = float4(u[i]);
        }
      }
      device M *p3 = h1(a, a, u, 3);
    }
    if (3 < k.y) {
      device M *p4 = b;
      (a + k.y)->b = float4((u[k.z]&7));
      (p4 + (u[k.z]&7))->b = float4(i);
      for (uint j = 0; j < 4; j++) {
        p4 = b;
        a[k.x] = val((u[k.z]&7));
      }
    }
  } else {
    a[(u[k.z]&7)] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    b[i] = val((u[k.z]&7));
  }
  (a + l)->b = float4(i);
  if ((u[k.y] & 1)) {
    b[k.y] = val(i);
    device M *p5 = &h4(a, 0);
    for (uint j = 0; j < 32; j++) {
      if (u[u[l]] == 0) {
        for (uint j = k.w; j < k.x; j++) {
          device M *p6 = (u[j] == u[l] ? a : b);
          p6[u[i]] = val(0);
        }
        (b + u[i])->b = float4(3);
        device M *p7 = p5;
        device M *p8 = p5;
      }
      if (l < k.y) {
        device M *p9 = ((u[k.x] & 1) ? a : a);
        (p9 + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(k.x);
      }
    }
    (a + u[l])->b = float4((u[k.z]&7));
  } else {
    for (uint j = 0; j < u[i]; j++) {
      device M *p10 = (j > 2 ? b : a);
      for (uint j = 0; j < u[i]; j++) {
        h5((3 > 2 ? p10 : p10), j);
      }
      for (uint j = 0; j < 32; j++) {
        (a + 0)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        for (uint j = 0; j < 32; j++) {
          device M *p11 = b;
          p11 = (0 > 2 ? b : b);
          (a + 3)->b = float4(k.x);
          b[k.x] = val(k.x);
          p11[l] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        }
      }
      if (3 < k.y) {
        switch (u[(u[k.z]&7)]) { case 0: a[i] = val(1); break; case 5: { 
          p10[k.x] = val(0);
          if ((u[k.z]&7) > 2) return;
        } break; default: break; }
      }
      b[(u[k.z]&7)] = val(k.x);
    }
    device M *p12 = a;
    device M *p13 = p12;
    device M *p14 = (a + 3);
  }
  b[0] = val(l);
}
)METAL", {{"f0", 0x498b419b85f30361ull}, {"f1", 0x69e457821eff68f2ull}, {"f2", 0x5c7f4dd5c1fb2d89ull}, {"f3", 0xbdfa43b470f0742bull}, {"f4", 0x72bf3fb31479f845ull}, {"f5", 0xe49991efc0e3b8dcull}, {"f6", 0x75bcb8040241d232ull}, {"f7", 0xc6cb08f195498bd6ull}, {"f8", 0xa1232dc43e260669ull}, {"f9", 0x47c1fc6995f00ba5ull}, {"f10", 0xec540cd2ccb0e139ull}, {"f11", 0x00f74d3dbfea1ec8ull}, {"f12", 0xc847c84ea755376eull}, {"f13", 0x0205a3d83158a940ull}, {"f14", 0x4326b277ca73e647ull}, {"f15", 0x537f7a856ce6752cull}, {"f16", 0x0597e9294fe80109ull}, {"f17", 0xfcd81882793d5276ull}, {"f18", 0x7aebfe9dba655f05ull}, {"f19", 0xd99f3ff65d8e1323ull}, {"f20", 0x45a012ddc80ea3b6ull}, {"f21", 0x1c71f481d94a3d5full}, {"f22", 0xf0da28022dbe9f0full}, {"f23", 0x4bd6a474ffd85fb4ull}}},
{"20", R"METAL(#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct S1 { device M *x; device M *y; }; struct S2 { uint k; device M *x; float4 v; device M *y; }; struct S3 { S1 s[2]; S2 t; device M *x; device M *y; };
struct S4 { device M *l[8]; device M *x; device M *y; }; struct S5 { float4 pad[3]; device M *x; device M *y; };
static M val(uint i) { return { float4(i), float4(i+1), float4(i+2), float4(i+3) }; }
static uint side(uint x) { return x * 7u + 3u; }
__attribute__((noinline)) static device M *h1(device M *p, device M *q, device uint *u, uint n) { for (uint j = 0; j < n; j++) { if (u[j] == 5) return p + j; if (u[j] == 6) { q += 2; continue; } p = q + u[j]; } return n > 3 ? q : p; }
__attribute__((noinline)) static S1 h2(thread S1 &s, device M *q, uint n) { S1 t = s; if (n & 1) { s.x = q; t.y = s.x + 1; } else t.x = t.y; return t; }
__attribute__((noinline)) static void h3(thread S1 *s, uint n, uint i) { for (uint j = 0; j < n; j++) { s[j & 3].x[i] = val(j); s[j & 3].y = s[(j + 1) & 3].x; } }
static device M &h4(device M *p, uint n) { return p[n]; }
__attribute__((noinline)) static void h5(device M *p, uint n) { if (n > 8) return; p->a = float4(n); }
kernel void f0(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  device M *q1[2]; for (uint j = 0; j < 2; j++) q1[j] = (u[0] == k.x ? b : b);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (q1[((u[k.z]&7))%2] + l)->b = float4(k.y);
  q1[(k.y)%2][u[i]] = val(u[i]);
  for (uint j = 0; j < 4; j++) {
    (b + 3)->b = float4((u[k.z]&7));
  }
  q1[(3)%2][k.y] = val((u[k.z]&7));
}
kernel void f1(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = k.w; j < 8; j++) {
    a[l] = val(j);
    g0.x[u[l]] = val(u[i]);
    w[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&3] = g0; h3(w, i, i);
    g0.x = a;
  }
  if (l < k.y) {
    g0.x = g0.y;
  }
  switch (u[u[i]]) { case 0: g0.x[i] = val(1); break; case 5: { 
    device M *p1 = g0.y;
  } break; default: break; }
  switch (u[l]) { case 0: g0.x[i] = val(1); break; case 5: { 
    if ((u[i] & 1)) {
      g0.x[k.y] = val(0);
      if (u[l] == 0) {
        for (uint j = k.w; j < 8; j++) {
          device M *p2 = &h4(g0.y, k.y);
          g0.y = g0.x;
        }
        for (uint j = 0; j < 8; j++) {
          (a + k.x)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
          g0 = g0;
        }
      } else {
        g0 = g0;
        h5(&h4(b, u[l]), k.x);
        g0.y[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(3);
      }
      g0.y = (b + (u[k.z]&7));
    } else {
      if (u[k.x] == k.x) {
        g0 = g0;
        device M *p3 = g0.x;
      }
      (g0.x + u[i])->b = float4(3);
      g0.x[k.x] = val(k.y);
    }
  } break; default: break; }
  (g0.x + k.y)->b = float4(k.y);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  for (uint j = k.w; j < 8; j++) {
    device M *p4 = (a + 3);
    (g0.y + k.x)->b = float4(u[i]);
    a[0] = val(3);
    b[0] = val(l);
  }
  (g0.x + k.x)->b = float4(l);
}
kernel void f2(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = (3 > 2 ? a : a); s1.y = (a + u[i]);
  S1 s2;
  s2.x = &h4(s1.y, atomic_fetch_add_explicit(at,1u,memory_order_relaxed)); s2.y = (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == l ? a : s1.y);
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if ((u[j] & 1)) {
    device M *p4 = a;
    if ((u[k.x] & 1)) {
      s2.y = (p4 + 3);
    }
    s1.x = (a + k.x);
  } else {
    q3[(j)%2] = q3[(i)%2];
    for (uint j = k.w; j < 32; j++) {
      if ((u[i] & 1)) {
        if ((u[l] & 1)) {
          s2.x = (a + i);
        }
        a[u[l]] = val(l);
        s1.x[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(l);
        switch (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)]) { case 0: a[i] = val(1); break; case 5: { 
          q3[(l)%2] = b;
          b[l] = val(k.x);
        } break; default: break; }
      }
      h5((a + k.y), k.y);
    }
    (b + j)->b = float4(j);
  }
  device M *p5 = q3[(u[i])%2];
  for (uint j = 0; j < k.x; j++) {
    q3[(j)%2] = ((u[(u[k.z]&7)] & 1) ? b : s2.y);
    a[k.y] = val(k.y);
  }
  if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
    device M *p6 = q3[(j)%2];
  }
  device M *p7 = (q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%2] + i);
  s1.y = (q3[(u[l])%2] + k.y);
  threadgroup_barrier(mem_flags::mem_threadgroup);
}
kernel void f3(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S5 s1;
  s1.x = b; s1.y = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  h5(s1.x, i);
  s1.x[i] = val(j);
}
kernel void f4(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S4 s1 = {};
  s1.x = a; s1.y = (j > 2 ? a : a);
  S5 s2;
  s2.x = (a + u[l]); s2.y = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
  }
  (s1.x + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(0);
  a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
}
kernel void f5(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = k.w; j < u[i]; j++) {
    g0 = g0;
    g0.y[k.y] = val(l);
    g0 = g0;
    (g0.x + k.y)->b = float4(k.x);
    device M *p1 = (g0.y + k.x);
  }
  if (u[j] == k.x) {
    g0 = g0;
    if (i > 2) {
      device M *p2 = (g0.x + u[l]);
      (p2 + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(k.x);
    } else {
      for (uint j = k.w; j < u[i]; j++) {
        if (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == 3) {
          device M *p3 = (b + 0);
          h5((g0.y + l), 3);
          p3[j] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
          device M *p4 = p3;
          device M *p5 = ((u[(u[k.z]&7)] & 1) ? g0.y : p3);
        }
        w[(u[l])&3] = g0; h3(w, atomic_fetch_add_explicit(at,1u,memory_order_relaxed), i);
      }
      g0 = g0;
    }
    (g0.y + 0)->b = float4(u[i]);
    g0.x = g0.y;
  }
  threadgroup_barrier(mem_flags::mem_threadgroup);
}
kernel void f6(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S2 s1 = {};
  s1.x = (u[i] == 0 ? b : a); s1.y = (a + u[i]);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = a;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p3 = (a + atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  switch (u[(u[k.z]&7)]) { case 0: s1.x[i] = val(1); break; case 5: { 
    for (uint j = 0; j < 32; j++) {
      q2[(l)%32] = b;
      if (u[l] > 2) break;
      b[u[l]] = val(i);
    }
  } break; default: break; }
  s1.y = a;
  p3 = h1(s1.y, q2[(i)%32], u, u[i]);
  device M *p4 = (b + (u[k.z]&7));
  device M *p5 = (k.x > 2 ? p3 : a);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1 = s1;
}
kernel void f7(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = b; s1.y = (b + 3);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = s1.y;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p3 = ((u[l] & 1) ? b : q2[(0)%32]);
  for (uint j = k.w; j < 32; j++) {
    h5(q2[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32], atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    s1 = s1;
    for (uint j = 0; j < 8; j++) {
      s1.y[i] = val(l);
    }
  }
  s1.y[k.y] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  for (uint j = 0; j < 4; j++) {
    device M *p4 = q2[(3)%32];
    p4 = s1.x;
    if ((u[j] & 1)) {
      p4 = (l > 2 ? s1.x : p3);
      (s1.y + 0)->b = float4(k.y);
      switch (u[(u[k.z]&7)]) { case 0: a[i] = val(1); break; case 5: { 
        p3 = b;
        device M *p5 = b;
        s1 = s1;
        device M *p6 = (p3 + atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        for (uint j = k.w; j < u[i]; j++) {
          (b + l)->b = float4(u[l]);
          s1 = s1;
        }
      } break; default: break; }
    }
  }
  switch (u[j]) { case 0: a[i] = val(1); break; case 5: { 
    (a + l)->b = float4(i);
    if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
      device M *p7 = ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1) ? b : s1.y);
    }
    switch (u[3]) { case 0: p3[i] = val(1); break; case 5: { 
      (p3 + 0)->b = float4(3);
      (a + k.x)->b = float4(j);
    } break; default: break; }
    device M *p8 = (0 < k.y ? p3 : p3);
  } break; default: break; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  h3(w, k.x, l);
}
kernel void f8(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S2 s1 = {};
  s1.x = (b + atomic_fetch_add_explicit(at,1u,memory_order_relaxed)); s1.y = a;
  S4 s2 = {};
  s2.x = (s1.y + k.x); s2.y = s1.x;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if (u[l] == u[i]) {
    for (uint j = 0; j < k.x; j++) {
      (b + u[l])->b = float4((u[k.z]&7));
    }
    for (uint j = k.w; j < k.x; j++) {
      if ((u[k.z]&7) > 2) {
        device M *p3 = (g0.y + (u[k.z]&7));
        a[k.y] = val(j);
        (b + (u[k.z]&7))->b = float4(i);
      }
    }
    w[(l)&3] = g0; h3(w, 3, i);
  }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  switch (u[(u[k.z]&7)]) { case 0: s2.x[i] = val(1); break; case 5: { 
    (s2.x + u[l])->b = float4(k.y);
  } break; default: break; }
  w[(u[l])&3] = g0; h3(w, (u[k.z]&7), i);
  (g0.y + u[i])->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  (s2.x + u[i])->b = float4(k.x);
  a[k.x] = val(3);
  g0.y = a;
}
kernel void f9(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S2 s1 = {};
  s1.x = ((u[3] & 1) ? b : a); s1.y = b;
  S2 s2 = {};
  s2.x = (k.y < k.y ? s1.y : s1.y); s2.y = (u[i] > 2 ? a : s1.y);
  device M *q3[32]; for (uint j = 0; j < 32; j++) q3[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if (u[i] < k.y) {
    if (u[i] == k.x) {
      if (j > 2) {
        s1 = s1;
        s1.x[u[i]] = val(i);
      } else {
        device M *p4 = (s1.y + j);
        if (0 < k.y) {
          q3[(3)%32] = s1.y;
        } else {
          h5((p4 + 0), (u[k.z]&7));
        }
      }
      s2.x = ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1) ? q3[(l)%32] : a);
      if (u[l] > 2) {
        (s2.y + 0)->b = float4(k.y);
        (q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32] + j)->b = float4(j);
        (s1.y + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(i);
      }
      device M *p5 = (s2.y + k.y);
      device M *p6 = q3[((u[k.z]&7))%32];
    }
    s2 = s1;
    if (k.x > 2) {
      (q3[(i)%32] + 0)->b = float4(l);
    } else {
      (s2.y + j)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    }
  } else {
    s2.y[l] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    for (uint j = 0; j < 4; j++) {
      s1.y = q3[(0)%32];
      (q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32] + k.x)->b = float4(k.x);
      for (uint j = 0; j < u[i]; j++) {
        q3[(l)%32][u[i]] = val(k.x);
      }
      device M *p7 = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2 ? s1.x : q3[(3)%32]);
    }
    q3[(u[l])%32][0] = val(3);
    device M *p8 = h1(a, s2.y, u, k.x);
  }
  h5((a + (u[k.z]&7)), 3);
  s1 = s2;
  for (uint j = k.w; j < 32; j++) {
    s1.y = ((u[0] & 1) ? s1.x : s2.x);
    if (u[i] < k.y) continue;
  }
  device M *p9 = s1.y;
  q3[(k.x)%32] = (3 > 2 ? q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32] : q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32]);
  switch (u[u[i]]) { case 0: q3[(u[i])%32][i] = val(1); break; case 5: { 
    switch (u[j]) { case 0: q3[(j)%32][i] = val(1); break; case 5: { 
      q3[(l)%32][u[l]] = val(k.x);
    } break; default: break; }
    q3[(j)%32] = s1.y;
  } break; default: break; }
}
kernel void f10(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = &h4(a, 0);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = (u[j] == i ? b : a);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p3 = (a + (u[k.z]&7));
  q1[(k.x)%8][i] = val(j);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  p3 = ((u[k.y] & 1) ? q1[(u[l])%8] : p3);
  device M *p4 = h1(q1[(u[l])%8], b, u, u[l]);
  device M *p5 = &h4(p4, u[i]);
  p5[u[l]] = m[(j)&7]; m[(l)&7] = q1[(0)%8][u[i]];
}
kernel void f11(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S1 s1 = {};
  s1.x = h1(a, b, u, k.y); s1.y = b;
  device M *q2[2]; for (uint j = 0; j < 2; j++) q2[j] = a;
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p4 = (u[i] == u[i] ? a : b);
  q2[(k.y)%2] = (a + 0);
  (p4 + u[i])->b = float4(i);
  q2[(u[l])%2] = (3 > 2 ? g0.x : p4);
  h5(q2[(u[l])%2], i);
}
kernel void f12(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  device M *q1[4]; for (uint j = 0; j < 4; j++) q1[j] = (b + k.x);
  device M *q2[4]; for (uint j = 0; j < 4; j++) q2[j] = (b + u[l]);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (b + u[i])->b = float4(3);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  for (uint j = 0; j < 32; j++) {
    q1[((u[k.z]&7))%4] = a;
    a[k.x] = m[(k.x)&7]; m[((u[k.z]&7))&7] = q2[(u[i])%4][(u[k.z]&7)];
  }
}
kernel void f13(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S3 s1;
  s1.x = a; s1.y = (a + k.y);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p2 = (s1.x + u[i]);
  device M *p3 = b;
  if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
    if (k.y > 2) {
      g0 = g0;
      (g0.y + j)->b = float4(j);
      if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
        p2 = (g0.y + 0);
        g0.y = h2(g0, p2, (u[k.z]&7)).y;
      } else {
        g0.x[i] = val(0);
        for (uint j = 0; j < u[i]; j++) {
          w[(i)&3] = g0; h3(w, k.x, i);
        }
      }
      if ((u[j] & 1)) {
        p3 = ((u[j] & 1) ? b : s1.y);
        if (u[i] > 2) {
          device M *p4 = (s1.y + u[i]);
          device M *p5 = p4;
        }
        h5((i < k.y ? b : s1.x), 3);
      }
      (p3 + i)->b = float4(k.y);
    } else {
      p3[(u[k.z]&7)] = val(k.x);
      for (uint j = k.w; j < 32; j++) {
        device M *p6 = s1.x;
        device M *p7 = p2;
        b[3] = val(0);
      }
      device M *p8 = g0.x;
    }
    for (uint j = k.w; j < 8; j++) {
      g0 = g0;
      s1.x[k.x] = m[(j)&7]; m[(3)&7] = p3[j];
    }
  }
  for (uint j = 0; j < u[i]; j++) {
    g0.x = s1.y;
    g0.y = (u[l] < k.y ? a : p3);
    s1.x[l] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    g0 = g0;
    if (l > 2) {
      p3 = p2;
      p3 = h1(g0.x, g0.x, u, 0);
    }
  }
  device M *p9 = h1(s1.y, s1.y, u, (u[k.z]&7));
  h5((a + u[l]), k.y);
}
kernel void f14(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = h1(a, b, u, 3);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (b + j)->b = float4(l);
  (b + k.y)->b = float4(u[i]);
  for (uint j = k.w; j < k.x; j++) {
    device M *p2 = ((u[0] & 1) ? a : a);
    q1[(0)%8] = (l > 2 ? q1[(j)%8] : q1[(i)%8]);
    a[u[l]] = val(i);
    for (uint j = 0; j < 4; j++) {
      for (uint j = 0; j < 8; j++) {
        p2[0] = val(0);
      }
      p2[0] = val((u[k.z]&7));
    }
    a[(u[k.z]&7)] = val(l);
  }
  device M *p3 = q1[(u[l])%8];
}
kernel void f15(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S2 s1;
  s1.x = b; s1.y = ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1) ? a : a);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = (u[u[l]] == (u[k.z]&7) ? s1.x : s1.y);
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = (i > 2 ? s1.x : b);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = 0; j < k.x; j++) {
  }
  g0 = g0;
  g0 = g0;
  (a + l)->b = float4(i);
  device M *p4 = (a + k.x);
}
kernel void f16(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S2 s1;
  s1.x = b; s1.y = (a + 3);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p2 = (k.x > 2 ? s1.x : s1.y);
  if (u[k.y] == (u[k.z]&7)) {
    if ((u[k.z]&7) > 2) {
      s1.y = (s1.x + atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    } else {
      s1 = s1;
    }
    a[k.y] = val(k.y);
    p2 = a;
    s1 = s1;
  }
  if (u[i] < k.y) {
    if ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1)) {
      s1.x = (g0.y + k.y);
      device M *p3 = b;
      p3 = p3;
      p2 = (g0.y + l);
      for (uint j = 0; j < u[i]; j++) {
        p2 = (u[i] < k.y ? s1.y : g0.x);
        switch (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)]) { case 0: g0.y[i] = val(1); break; case 5: { 
          w[(i)&3] = g0; h3(w, atomic_fetch_add_explicit(at,1u,memory_order_relaxed), i);
          g0 = g0;
        } break; default: break; }
        p2[j] = m[((u[k.z]&7))&31]; m[(l)&31] = p2[k.x];
        switch (u[i]) { case 0: g0.y[i] = val(1); break; case 5: { 
          s1.y[3] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        } break; default: break; }
      }
    } else {
      p2 = p2;
      g0.y = p2;
      if (l > 2) {
        g0 = g0;
        switch (u[j]) { case 0: b[i] = val(1); break; case 5: { 
          s1 = s1;
          device M *p4 = &h4(p2, l);
          device M *p5 = g0.x;
        } break; default: break; }
        for (uint j = k.w; j < 4; j++) {
          (p2 + (u[k.z]&7))->b = float4(3);
          if (j > 2) return;
        }
        w[(j)&3] = g0; h3(w, u[i], i);
      }
      p2 = (u[u[l]] == u[i] ? b : p2);
    }
    g0 = g0;
    p2 = h1(p2, s1.y, u, k.x);
    if (l > 2) {
      for (uint j = k.w; j < 32; j++) {
        g0 = g0;
      }
      g0 = g0;
      s1.y = s1.x;
    }
    g0 = g0;
  }
  for (uint j = 0; j < 8; j++) {
    (a + 0)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    if ((u[k.x] & 1)) {
      if ((u[k.z]&7) > 2) {
        device M *p6 = (b + k.y);
        (g0.y + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(l);
        a[3] = val(l);
        g0.x = (s1.x + (u[k.z]&7));
        for (uint j = 0; j < u[i]; j++) {
          (a + k.x)->b = float4(i);
          device M *p7 = g0.y;
        }
      }
      s1.y = b;
      device M *p8 = (g0.y + i);
    } else {
      p2 = s1.x;
      for (uint j = 0; j < u[i]; j++) {
        device M *p9 = a;
      }
      (s1.y + (u[k.z]&7))->b = float4(k.y);
    }
    (a + l)->b = float4(k.y);
  }
  s1.y = g0.y;
  (a + 0)->b = float4(k.x);
  if (j > 2) {
    h5((g0.x + l), j);
    p2 = (a + j);
  }
}
kernel void f17(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S1 s1;
  s1.x = h1(b, b, u, j); s1.y = (b + k.x);
  S3 s2;
  s2.x = h1(a, b, u, (u[k.z]&7)); s2.y = (a + i);
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = (a + j);
  device M *q4[8]; for (uint j = 0; j < 8; j++) q4[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = m[(j)&7]; m[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))&7] = s2.y[l];
  if (u[l] == k.y) {
    (s1.y + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(u[l]);
  }
  g0.x = (b + (u[k.z]&7));
  switch (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)]) { case 0: a[i] = val(1); break; case 5: { 
    (a + 3)->b = float4(3);
    device M *p5 = q3[(j)%8];
  } break; default: break; }
  device M *p6 = (a + 3);
  device M *p7 = (s2.y + 0);
  device M *p8 = q3[(i)%8];
  s2.y = p7;
  (q4[(u[i])%8] + k.x)->b = float4(j);
}
kernel void f18(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 s1;
  s1.x = (u[k.y] == u[i] ? a : b); s1.y = b;
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = (i > 2 ? a : a);
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = b;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (b + (u[k.z]&7))->b = float4(u[i]);
  for (uint j = k.w; j < u[i]; j++) {
    a[k.x] = val(k.y);
    switch (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)]) { case 0: a[i] = val(1); break; case 5: { 
      s1 = s1;
      device M *p4 = (a + (u[k.z]&7));
      device M *p5 = (p4 + l);
      switch (u[u[l]]) { case 0: p4[i] = val(1); break; case 5: { 
        s1 = s1;
        if ((u[0] & 1)) return;
      } break; default: break; }
      s1 = s1;
    } break; default: break; }
  }
  for (uint j = 0; j < k.x; j++) {
    (s1.x + k.x)->b = float4(u[l]);
    if (j > 2) continue;
  }
  s1 = g0;
}
kernel void f19(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S3 s1;
  s1.x = ((u[k.z]&7) > 2 ? a : a); s1.y = &h4(b, k.x);
  device M *q2[8]; for (uint j = 0; j < 8; j++) q2[j] = h1(s1.x, a, u, l);
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  q3[(u[l])%8] = a;
  device M *p4 = s1.x;
  s1 = s1;
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1 = s1;
}
kernel void f20(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S4 s1 = {};
  s1.x = a; s1.y = b;
  device M *q2[8]; for (uint j = 0; j < 8; j++) q2[j] = s1.y;
  device M *q3[32]; for (uint j = 0; j < 32; j++) q3[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  q3[(u[l])%32] = q3[(3)%32];
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1.x[i] = m[(u[i])&31]; m[(j)&31] = q2[(0)%8][u[l]];
  b[k.x] = m[(k.y)&31]; m[(j)&31] = q2[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8][u[l]];
}
kernel void f21(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  switch (u[(u[k.z]&7)]) { case 0: b[i] = val(1); break; case 5: { 
    b[i] = val(l);
    device M *p1 = (u[l] > 2 ? b : a);
    b[u[i]] = val(u[i]);
    for (uint j = 0; j < 8; j++) {
      device M *p2 = p1;
      p1[k.y] = val(k.y);
      (a + u[i])->b = float4(0);
      (a + k.y)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
      for (uint j = k.w; j < 4; j++) {
        b[u[i]] = val(u[l]);
        if (i < k.y) {
          (a + 0)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        }
        h5((b + u[l]), l);
        (p1 + u[i])->b = float4(u[l]);
        b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(l);
      }
    }
    p1 = p1;
  } break; default: break; }
  device M *p3 = (a + k.x);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  b[k.y] = val(i);
  device M *p4 = b;
}
kernel void f22(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = (u[l] > 2 ? b : b); s1.y = (a + (u[k.z]&7));
  S4 s2;
  s2.x = (s1.y + 0); s2.y = a;
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  switch (u[3]) { case 0: s2.y[i] = val(1); break; case 5: { 
    if (l > 2) {
      for (uint j = k.w; j < 4; j++) {
        w[(k.x)&3] = g0; h3(w, k.y, i);
      }
      switch (u[3]) { case 0: b[i] = val(1); break; case 5: { 
        w[(k.x)&3] = g0; h3(w, k.x, i);
        if (i > 2) {
          (q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8] + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(3);
          device M *p4 = b;
        } else {
          (g0.y + 0)->b = float4(u[i]);
          (b + k.x)->b = float4((u[k.z]&7));
        }
        (a + k.x)->b = float4(j);
      } break; default: break; }
      for (uint j = k.w; j < 8; j++) {
        b[3] = val(u[l]);
        if (0 > 2) break;
      }
    }
    h5(b, j);
    for (uint j = 0; j < 32; j++) {
      q3[(u[l])%8][l] = val(u[i]);
      a[i] = val(l);
      for (uint j = 0; j < u[i]; j++) {
        s1 = s1;
        (b + u[i])->b = float4(l);
        g0 = g0;
        device M *p5 = h2(g0, b, 0).y;
      }
      device M *p6 = g0.x;
      p6[u[i]] = val(u[l]);
    }
    for (uint j = k.w; j < u[i]; j++) {
      (q3[(l)%8] + 3)->b = float4(3);
    }
    s1.x[3] = val(i);
  } break; default: break; }
  device M *p7 = h2(g0, a, l).x;
  (a + u[i])->b = float4(j);
  device M *p8 = &h4(q3[(0)%8], atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  device M *p9 = q3[(k.x)%8];
  (p7 + l)->b = float4(u[i]);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  device M *p10 = q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8];
  for (uint j = k.w; j < 32; j++) {
    q3[(i)%8] = &h4(g0.x, u[i]);
  }
}
kernel void f23(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S1 s1;
  s1.x = (u[(u[k.z]&7)] == j ? a : b); s1.y = (u[3] == j ? b : a);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (b + (u[k.z]&7))->b = float4(l);
  for (uint j = 0; j < 8; j++) {
    if ((u[k.y] & 1)) {
      s1.y[(u[k.z]&7)] = m[(k.y)&7]; m[(l)&7] = g0.x[3];
      device M *p2 = g0.y;
      for (uint j = 0; j < 4; j++) {
        a[u[i]] = m[(u[l])&7]; m[(j)&7] = a[j];
        (b + l)->b = float4(k.x);
        if (k.x > 2) {
          h5(&h4(b, u[i]), (u[k.z]&7));
        } else {
          device M *p3 = p2;
          s1 = g0;
        }
        if (k.y > 2) {
          if (k.x < k.y) continue;
        }
      }
      s1.y = (p2 + k.y);
    } else {
      b[k.x] = val(j);
      h5(s1.x, 3);
    }
  }
  for (uint j = 0; j < u[i]; j++) {
    s1.y = (g0.x + 3);
    (a + k.x)->b = float4(i);
    g0 = g0;
  }
  device M *p4 = &h4(b, atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  threadgroup_barrier(mem_flags::mem_threadgroup);
  p4 = h2(g0, g0.y, j).y;
  (s1.x + l)->b = float4(j);
}
)METAL", {{"f0", 0x8f648bf28e9c0986ull}, {"f1", 0x893164ecd2c29fdfull}, {"f2", 0x03b9b8ef7de438c9ull}, {"f3", 0x4ac3f063ba70742bull}, {"f4", 0xf1da4c268db45f19ull}, {"f5", 0xe500f6ae1ec6da3cull}, {"f6", 0x819dfbdfff2a0732ull}, {"f7", 0x5fbe13b91448f7c8ull}, {"f8", 0x7bfb93eef7a48efeull}, {"f9", 0x7bfd87694812e3e9ull}, {"f10", 0xbd0e54ae1fe5f9a0ull}, {"f11", 0xff42ab2a974ad453ull}, {"f12", 0x544958728ca9565cull}, {"f13", 0x002117f21c2a8d02ull}, {"f14", 0xf7c44d6a6637de53ull}, {"f15", 0x3de4943b46735562ull}, {"f16", 0x9c5cd423649c996bull}, {"f17", 0x2c3b69186ff80601ull}, {"f18", 0x897ad6fd1875008full}, {"f19", 0x2198a7e8555fc3c3ull}, {"f20", 0x73ab88450c37262dull}, {"f21", 0x2ddc6bf67d7f131dull}, {"f22", 0x7a125f1af454ace6ull}, {"f23", 0x3c472a24390073d6ull}}},
{"25", R"METAL(#include <metal_stdlib>
using namespace metal;
struct M { float4 a, b, c, d; };
struct S1 { device M *x; device M *y; }; struct S2 { uint k; device M *x; float4 v; device M *y; }; struct S3 { S1 s[2]; S2 t; device M *x; device M *y; };
struct S4 { device M *l[8]; device M *x; device M *y; }; struct S5 { float4 pad[3]; device M *x; device M *y; };
static M val(uint i) { return { float4(i), float4(i+1), float4(i+2), float4(i+3) }; }
static uint side(uint x) { return x * 7u + 3u; }
__attribute__((noinline)) static device M *h1(device M *p, device M *q, device uint *u, uint n) { for (uint j = 0; j < n; j++) { if (u[j] == 5) return p + j; if (u[j] == 6) { q += 2; continue; } p = q + u[j]; } return n > 3 ? q : p; }
__attribute__((noinline)) static S1 h2(thread S1 &s, device M *q, uint n) { S1 t = s; if (n & 1) { s.x = q; t.y = s.x + 1; } else t.x = t.y; return t; }
__attribute__((noinline)) static void h3(thread S1 *s, uint n, uint i) { for (uint j = 0; j < n; j++) { s[j & 3].x[i] = val(j); s[j & 3].y = s[(j + 1) & 3].x; } }
static device M &h4(device M *p, uint n) { return p[n]; }
__attribute__((noinline)) static void h5(device M *p, uint n) { if (n > 8) return; p->a = float4(n); }
kernel void f0(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  device M *q1[32]; for (uint j = 0; j < 32; j++) q1[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (a + 3)->b = float4(u[l]);
}
kernel void f1(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  device M *q1[2]; for (uint j = 0; j < 2; j++) q1[j] = (b + k.y);
  device M *q2[4]; for (uint j = 0; j < 4; j++) q2[j] = (q1[(0)%2] + l);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  h5(h1(a, q1[((u[k.z]&7))%2], u, 3), j);
  (b + j)->b = float4(i);
  if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
    b[l] = val(k.x);
  } else {
    if (k.x < k.y) {
      if (u[l] > 2) {
        (b + 3)->b = float4(l);
        for (uint j = k.w; j < k.x; j++) {
          b[3] = val(l);
          q1[(i)%2] = b;
        }
        device M *p3 = a;
        a[0] = val(l);
      }
      for (uint j = 0; j < u[i]; j++) {
        a[u[i]] = val(l);
      }
      if ((u[j] & 1)) return;
      for (uint j = k.w; j < 32; j++) {
        for (uint j = k.w; j < k.x; j++) {
          q1[(u[l])%2] = (u[i] == k.y ? b : a);
          q1[(k.x)%2][0] = val((u[k.z]&7));
          a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(l);
          if (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == u[l]) continue;
        }
      }
    } else {
      device M *p4 = (b + i);
    }
    if (k.x > 2) {
      if (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == k.x) {
        for (uint j = 0; j < 4; j++) {
          a[0] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        }
      }
      q2[((u[k.z]&7))%4][k.x] = val(u[i]);
      q2[(i)%4] = a;
    }
  }
  (b + u[l])->b = float4(i);
  for (uint j = k.w; j < k.x; j++) {
    device M *p5 = b;
    if ((u[(u[k.z]&7)] & 1)) {
      for (uint j = k.w; j < 8; j++) {
        q1[((u[k.z]&7))%2] = a;
        device M *p6 = &h4(q2[(i)%4], 0);
        (p6 + j)->b = float4(0);
      }
      p5[k.x] = val(3);
      b[(u[k.z]&7)] = val(i);
    }
    a[j] = val(u[l]);
    for (uint j = k.w; j < u[i]; j++) {
      (b + 0)->b = float4(3);
      if ((u[k.y] & 1)) {
        if ((u[u[l]] & 1)) continue;
        if (l < k.y) continue;
        if ((u[k.z]&7) < k.y) {
          if (u[(u[k.z]&7)] == u[l]) return;
          h3(w, atomic_fetch_add_explicit(at,1u,memory_order_relaxed), l);
        }
        if (0 < k.y) {
          p5 = (3 > 2 ? b : q2[(i)%4]);
          b[0] = val(u[i]);
          (a + (u[k.z]&7))->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        } else {
          p5 = (u[0] == i ? p5 : b);
          device M *p7 = ((u[0] & 1) ? a : b);
          p5 = q1[(u[i])%2];
        }
        device M *p8 = (u[(u[k.z]&7)] == atomic_fetch_add_explicit(at,1u,memory_order_relaxed) ? b : a);
      }
      q2[(0)%4] = a;
      p5[3] = val((u[k.z]&7));
      q1[(k.y)%2] = p5;
    }
    device M *p9 = (l < k.y ? q1[(u[l])%2] : p5);
  }
  (q2[((u[k.z]&7))%4] + k.x)->b = float4(3);
  h3(w, k.x, l);
}
kernel void f2(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = b; s1.y = ((u[3] & 1) ? a : a);
  device M *q2[8]; for (uint j = 0; j < 8; j++) q2[j] = (a + l);
  device M *q3[4]; for (uint j = 0; j < 4; j++) q3[j] = ((u[k.y] & 1) ? q2[(u[i])%8] : q2[(0)%8]);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1 = s1;
  s1 = s1;
  b[k.y] = val(k.x);
  s1 = s1;
  s1.y[u[i]] = val((u[k.z]&7));
  device M *p4 = a;
  h3(w, u[l], l);
  for (uint j = 0; j < u[i]; j++) {
    if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) {
      s1 = s1;
      device M *p5 = s1.x;
      device M *p6 = (q3[(u[i])%4] + u[i]);
    }
  }
}
kernel void f3(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 s1;
  s1.x = b; s1.y = b;
  device M *q2[2]; for (uint j = 0; j < 2; j++) q2[j] = &h4(s1.x, (u[k.z]&7));
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1.x = g0.y;
  h5(b, atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  g0 = g0;
  for (uint j = k.w; j < 8; j++) {
    for (uint j = 0; j < u[i]; j++) {
      if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2) continue;
    }
    g0.y = q2[(3)%2];
    if (k.x > 2) {
      (b + 0)->b = float4(j);
      g0.x = b;
    }
  }
}
kernel void f4(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  g0.y[0] = val(k.y);
  g0.y = g0.x;
  g0.y = h1(g0.y, g0.x, u, l);
}
kernel void f5(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S4 s1;
  s1.x = b; s1.y = a;
  device M *q2[8]; for (uint j = 0; j < 8; j++) q2[j] = b;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  q2[((u[k.z]&7))%8] = q2[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8];
  (q2[(u[l])%8] + k.x)->b = float4(u[i]);
  s1.y = h1(q2[(u[l])%8], a, u, j);
  h5(b, j);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1.y = (q2[(k.y)%8] + u[i]);
  switch (u[k.x]) { case 0: s1.x[i] = val(1); break; case 5: { 
    for (uint j = 0; j < u[i]; j++) {
      if (u[l] > 2) {
        (a + l)->b = float4(l);
        q2[(3)%8] = (u[0] == u[l] ? a : b);
        s1.y = b;
        for (uint j = 0; j < k.x; j++) {
          device M *p3 = (q2[(u[l])%8] + j);
          device M *p4 = (u[j] == k.x ? q2[(u[l])%8] : a);
        }
      }
    }
    if (u[k.x] == j) {
      s1 = s1;
      if (0 < k.y) {
        for (uint j = k.w; j < 4; j++) {
          s1 = s1;
          s1.x = b;
          s1 = s1;
        }
      }
      q2[(k.x)%8][l] = val(u[l]);
      for (uint j = 0; j < 8; j++) {
        s1 = s1;
        if ((u[l] & 1)) {
          h3(w, l, l);
          q2[(l)%8] = a;
          q2[(i)%8] = (q2[((u[k.z]&7))%8] + l);
        }
      }
    }
    s1.x = s1.y;
  } break; default: break; }
}
kernel void f6(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  device M *q1[8]; for (uint j = 0; j < 8; j++) q1[j] = (b + 3);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = (q1[(k.y)%8] + k.y);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p3 = (u[u[l]] == l ? q1[(0)%8] : a);
  if (j > 2) {
    q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8][k.x] = val((u[k.z]&7));
    q2[(k.x)%32] = b;
    if ((u[k.z]&7) > 2) {
      device M *p4 = (l < k.y ? a : p3);
      (a + u[l])->b = float4(k.y);
      p4 = q1[(i)%8];
      h5((u[(u[k.z]&7)] == l ? q2[(l)%32] : p3), 3);
    }
    device M *p5 = h1(b, p3, u, i);
  } else {
    q2[((u[k.z]&7))%32][u[i]] = val(k.y);
    for (uint j = k.w; j < k.x; j++) {
      h3(w, 0, l);
      a[u[l]] = val(u[l]);
      for (uint j = k.w; j < u[i]; j++) {
        q1[(u[i])%8] = a;
        (b + u[l])->b = float4(u[l]);
        if (u[u[i]] == l) {
          p3[k.y] = val(l);
        } else {
          if ((u[(u[k.z]&7)] & 1)) return;
          b[l] = val(k.x);
        }
        if (i > 2) continue;
      }
    }
    p3[0] = val(u[l]);
    q1[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8] = q2[(i)%32];
  }
  q1[(0)%8] = (j > 2 ? q2[(k.x)%32] : a);
  a[(u[k.z]&7)] = val((u[k.z]&7));
  device M *p6 = &h4(p3, k.y);
  device M *p7 = b;
}
kernel void f7(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (a + u[i])->b = float4(u[i]);
  (b + 3)->b = float4(l);
  h3(w, k.y, l);
  (b + j)->b = float4(i);
  a[i] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  for (uint j = 0; j < 32; j++) {
    if ((u[j] & 1)) {
      device M *p1 = a;
      (b + u[i])->b = float4(u[l]);
      (a + u[l])->b = float4(k.y);
    } else {
      h5(((u[l] & 1) ? a : a), l);
      b[k.x] = val(u[l]);
    }
    b[3] = val(j);
    b[(u[k.z]&7)] = val(u[l]);
  }
}
kernel void f8(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S4 s1 = {};
  s1.x = a; s1.y = (u[u[l]] == 3 ? a : a);
  S3 s2 = {};
  s2.x = s1.y; s2.y = (k.y > 2 ? b : s1.y);
  device M *q3[32]; for (uint j = 0; j < 32; j++) q3[j] = &h4(s1.x, u[i]);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (b + i)->b = float4(k.y);
  q3[(j)%32] = b;
  (s1.y + 3)->b = float4(3);
  w[(k.x)&3] = g0; h3(w, j, i);
}
kernel void f9(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S4 s1;
  s1.x = a; s1.y = b;
  S1 s2 = {};
  s2.x = h1(s1.y, a, u, i); s2.y = (s1.x + k.y);
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = h2(s2, b, u[i]).x;
  device M *q4[32]; for (uint j = 0; j < 32; j++) q4[j] = s2.x;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  b[i] = val(u[l]);
  for (uint j = k.w; j < 32; j++) {
    (s1.x + u[i])->b = float4(u[i]);
    s2 = s2;
    s1.x[i] = m[(u[l])&31]; m[((u[k.z]&7))&31] = s2.x[k.y];
    s1.x = (b + 0);
    if (l > 2) {
      if (u[i] > 2) {
        for (uint j = k.w; j < 8; j++) {
          b[3] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
          if ((u[u[l]] & 1)) return;
        }
        (s2.y + i)->b = float4(k.x);
      }
      device M *p5 = ((u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] & 1) ? b : a);
      a[u[l]] = val(j);
    } else {
      device M *p6 = a;
      for (uint j = k.w; j < 32; j++) {
        s2 = s2;
      }
      p6 = q3[(k.x)%2];
    }
  }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  if (u[k.x] == 3) {
    device M *p7 = ((u[j] & 1) ? q4[(l)%32] : a);
    b[u[l]] = val(3);
  } else {
    s1.y = a;
    (q4[(j)%32] + k.y)->b = float4(0);
    if (l > 2) {
      if ((u[k.z]&7) < k.y) return;
      for (uint j = k.w; j < 4; j++) {
      }
      (a + u[i])->b = float4(i);
      for (uint j = 0; j < 8; j++) {
        if ((u[k.z]&7) > 2) {
          s2.x = h2(s2, s2.x, j).y;
          s2.y[u[l]] = val(3);
        }
      }
    }
    (s2.y + 3)->b = float4(l);
  }
}
kernel void f10(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  (a + (u[k.z]&7))->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  for (uint j = 0; j < k.x; j++) {
    device M *p1 = (g0.y + (u[k.z]&7));
    p1 = a;
    device M *p2 = (g0.x + 0);
  }
  g0.x = (g0.y + j);
  for (uint j = k.w; j < 8; j++) {
    if ((u[0] & 1)) {
      a[l] = val(k.x);
    }
  }
  g0 = g0;
  for (uint j = 0; j < 4; j++) {
    g0.y[u[i]] = val(u[l]);
    (g0.y + k.y)->b = float4(3);
    switch (u[0]) { case 0: g0.x[i] = val(1); break; case 5: { 
      switch (u[0]) { case 0: g0.x[i] = val(1); break; case 5: { 
        g0.y[j] = val(0);
        g0 = g0;
        g0.x[j] = val(k.y);
        g0.x[i] = val(u[l]);
      } break; default: break; }
      a[(u[k.z]&7)] = val(k.y);
      (g0.x + u[l])->b = float4(l);
    } break; default: break; }
    g0 = g0;
    g0.y = (b + i);
  }
  g0 = g0;
  g0 = g0;
}
kernel void f11(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S4 s1 = {};
  s1.x = (u[i] == 3 ? b : b); s1.y = (u[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] == j ? b : b);
  S2 s2 = {};
  s2.x = s1.x; s2.y = (a + k.y);
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = (u[j] == 3 ? a : s1.y);
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  g0.y = a;
  g0 = g0;
  for (uint j = k.w; j < 4; j++) {
    switch (u[l]) { case 0: g0.y[i] = val(1); break; case 5: { 
      g0 = g0;
      device M *p4 = (l < k.y ? g0.y : q3[(j)%2]);
      s1.x = b;
      device M *p5 = q3[(u[i])%2];
    } break; default: break; }
  }
  h5(h1(a, s2.x, u, i), l);
  g0 = g0;
  s1.x[(u[k.z]&7)] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  device M *p6 = s1.y;
  p6 = g0.x;
}
kernel void f12(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S4 s1;
  s1.x = (a + 3); s1.y = (b + 0);
  S5 s2;
  s2.x = s1.y; s2.y = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) > 2 ? b : b);
  device M *q3[32]; for (uint j = 0; j < 32; j++) q3[j] = b;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  b[k.x] = val((u[k.z]&7));
  threadgroup_barrier(mem_flags::mem_threadgroup);
  q3[(k.x)%32] = q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%32];
  for (uint j = 0; j < 8; j++) {
    for (uint j = k.w; j < u[i]; j++) {
      device M *p4 = (u[l] < k.y ? a : s2.y);
      if ((u[3] & 1)) {
        p4 = h1(g0.x, q3[(i)%32], u, j);
        device M *p5 = a;
      }
      (q3[(u[i])%32] + k.y)->b = float4(u[l]);
    }
    q3[(j)%32] = s1.x;
    h5(((u[k.x] & 1) ? q3[(l)%32] : a), u[l]);
  }
  device M *p6 = h1(s2.y, g0.y, u, k.x);
}
kernel void f13(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  device M *q1[4]; for (uint j = 0; j < 4; j++) q1[j] = (0 < k.y ? b : a);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  q1[(3)%4][0] = val(u[l]);
  q1[((u[k.z]&7))%4] = (q1[(u[l])%4] + l);
  b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(0);
  a[k.y] = val(l);
}
kernel void f14(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S2 s1;
  s1.x = (b + atomic_fetch_add_explicit(at,1u,memory_order_relaxed)); s1.y = a;
  S5 s2;
  s2.x = (s1.y + l); s2.y = a;
  device M *q3[8]; for (uint j = 0; j < 8; j++) q3[j] = ((u[u[l]] & 1) ? s1.x : b);
  device M *q4[8]; for (uint j = 0; j < 8; j++) q4[j] = s1.x;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (s2.x + i)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  for (uint j = 0; j < 8; j++) {
    for (uint j = 0; j < 32; j++) {
      switch (u[u[l]]) { case 0: q3[(atomic_fetch_add_explicit(at,1u,memory_order_relaxed))%8][i] = val(1); break; case 5: { 
        q4[(l)%8] = q4[((u[k.z]&7))%8];
        s1.x = b;
        b[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(k.y);
        for (uint j = k.w; j < k.x; j++) {
          device M *p5 = (a + k.x);
        }
        if (k.y > 2) {
        } else {
          q4[(3)%8] = b;
          device M *p6 = b;
        }
      } break; default: break; }
    }
    s2 = s2;
    switch (u[l]) { case 0: a[i] = val(1); break; case 5: { 
      device M *p7 = (q4[(u[i])%8] + k.x);
      device M *p8 = a;
    } break; default: break; }
    if (3 < k.y) continue;
    s1.x = (a + 3);
  }
  s2 = s2;
}
kernel void f15(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S2 s1 = {};
  s1.x = h1(a, a, u, l); s1.y = (a + 0);
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = b;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if (u[3] == u[l]) {
    if (u[i] == u[l]) {
      if (j < k.y) return;
      q2[(u[l])%32][u[i]] = m[(u[l])&7]; m[(0)&7] = g0.x[u[i]];
      g0 = g0;
    } else {
      for (uint j = 0; j < 4; j++) {
        s1.y[i] = val(0);
        device M *p3 = s1.x;
        p3[0] = m[(u[i])&7]; m[(l)&7] = a[l];
        switch (u[(u[k.z]&7)]) { case 0: s1.x[i] = val(1); break; case 5: { 
          device M *p4 = b;
          (q2[(i)%32] + k.y)->b = float4(u[l]);
        } break; default: break; }
      }
      (g0.x + 0)->b = float4(u[i]);
    }
  }
  s1 = s1;
  s1 = s1;
}
kernel void f16(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S5 s1 = {};
  s1.x = b; s1.y = b;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if (k.x > 2) {
    g0.x = (u[k.y] == k.y ? g0.y : s1.x);
  }
  if ((u[i] & 1)) {
    (g0.x + j)->b = float4((u[k.z]&7));
    a[(u[k.z]&7)] = val(u[l]);
    device M *p2 = (s1.x + k.x);
    for (uint j = k.w; j < 32; j++) {
      (b + i)->b = float4(u[l]);
      if (u[i] < k.y) {
        g0.x = a;
      } else {
        g0 = g0;
        if (u[l] == 3) continue;
      }
      if (u[i] > 2) break;
      if ((u[k.z]&7) < k.y) {
        (s1.x + j)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        (a + (u[k.z]&7))->b = float4(l);
        device M *p3 = s1.x;
      }
    }
    p2 = a;
  }
  s1 = s1;
  if (0 > 2) {
    g0.x[u[l]] = val(3);
    g0.x[u[i]] = val(k.y);
    for (uint j = 0; j < 4; j++) {
      device M *p4 = a;
      if ((u[j] & 1)) {
        if (u[k.y] == i) {
          p4 = (3 < k.y ? g0.y : b);
        }
      }
      if (l < k.y) {
        device M *p5 = ((u[u[i]] & 1) ? g0.y : p4);
        s1 = s1;
        p5[i] = m[(l)&3]; m[(i)&3] = s1.x[i];
        device M *p6 = a;
        (g0.y + 3)->b = float4(k.x);
      } else {
        g0.x[(u[k.z]&7)] = m[(k.y)&3]; m[(3)&3] = g0.x[3];
        device M *p7 = (s1.x + k.x);
        if (u[i] > 2) {
          p7 = (a + (u[k.z]&7));
        } else {
          (g0.x + j)->b = float4(3);
        }
      }
      if (u[l] == atomic_fetch_add_explicit(at,1u,memory_order_relaxed)) {
        s1 = s1;
        if ((u[u[l]] & 1)) {
          p4 = (p4 + u[i]);
          s1.y[j] = val((u[k.z]&7));
        } else {
        }
        p4 = (p4 + j);
      } else {
        device M *p8 = s1.y;
        s1.y = g0.y;
        p8 = (u[i] < k.y ? g0.y : s1.y);
        p4 = (u[i] > 2 ? s1.x : s1.x);
      }
    }
    s1 = s1;
    if (i > 2) {
      s1.x = h2(g0, s1.y, l).y;
      if (3 > 2) {
        if ((u[(u[k.z]&7)] & 1)) return;
        for (uint j = k.w; j < u[i]; j++) {
          (g0.x + atomic_fetch_add_explicit(at,1u,memory_order_relaxed))->b = float4(l);
          w[(k.y)&3] = g0; h3(w, u[l], i);
        }
        g0 = g0;
        g0 = g0;
        g0.x[0] = val(l);
      }
      device M *p9 = (b + u[l]);
      g0.x[3] = val(0);
    } else {
      if ((u[u[i]] & 1)) {
        for (uint j = 0; j < 4; j++) {
          b[i] = val(k.y);
        }
        if ((u[(u[k.z]&7)] & 1)) return;
        if (i > 2) {
          h5(a, 3);
        }
      }
      for (uint j = k.w; j < k.x; j++) {
        for (uint j = 0; j < 32; j++) {
        }
        s1 = s1;
        a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = m[(u[i])&3]; m[(u[l])&3] = s1.y[(u[k.z]&7)];
        for (uint j = k.w; j < 32; j++) {
        }
      }
      g0.y = (b + u[i]);
      if (u[l] == (u[k.z]&7)) {
        if (u[u[l]] == u[l]) return;
      }
    }
  } else {
    for (uint j = 0; j < k.x; j++) {
      for (uint j = 0; j < 8; j++) {
        if ((u[(u[k.z]&7)] & 1)) {
          (s1.x + j)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        }
      }
    }
    device M *p10 = (u[i] < k.y ? b : a);
    s1.y = (u[k.y] == i ? a : b);
  }
  g0.y[i] = val(j);
}
kernel void f17(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[4]; for (uint z = 0; z < 4; z++) m[z] = b[z];
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  for (uint j = 0; j < 8; j++) {
    if (u[u[l]] == atomic_fetch_add_explicit(at,1u,memory_order_relaxed)) {
      (a + 3)->b = float4(k.x);
    } else {
      if (i > 2) {
        a[i] = val(u[l]);
        (b + k.x)->b = float4(k.y);
      }
      for (uint j = k.w; j < 4; j++) {
        if (u[l] == u[i]) {
          (b + k.x)->b = float4(j);
        }
        for (uint j = 0; j < 8; j++) {
          (b + i)->b = float4(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
          a[3] = val(3);
          a[i] = val(atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
        }
        device M *p1 = (u[(u[k.z]&7)] == 0 ? b : a);
        (p1 + i)->b = float4(0);
        device M *p2 = a;
      }
      for (uint j = 0; j < 4; j++) {
        if ((u[i] & 1)) {
          (a + k.y)->b = float4(i);
          h3(w, (u[k.z]&7), l);
          (a + k.x)->b = float4(l);
        }
        device M *p3 = (u[j] == j ? b : a);
        (a + k.x)->b = float4(u[i]);
        (a + k.x)->b = float4(k.x);
        for (uint j = 0; j < 32; j++) {
        }
      }
      device M *p4 = b;
    }
  }
  device M *p5 = a;
  if (0 > 2) {
    device M *p6 = (p5 + k.y);
    (p6 + u[i])->b = float4(0);
    for (uint j = k.w; j < k.x; j++) {
      (a + u[i])->b = float4(i);
    }
  }
  device M *p7 = a;
  a[i] = val(u[l]);
  device M *p8 = b;
  for (uint j = k.w; j < 8; j++) {
    p8[(u[k.z]&7)] = val(3);
    a[3] = val(u[l]);
  }
  threadgroup_barrier(mem_flags::mem_threadgroup);
}
kernel void f18(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S5 s1;
  s1.x = (b + u[i]); s1.y = b;
  S1 s2 = {};
  s2.x = (s1.x + 3); s2.y = (a + (u[k.z]&7));
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  if (u[k.x] == j) {
    device M *p3 = h2(s2, a, k.y).y;
    device M *p4 = (0 > 2 ? a : b);
    for (uint j = k.w; j < u[i]; j++) {
      s2.x = s2.x;
      w[(i)&3] = s2; h3(w, (u[k.z]&7), i);
      device M *p5 = b;
      h5(p5, 3);
    }
  }
  if ((u[k.z]&7) > 2) {
    s2.y[3] = val(k.y);
  } else {
    s1 = s1;
    for (uint j = k.w; j < k.x; j++) {
      device M *p6 = (k.y < k.y ? a : a);
      device M *p7 = a;
      (a + u[l])->b = float4((u[k.z]&7));
    }
  }
  (s1.y + u[l])->b = float4(k.x);
  threadgroup_barrier(mem_flags::mem_threadgroup);
}
kernel void f19(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S2 s1 = {};
  s1.x = h1(b, b, u, u[l]); s1.y = a;
  S2 s2;
  s2.x = a; s2.y = (s1.y + 3);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  a[0] = val(k.x);
  for (uint j = 0; j < k.x; j++) {
    s2.x = b;
  }
  device M *p3 = ((u[j] & 1) ? a : s1.y);
  for (uint j = 0; j < 8; j++) {
    s1 = s1;
    for (uint j = k.w; j < 32; j++) {
      (p3 + l)->b = float4(u[i]);
      if (0 < k.y) {
        s2.y[u[l]] = val(i);
        if (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y) {
          (s2.y + 0)->b = float4(u[i]);
        } else {
          (b + u[l])->b = float4(3);
        }
      }
      s1.x = s2.x;
    }
    p3[l] = val(l);
    s1.x = b;
    h5(a, k.y);
  }
  device M *p4 = a;
  (s1.y + u[l])->b = float4(0);
  s2.y = a;
}
kernel void f20(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], constant S1 *g [[buffer(4)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  device M *q1[4]; for (uint j = 0; j < 4; j++) q1[j] = a;
  S1 g0 = *g; 
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  for (uint j = 0; j < 32; j++) {
    device M *p2 = &h4(q1[(l)%4], (u[k.z]&7));
    if (i < k.y) {
      (a + 3)->b = float4(0);
      p2[u[i]] = val(k.y);
    } else {
      q1[(u[l])%4] = (g0.y + 0);
      q1[(k.y)%4] = h1(p2, q1[((u[k.z]&7))%4], u, atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
    }
    p2 = p2;
  }
  (b + j)->b = float4(j);
}
kernel void f21(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[8]; for (uint z = 0; z < 8; z++) m[z] = b[z];
  S3 s1 = {};
  s1.x = a; s1.y = ((u[i] & 1) ? b : b);
  S1 s2;
  s2.x = s1.x; s2.y = s1.y;
  device M *q3[2]; for (uint j = 0; j < 2; j++) q3[j] = s1.y;
  device M *q4[8]; for (uint j = 0; j < 8; j++) q4[j] = h1(b, s2.y, u, 3);
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  device M *p5 = (a + 0);
  device M *p6 = (3 > 2 ? q4[(k.y)%8] : s1.y);
  p6 = s2.x;
  a[atomic_fetch_add_explicit(at,1u,memory_order_relaxed)] = val(3);
  (b + 3)->b = float4((u[k.z]&7));
  s2.y = s2.y;
  device M *p7 = (k.y < k.y ? q4[(u[l])%8] : s2.y);
  device M *p8 = ((u[k.y] & 1) ? p7 : q4[(j)%8]);
}
kernel void f22(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  (b + 3)->b = float4(u[l]);
  (b + 0)->b = float4(u[i]);
  a[j] = val(u[l]);
  h5(a, k.y);
  if ((u[3] & 1)) {
  }
}
kernel void f23(device M *a [[buffer(0)]], device M *b [[buffer(1)]], device uint *u [[buffer(2)]], constant uint4 &k [[buffer(3)]], device atomic_uint *at [[buffer(5)]], threadgroup M *tg [[threadgroup(0)]], uint i [[thread_position_in_grid]], uint l [[thread_index_in_threadgroup]]) {
  uint j = side(i);
  M m[32]; for (uint z = 0; z < 32; z++) m[z] = b[z];
  S2 s1 = {};
  s1.x = b; s1.y = (b + atomic_fetch_add_explicit(at,1u,memory_order_relaxed));
  device M *q2[32]; for (uint j = 0; j < 32; j++) q2[j] = a;
  S1 w[4]; for (uint z = 0; z < 4; z++) { w[z].x = a + z; w[z].y = b; }
  s1.x = (atomic_fetch_add_explicit(at,1u,memory_order_relaxed) < k.y ? b : a);
  h3(w, (u[k.z]&7), l);
  h5(a, u[i]);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  s1 = s1;
}
)METAL", {{"f0", 0xde4e38d8fac59fbaull}, {"f1", 0xced32b96bfe38197ull}, {"f2", 0x7d53e233a4068825ull}, {"f3", 0xe665138db79ffa20ull}, {"f4", 0x5df4ac67326f300bull}, {"f5", 0xfb5690dcf8f7a75dull}, {"f6", 0x99dbc866e5f48f46ull}, {"f7", 0x3a092fb1b23e6012ull}, {"f8", 0xe13fe472df2aa6bcull}, {"f9", 0x0bba76aa22bee75aull}, {"f10", 0x2ce707138558d56aull}, {"f11", 0x578db213f3853274ull}, {"f12", 0x49b72923834e4d4cull}, {"f13", 0x800f5c7d7817c038ull}, {"f14", 0x04f4d095390d2739ull}, {"f15", 0x2198a7e8555fc3c3ull}, {"f16", 0xf6ab5d9c92af9c68ull}, {"f17", 0x09fbe5da8b23e175ull}, {"f18", 0xd4779e482658a657ull}, {"f19", 0x4a1512637c85eab8ull}, {"f20", 0x56b1d15e3d9c02c8ull}, {"f21", 0x4d297cf5890d0eabull}, {"f22", 0x956ead068247b153ull}, {"f23", 0xbf08681c2611ca83ull}}},
