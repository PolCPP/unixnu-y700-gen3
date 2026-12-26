// Host test of LightFilter (Tb321fuLight.h): what macOS is told of the light, over simulated minutes.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "../../package/input/Tb321fuLight.h"
struct Run {
    LightFilter f; uint64_t ms = 100000; unsigned changes = 0, posts = 0; uint32_t last = 0;
    void go(int32_t (*light)(uint64_t), uint64_t length, uint32_t percent = 35) {
        const uint64_t start = ms;
        for (; ms < start + length; ms += 100) if (f.step(light(ms - start), ms, percent)) {
            ++posts; if (f.mlux != last) {++changes; last = f.mlux;}
        }
    }
};
int main() {
    {Run r; r.go([](uint64_t) {return 200000;}, 100); assert(r.changes == 1 && r.last == 200000);            // told at once
     r.go([](uint64_t t) {return t % 1000 < 500 ? 200000 : 235000;}, 60000); assert(r.changes == 1);         // flicker inside the room
     assert(r.posts >= 29 && r.posts <= 32);                                                                 // repeated every 2 s
     r.go([](uint64_t t) {return t < 2000 ? 20000 : 200000;}, 10000); assert(r.changes == 1);                // a hand's shadow
     r.go([](uint64_t) {return 20000;}, 2900); assert(r.changes == 1);
     r.go([](uint64_t) {return 20000;}, 200); assert(r.changes == 2 && r.last == 20000);                     // stays dark: after 3 s
     r.go([](uint64_t) {return 900000;}, 1400); assert(r.changes == 2);
     r.go([](uint64_t) {return 900000;}, 300); assert(r.changes == 3 && r.last == 900000);                   // brighter: after 1.5 s
     r.go([](uint64_t) {return 0;}, 5000); assert(r.last == TB_LIGHT_LEAST_MLUX);                            // never told of darkness
     r.go([](uint64_t) {return -5;}, 5000); assert(r.last == TB_LIGHT_LEAST_MLUX);
     r.go([](uint64_t) {return 2000000000;}, 5000); assert(r.last == TB_LIGHT_MOST_MLUX);
     r.f.forget(); r.go([](uint64_t) {return 50000;}, 100); assert(r.last == 50000);}                        // after the dark: at once
    {Run r; srand(1); r.go([](uint64_t t) {return int32_t(100000 + (t % 7000 > 5800 ? 90000 : 0) + rand() % 20000);}, 300000);
     assert(r.changes == 1);}                                                                                // short bursts never pass
    {Run r; r.go([](uint64_t t) {return int32_t(10000 + t * 10);}, 60000); printf("a slow dawn, 10 to 610 lux in a minute: %u changes\n", r.changes);
     assert(r.changes > 3 && r.changes < 14);}
    // The descriptor: walk the items, count the bits of each report.
    unsigned size = 0, count = 0, feature = 0, input = 0, depth = 0;
    for (unsigned i = 0; i < sizeof(kLightDescriptor);) {
        const uint8_t item = kLightDescriptor[i]; const unsigned n = (item & 3) == 3 ? 4 : item & 3; uint32_t v = 0;
        assert(i + 1 + n <= sizeof(kLightDescriptor));
        for (unsigned k = 0; k < n; ++k) v |= uint32_t(kLightDescriptor[i + 1 + k]) << (8 * k);
        switch (item & 0xfc) {case 0x74: size = v; break; case 0x94: count = v; break; case 0xb0: feature += size * count; break;
                              case 0x80: input += size * count; break; case 0xa0: ++depth; break; case 0xc0: --depth; break;}
        i += 1 + n;
    }
    assert(!depth && feature == 9 * 8 && input == 32);   // ten and five bytes with the report number
    puts("light filter and descriptor: ok");
}
