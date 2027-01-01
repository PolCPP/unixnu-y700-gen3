R"RW(#include <metal_stdlib>
using namespace metal;
// Loads that a later store of the same thread does not wait for
kernel void swap2(device uint *a [[buffer(0)]], device uint *b [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint v = a[i]; a[i] = b[i]; b[i] = v; }
kernel void mirror(device uint *a [[buffer(0)]], uint i [[thread_position_in_grid]], uint n [[threads_per_grid]]) { uint j = 2 * n - 1 - i, t = a[i]; a[i] = a[j]; a[j] = t; }
kernel void clearafter(device uint *a [[buffer(0)]], device uint *o [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint v = a[i]; a[i] = 0; o[i] = v * 3 + 1; }
kernel void clearafter4(device uint4 *a [[buffer(0)]], device uint4 *o [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint4 v = a[i]; a[i] = 0; o[i] = v * 3 + 1; }
kernel void clearsome(device uint *a [[buffer(0)]], device uint *o [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint v = a[i]; if (i % 3) a[i] = i; o[i] = v * 3 + 1; }
kernel void countdown(device atomic_uint *a [[buffer(0)]], device uint *o [[buffer(1)]], uint i [[thread_position_in_grid]]) { uint v = ((device uint *)a)[i]; atomic_fetch_add_explicit(&a[i], 5, memory_order_relaxed); o[i] = v * 3 + 1; }
struct P { float4 at, by; };
kernel void member(device P *p [[buffer(0)]], constant float4 *c [[buffer(1)]], uint i [[thread_position_in_grid]]) { float4 by = p[i].by; p[i].at = c[i & 3]; p[i].by = by * 2; } // stays fast: another member
kernel void inplace(device uint *a [[buffer(0)]], uint i [[thread_position_in_grid]]) { a[i] = a[i] * 3 + 1; } // stays fast: it waits
kernel void sortpair(device uint *a [[buffer(0)]], uint i [[thread_position_in_grid]]) { uint x = a[2 * i], y = a[2 * i + 1]; if (x > y) { a[2 * i] = y; a[2 * i + 1] = x; } } // stays fast
kernel void sum(device uint *a [[buffer(0)]], uint i [[thread_position_in_grid]]) { uint s = 0; for (uint k = 0; k < 16; k++) s += a[i * 16 + k]; a[i * 16] = s; } // stays fast: it waits
kernel void swap2byte(device uchar *a [[buffer(0)]], device uchar *b [[buffer(1)]], uint i [[thread_position_in_grid]]) { uchar v = a[i]; a[i] = b[i]; b[i] = v; }
kernel void swap2half(device half4 *a [[buffer(0)]], device half4 *b [[buffer(1)]], uint i [[thread_position_in_grid]]) { half4 v = a[i]; a[i] = b[i]; b[i] = v; }
kernel void textures(texture2d<uint, access::read_write> t [[texture(0)]], device uint4 *o [[buffer(0)]], uint2 p [[thread_position_in_grid]], uint2 n [[threads_per_grid]]) { uint4 v = t.read(p); t.write(uint4(0), p); o[p.y * n.x + p.x] = v * 3 + 1; }
)RW"
