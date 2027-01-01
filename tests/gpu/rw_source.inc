R"RW(#include <metal_stdlib>
using namespace metal;
// A kernel that writes, fences and reads the same pixel several times
template <typename T> static T step(T x) { return x * T(3) + T(1); }
kernel void rw2d(texture2d<uint, access::read_write> t [[texture(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = t.read(p); t.write(v * 3 + uint4(1, 2, 3, 4), p); t.fence(); } }
kernel void rwarray(texture2d_array<uint, access::read_write> t [[texture(0)]], uint3 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = t.read(p.xy, p.z); t.write(v * 3 + uint4(1, 2, 3, 4), p.xy, p.z); t.fence(); } }
kernel void rw3d(texture3d<uint, access::read_write> t [[texture(0)]], uint3 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = t.read(p); t.write(v * 3 + uint4(1, 2, 3, 4), p); t.fence(); } }
kernel void rw1d(texture1d<uint, access::read_write> t [[texture(0)]], uint p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = t.read(p); t.write(v * 3 + uint4(1, 2, 3, 4), p); t.fence(); } }
kernel void rwbuffer(texture_buffer<uint, access::read_write> t [[texture(0)]], uint p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = t.read(p); t.write(v * 3 + uint4(1, 2, 3, 4), p); t.fence(); } }
kernel void rwint(texture2d<int, access::read_write> t [[texture(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { int4 v = t.read(p); t.write(v * -3 + int4(1, 2, 3, 4), p); t.fence(); } }
kernel void rwfloat(texture2d<float, access::read_write> t [[texture(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { float4 v = t.read(p); t.write(v * 0.5 + float4(0.5, 0.25, 0, 0.125), p); t.fence(); } }
kernel void rwhalf(texture2d<half, access::read_write> t [[texture(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { half4 v = t.read(p); t.write(v * 0.5h + half4(0.5, 0.25, 0, 0.125), p); t.fence(); } }
kernel void rwushort(texture2d<ushort, access::read_write> t [[texture(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { ushort4 v = t.read(p); t.write(v * 3 + ushort4(1, 2, 3, 4), p); t.fence(); } }
kernel void rwcube(texturecube<uint, access::read_write> t [[texture(0)]], uint3 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = t.read(p.xy, p.z); t.write(v * 3 + uint4(1, 2, 3, 4), p.xy, p.z); t.fence(); } }
// A neighbour's pixel after a barrier of the group
kernel void rwgroup(texture2d<uint, access::read_write> t [[texture(0)]], uint2 p [[thread_position_in_grid]], uint2 l [[thread_position_in_threadgroup]], uint2 g [[threadgroup_position_in_grid]]) { for (uint i = 0; i < 4; i++) { t.write(uint4(p, i, p.x ^ p.y), p); t.fence(); threadgroup_barrier(mem_flags::mem_texture); uint2 q = g * 8 + (l + uint2(1 + i, 3)) % 8; uint4 v = t.read(q); threadgroup_barrier(mem_flags::mem_texture); if (any(v != uint4(q, i, q.x ^ q.y))) { t.write(uint4(9999), p); return; } } }
struct A { texture2d<uint, access::read_write> t [[id(0)]]; };
kernel void rwargument(constant A &a [[buffer(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = a.t.read(p); a.t.write(v * 3 + uint4(1, 2, 3, 4), p); a.t.fence(); } }
struct B { texture2d<uint, access::read_write> t [[id(0)]]; texture2d<uint> s [[id(1)]]; };
kernel void rwargument2(constant B &a [[buffer(0)]], uint2 p [[thread_position_in_grid]]) { for (uint i = 0; i < 5; i++) { uint4 v = a.t.read(p); a.t.write(v * 3 + a.s.read(p), p); a.t.fence(); } }
// Texture buffers and cubes by coordinates
kernel void writebuffer(texture_buffer<uint, access::write> t [[texture(0)]], uint p [[thread_position_in_grid]]) { t.write(uint4(p, p * 3, p ^ 77, 5), p); }
kernel void copybuffer(texture_buffer<uint> t [[texture(0)]], texture_buffer<uint, access::write> u [[texture(1)]], uint p [[thread_position_in_grid]]) { u.write(t.read(p) + p, p); }
kernel void writecube(texturecube<uint, access::write> t [[texture(0)]], uint3 p [[thread_position_in_grid]]) { t.write(uint4(p, p.x ^ p.y * 7), p.xy, p.z); }
kernel void writecube1(texturecube<uint, access::write> t [[texture(0)]], uint3 p [[thread_position_in_grid]]) { t.write(uint4(p, p.x ^ p.y * 7), p.xy, p.z, 1); }
kernel void writecubes(texturecube_array<uint, access::write> t [[texture(0)]], uint3 p [[thread_position_in_grid]]) { t.write(uint4(p, p.x ^ p.y * 7), p.xy, p.z % 6, p.z / 6); }
kernel void readcube(texturecube<uint> t [[texture(0)]], device uint4 *o [[buffer(1)]], constant uint &l [[buffer(2)]], uint3 p [[thread_position_in_grid]], uint3 n [[threads_per_grid]]) { o[(p.z * n.y + p.y) * n.x + p.x] = t.read(p.xy, p.z, l); }
kernel void readcubes(texturecube_array<uint, access::read> t [[texture(0)]], device uint4 *o [[buffer(1)]], constant uint &l [[buffer(2)]], uint3 p [[thread_position_in_grid]], uint3 n [[threads_per_grid]]) { o[(p.z * n.y + p.y) * n.x + p.x] = t.read(p.xy, p.z % 6, p.z / 6, l); }
kernel void readdepthcube(depthcube<float> t [[texture(0)]], device uint4 *o [[buffer(1)]], constant uint &l [[buffer(2)]], uint3 p [[thread_position_in_grid]], uint3 n [[threads_per_grid]]) { o[(p.z * n.y + p.y) * n.x + p.x] = uint4(t.read(p.xy, p.z, l) * 1024, 0, 0, 0); }
struct R { float4 p [[position]]; };
vertex R v(uint i [[vertex_id]]) { float2 q[3] = {{-1, -1}, {3, -1}, {-1, 3}}; return {float4(q[i], 0.5, 1)}; }
fragment uint4 readcubef(R r [[stage_in]], texturecube<uint> t [[texture(0)]], constant uint &f [[buffer(0)]]) { return t.read(uint2(r.p.xy), f); }
fragment void writecubef(R r [[stage_in]], texturecube<uint, access::write> t [[texture(0)]], constant uint &f [[buffer(0)]]) { uint2 p = uint2(r.p.xy); t.write(uint4(p, f, p.x ^ p.y * 7), p, f); }
)RW"
