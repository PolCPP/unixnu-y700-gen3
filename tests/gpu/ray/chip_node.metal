// The software twin of the instruction, for walks of a test in software (from ray_hardware.metal, with the side that is seen as the tablet has it).
__attribute__((noinline)) RayChipWords ray_chip_node(ulong base, uint node, float3 o, float lo, float3 d, float hi) {
    device const uint4 *w = at<uint4>(base) + ulong(node) * 4u;
    const uint4 w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
    const RayPlan p = plan(o, d);
    RayChipWords r = {0u, w0.x, 0u, 0u, 0u};
    if ((w3.w & RAY_CHIP_LEAF) != 0u) {
        const RayTriangleHit h = hits_triangle(p, as_type<float3>(w0.yzw), as_type<float3>(w1.xyz), as_type<float3>(uint3(w1.w, w2.xy)));
        const bool hit = h.hit && h.t > lo && h.t < hi; // both ends are outside, as in ray_walk.metal. The last four bits: is there anything left to look at
        r.flags = RAY_CHIP_HIT_TRIANGLE | (hit ? 16u : 0u) | (h.clockwise ? 0u : RAY_CHIP_BACK);
        r.b = as_type<uint>(h.t); r.c = as_type<uint>(h.u); r.d = as_type<uint>(h.v);
        return r;
    }
    const float3 corner = as_type<float3>(uint3(w0.y << 16u, w0.y & 0xffff0000u, w0.z << 16u));
    const uint3 exponent = uint3(w3.z >> 16u & 255u, w3.z >> 24u, w3.w & 255u);
    const float3 unit = as_type<float3>((max(exponent, 8u) - 7u) << 23u);
    const uint count = min(w3.w >> 8u & 255u, 8u);
    const uint words[13] = {w0.z >> 16u, w0.w, w1.x, w1.y, w1.z, w1.w, w2.x, w2.y, w2.z, w2.w, w3.x, w3.y, w3.z & 0xffffu}; // from byte 8 on; the first has only two of its bytes
    float key[8];
    uint hits = 0u;
    for (uint c = 0u; c < 8u; ++c) {
        // Six bytes from 10 + 6 c on. words[0] holds the bytes 10 and 11, words[k] the four from 8 + 4 k on.
        const uint from = 10u + 6u * c, k = (from - 8u) >> 2u;
        const uint a = k == 0u ? words[0] : words[k], b = words[k + 1u];
        const uint x = k == 0u ? (a & 0xffffu) | b << 16u : (from & 2u) != 0u ? a >> 16u | b << 16u : a, y = k == 0u || (from & 2u) != 0u ? b >> 16u : b & 0xffffu;
        const float3 l = corner + unit * float3(uint3(x & 255u, x >> 8u & 255u, x >> 16u & 255u)), h = corner + unit * float3(uint3(x >> 24u, y & 255u, y >> 8u & 255u));
        const bool3 back = p.inv < 0.0f;
        const float3 n = (select(l, h, back) - p.o) * p.inv, f = (select(h, l, back) - p.o) * p.inv;
        float tn = fmax3(n.x, n.y, n.z), tf = fmin3(f.x, f.y, f.z);
        tn *= tn < 0.0f ? 1.000001f : 0.999999f; tf *= tf < 0.0f ? 0.999999f : 1.000001f; // as hits_box
        tn = fmax(tn, lo);
        key[c] = tn;
        hits |= (c < count && tn <= fmin(tf, hi)) ? 1u << c : 0u;
    }
    const uint n = popcount(hits);
    for (uint c = 0u; c < 8u; ++c) {
        if ((hits >> c & 1u) == 0u) continue;
        uint before = 0u;
        for (uint k = 0u; k < 8u; ++k) before += ((hits >> k & 1u) != 0u && (key[k] < key[c] || (key[k] == key[c] && k < c))) ? 1u : 0u;
        r.c |= c << (8u + 3u * (n - 1u - before));
    }
    r.flags = n << 4u;
    r.c |= n != 0u ? 5u + 3u * n : 0u; // where the nearest one is: 8 + 3 (n - 1)
    return r;
}
