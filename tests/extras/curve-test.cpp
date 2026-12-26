// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host test of Tb321fuLightCurve.h: ends, half way, always brighter with more, and the way back.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "../../package/power/Tb321fuLightCurve.h"
static uint32_t slider(double x) { const double n = x >= .5 ? 936 * exp(-3.8017 * (1 - x)) : 140 * exp(-9.7117 * (.5 - x)); return uint32_t((n < 2 ? 2 : n) * 65536); }
int main()
{
    assert(lightLevel(0) == 64 && lightLevel(2 << 16) == 64 && lightLevel(936u << 16) == 3832 && lightLevel(~0u) == 3832);
    assert(std::abs(int(lightLevel(slider(.5))) - 1482) <= 1);   // the level three quarters gave
    uint32_t last = 0;
    for (int i = 0; i <= 1000; ++i) {
        const uint32_t level = lightLevel(slider(i / 1000.)), old = uint32_t(uint64_t(slider(i / 1000.)) * 3832 / (936u << 16));
        assert(level >= last && level >= 64 && level <= 3832 && level + 1 >= old); last = level;
    }
    for (uint32_t level = 64; level <= 3832; ++level) assert(lightLevel(lightAsked(level)) == level);
    for (uint32_t level = 65; level <= 3832; ++level) assert(lightAsked(level) > lightAsked(level - 1));
    puts("light curve: ok");
}
