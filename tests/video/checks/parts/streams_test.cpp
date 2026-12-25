// SPDX-License-Identifier: BSD-2-Clause-Patent
// The VP9 and AV1 readers over the driver's own clips (real encoders' output), then over cut and damaged ones: no read outside.
#include "IrisVp9.h"
#include "IrisAv1.h"
#include "Tb321fuVideoClips.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
using namespace iris;

template <typename F> static void alone(const uint8_t *p, uint32_t n, F f) {   // in its own block, so a read past it is seen
    std::unique_ptr<uint8_t[]> copy(new uint8_t[n ? n : 1]);
    memcpy(copy.get(), p, n);
    f(copy.get(), n);
}
int main() {
    unsigned seen = 0, superframes = 0, sequences = 0;
    srand(7);
    for (const auto &clip : kTb321fuVideoClips) {
        const bool vp = clip.codec == 4;
        if (!vp && clip.codec != 8) continue;
        ++seen;
        const uint8_t *p = clip.bytes;
        unsigned keys = 0, shown = 0;
        for (uint32_t i = 0; i < clip.units; p += clip.sizes[i++]) {
            const uint32_t n = clip.sizes[i];
            bool key = false;
            alone(p, n, [&](uint8_t *q, uint32_t m) {
                if (vp) {
                    vp9::Frame f;
                    assert(vp9::sample(q, m, f));
                    key = f.key; shown += f.shown;
                    superframes += (q[m - 1] & 0xe0) == 0xc0;
                } else {
                    av1::Unit u;
                    assert(av1::unit(q, m, u));
                    key = u.key; ++shown; sequences += u.sequence;
                    assert(!key || u.sequence);
                }
            });
            assert(key || i);
            keys += key;
            for (unsigned cut = 0; cut < 40 && cut < n; ++cut)
                alone(p, cut, [&](uint8_t *q, uint32_t m) { vp9::Frame f; av1::Unit u; vp9::sample(q, m, f); av1::unit(q, m, u); });
            for (unsigned turn = 0; turn < 60; ++turn)
                alone(p, n, [&](uint8_t *q, uint32_t m) {
                    for (unsigned k = 0; k < 4; ++k) q[rand() % (turn & 1 && m > 24 ? 24 : m)] = uint8_t(rand());
                    if (turn % 3 == 0) q[m - 1] = uint8_t(0xc0 | (rand() & 31));
                    vp9::Frame f; av1::Unit u; vp9::sample(q, m, f); av1::unit(q, m, u);
                });
        }
        assert(shown == clip.pictures && keys >= 2);
    }
    printf("%u clips, %u superframes, %u sequence headers\n", seen, superframes, sequences);
    assert(seen == 4 && superframes && sequences);
    bool ten = true;
    const uint8_t v8[12] = {1, 0, 0, 0, 0, 41, 0x82}, v10[12] = {1, 0, 0, 0, 2, 41, 0xa2}, v444[12] = {1, 0, 0, 0, 1, 41, 0x86};
    assert(vp9::config(v8, 12, ten) && !ten && vp9::config(v10, 12, ten) && ten && !vp9::config(v444, 12, ten) && !vp9::config(v8, 11, ten));
    const uint8_t a8[4] = {0x81, 8, 0x0c}, a10[4] = {0x81, 8, 0x4c}, mono[4] = {0x81, 8, 0x1c}, high[4] = {0x81, 0x28, 0x0c}, old[4] = {0x01, 8, 0x0c};
    assert(av1::config(a8, 4, ten) && !ten && av1::config(a10, 4, ten) && ten);
    assert(!av1::config(mono, 4, ten) && !av1::config(high, 4, ten) && !av1::config(old, 4, ten) && !av1::config(a8, 3, ten));
    // temporal delimiter, sequence header, a key frame; then a unit that only shows an earlier frame
    const uint8_t whole[] = {0x12, 0x00, 0x0a, 0x01, 0x00, 0x32, 0x01, 0x10}, again[] = {0x12, 0x00, 0x1a, 0x01, 0xa8};
    av1::Unit u;
    assert(av1::unit(whole, sizeof whole, u) && u.key && u.sequence && u.delimiter == 2);
    assert(av1::unit(again, sizeof again, u) && !u.key && !u.sequence && u.delimiter == 2);
    assert(!av1::unit(whole, 5, u));   // no frame in it
    printf("streams: VP9 and AV1 readers over %u clips, %u superframes, records, cut and damaged data: ok\n", seen, superframes);
}
