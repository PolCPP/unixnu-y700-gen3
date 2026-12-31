// chip_check.h - the nodes for the instruction (ray_chip.metal) of one structure, read as Mesa's description has it, in double precision: every leaf with a box
// is reached once, by nodes of 2 to 8 children (a single child is stored twice), and every packed box holds the box of the binary tree and is hardly wider.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static long chipChecked, chipLeaves; // structures with such nodes, and their leaves
static std::string check_chip(const char *b) {
    const uint32_t *h = (const uint32_t *)b, n = h[2], slots = h[3], at = h[28], root = h[29] & 7, count = h[31]; const bool tris = h[29] & 256;
    if (!at) return "";
    if (tris && h[1]) return "chip triangles in a structure of something else";
    if (at & 63) return "chip nodes not on a multiple of 64";
    const uint64_t bytes = *(const uint64_t *)(h + 4); const char *base = b + at; std::vector<uint32_t> seen(n); uint32_t levels = 0; while (1u << levels < slots) ++levels;
    const uint64_t inner = levels ? 1 + (slots - (1u << root)) / 7 : 0;
    if (levels && (root < 1 || root > 3 || (levels - root) % 3)) return "chip root";
    if (at + (inner + (tris ? n : 0)) * 64 != bytes) return "chip nodes of another size";
    struct S { uint64_t number; uint32_t node; }; std::vector<S> todo{{0, 1}}; char t[240];
    struct V { float x[3]; }; auto top = [](uint32_t c) { return 31u - (uint32_t)__builtin_clz(c); };
    auto box = [&](uint32_t c, V &lo, V &hi) {
        if (c < slots) { const char *x = b + 128 + 32ull * c; memcpy(&lo, x, 12); memcpy(&hi, x + 16, 12); return; }
        if (h[1] == 2) { const char *x = b + 128 + 32ull * slots + 48ull * (c - slots); memcpy(&lo, x, 12); memcpy(&hi, x + 16, 12); return; }
        const char *l = b + 128 + 32ull * slots + 48ull * (c - slots); lo = {{INFINITY, INFINITY, INFINITY}}; hi = {{-INFINITY, -INFINITY, -INFINITY}};
        for (int k = 0; k < 3; ++k) { V v; memcpy(&v, l + 16 * k, 12); for (int a = 0; a < 3; ++a) { lo.x[a] = std::min(lo.x[a], v.x[a]); hi.x[a] = std::max(hi.x[a], v.x[a]); } } };
    while (!todo.empty()) {
        const S s = todo.back(); todo.pop_back();
        if (s.node >= slots) {
            const uint32_t leaf = s.node - slots; if (leaf >= count) return "a chip node leads to a leaf without a box";
            ++seen[leaf]; if (s.number != inner + leaf) return "a leaf's number"; if (!tris) continue;
            const uint32_t *w = (const uint32_t *)(base + s.number * 64), *l = (const uint32_t *)(b + 128 + 32ull * slots + 48ull * leaf);
            if (w[0] != leaf || w[15] != 1u << 25 || memcmp(w + 1, l, 12) || memcmp(w + 4, l + 4, 12) || memcmp(w + 7, l + 8, 12)) return "a chip triangle";
            continue; }
        const uint8_t *m = (const uint8_t *)base + s.number * 64; const uint32_t *w = (const uint32_t *)m, wide = 1u << (s.node == 1 ? root : 3), first = s.node * wide; const int kids = m[61];
        if (kids < 2 || kids > (int)wide || m[62] || m[63]) { snprintf(t, sizeof t, "chip node %llu has %d children", s.number, kids); return t; }
        int real = 0; for (uint32_t c = first; c < first + wide; ++c) if ((c << (levels - top(c))) - slots < count) ++real;
        if (real != kids && !(real == 1 && kids == 2)) { snprintf(t, sizeof t, "chip node %llu: %d children, %d with leaves", s.number, kids, real); return t; }
        const uint64_t next = first >= slots ? inner : 1 + ((1ull << top(first)) - (1u << root)) / 7; if (w[0] != next + (first - (1u << top(first)))) return "a chip node's first child";
        if (h[1] == 1 && first >= slots) { for (int c = 0; c < real; ++c) todo.push_back({w[0] + (uint64_t)c, first + c}); continue; } // the boxes of instances are not in the structure
        for (int a = 0; a < 3; ++a) {
            uint16_t half; memcpy(&half, m + 4 + 2 * a, 2); const uint32_t bits = (uint32_t)half << 16; float origin; memcpy(&origin, &bits, 4); const double unit = ldexp(1.0, (int)m[58 + a] - 134);
            double least = INFINITY, most = -INFINITY; for (int c = 0; c < real; ++c) { V lo, hi; box(first + c, lo, hi); least = std::min<double>(least, lo.x[a]); most = std::max<double>(most, hi.x[a]); }
            for (int c = 0; c < kids; ++c) {
                V lo, hi; box(first + (real == 1 ? 0 : c), lo, hi); const double l = origin + m[10 + 6 * c + a] * unit, u = origin + m[13 + 6 * c + a] * unit, slack = (most - least) / 50 + std::max(fabs(least), fabs(most)) / 60 + 1e-30; // 8 bits for the box, 7 for where it begins
                const bool in = l <= lo.x[a] && u >= hi.x[a], fits = l >= lo.x[a] - slack && u <= hi.x[a] + slack;
                if (!in || !fits) { snprintf(t, sizeof t, "chip box %llu.%d axis %d: %.9g..%.9g %s %.9g..%.9g", s.number, c, a, l, u, in ? "is too wide for" : "does not hold", lo.x[a], hi.x[a]); return t; } } }
        for (int c = 0; c < real; ++c) todo.push_back({w[0] + (uint64_t)c, first + c}); }
    for (uint32_t i = 0; i < count; ++i) if (seen[i] != 1) return "a leaf that the chip nodes do not reach once";
    ++chipChecked; chipLeaves += count; return ""; }
