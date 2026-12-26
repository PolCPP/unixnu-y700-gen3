// SPDX-License-Identifier: BSD-2-Clause-Patent
// The brightness slider's feel. macOS asks for light in nits: 936 e^-3.80(1-x) for the slider's upper half, 140 e^-9.71(0.5-x) below, never under 2
// (measured 2026-12-26), so half way was only 140 nits and everything under a quarter the lowest light. Here half way gives what three quarters gave
// (362 nits); both ends stay. In between: 3832 e^-4.092((1-x)/0.9375)^2.323. macOS hears its own numbers back, or the slider would move by itself.
#pragma once
#include <stdint.h>

struct LightPoint { uint32_t asked, level; };              // nits << 16; the backlight's level, 64 (15.6 nits) to 3832 (936 nits)
constexpr LightPoint kLightCurve[] = {
    {131072, 64}, {147934, 73}, {188587, 93}, {240412, 117}, {306478, 147}, {390700, 183}, {498066, 226}, {634936, 276}, {809419, 335},
    {1031851, 403}, {1315408, 481}, {1676887, 569}, {2137703, 667}, {2725152, 777}, {3474035, 898}, {4428714, 1029}, {5645743, 1171},
    {7197216, 1322}, {9166998, 1482}, {10080998, 1649}, {11086130, 1822}, {12191480, 1998}, {13407038, 2176}, {14743795, 2355},
    {16213834, 2531}, {17830444, 2703}, {19608238, 2868}, {21563289, 3024}, {23713270, 3170}, {26077616, 3303}, {28677700, 3422},
    {31537027, 3527}, {34681445, 3616}, {38139379, 3689}, {41942088, 3746}, {46123949, 3788}, {50722764, 3815}, {55780107, 3829},
    {61341696, 3832},
};
constexpr unsigned kLightPoints = sizeof(kLightCurve) / sizeof(kLightCurve[0]);

constexpr uint32_t lightLevel(uint32_t asked)
{
    if (asked <= kLightCurve[0].asked) return kLightCurve[0].level;
    for (unsigned i = 1; i < kLightPoints; ++i) {
        const LightPoint a = kLightCurve[i - 1], b = kLightCurve[i];
        if (asked > b.asked) continue;
        const uint64_t span = b.asked - a.asked;
        return a.level + static_cast<uint32_t>((static_cast<uint64_t>(asked - a.asked) * (b.level - a.level) + span / 2) / span);
    }
    return kLightCurve[kLightPoints - 1].level;
}
constexpr uint32_t lightAsked(uint32_t level)               // the way back
{
    if (level <= kLightCurve[0].level) return kLightCurve[0].asked;
    for (unsigned i = 1; i < kLightPoints; ++i) {
        const LightPoint a = kLightCurve[i - 1], b = kLightCurve[i];
        if (level > b.level) continue;
        const uint64_t span = b.level - a.level;
        return a.asked + static_cast<uint32_t>((static_cast<uint64_t>(level - a.level) * (b.asked - a.asked) + span / 2) / span);
    }
    return kLightCurve[kLightPoints - 1].asked;
}
