// Host test of the cover's rules (Tb321fuCoverLogic.h).
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "../../package/power/Tb321fuCoverLogic.h"
struct Run {
    CoverLogic l; uint64_t ms = 1000; unsigned sleeps = 0, wakes = 0, paused = 0;
    void go(int closed, uint64_t length) {
        for (const uint64_t end = ms + length; ms < end; ms += 50) switch (l.step(closed, ms)) {
            case CoverLogic::Sleep: ++sleeps; break; case CoverLogic::Wake: ++wakes; break; case CoverLogic::Paused: ++paused; break; default: break;}
    }
};
int main() {
    {Run r; r.go(1, 600000); assert(!r.sleeps && !r.wakes);                              // closed from the start: nothing, ever
     r.go(0, 1000); assert(r.wakes == 1); r.go(1, 600000); assert(r.sleeps == 1);        // one sleep, and no second with the magnet near
     r.l.rebase(1); r.go(1, 600000); assert(r.sleeps == 1);                              // woken by the button, still closed: stays awake
     r.go(0, 1000); assert(r.wakes == 2);}
    {Run r; r.go(0, 1000); r.go(1, 100); r.go(0, 1000); assert(!r.sleeps && !r.wakes);   // a bounce
     r.go(1, 700); r.go(0, 1000); assert(!r.sleeps && r.wakes == 1);                     // a magnet passing by
     for (int i = 0; i < 1000; ++i) {r.go(i & 1, 50 + 50 * (rand() % 2));} assert(!r.sleeps);}
    {Run r; r.go(0, 1000); for (int i = 0; i < 30; ++i) {r.go(1, 1500); r.l.rebase(1); r.go(0, 500);}   // something loops: sleep, wake, sleep ...
     printf("a loop of a minute: %u sleeps, paused %u time(s)\n", r.sleeps, r.paused); assert(r.sleeps == 10 && r.paused == 2);
     r.go(0, 400000); r.go(1, 2000); assert(r.sleeps == 11);}                             // and works again after the pause
    {Run r; r.go(0, 1000); for (int i = 0; i < 20; ++i) {r.go(1, 10000); r.go(0, 10000);} assert(r.sleeps == 20 && !r.paused);}   // a user, every 20 s
    {CoverSleep s; s.begin(1, 5000); assert(!s.step(1, 5100)); assert(s.step(0, 5200)); assert(!s.step(0, 5300));}   // asleep closed, opened
    {CoverSleep s; s.begin(1, 10); assert(!s.step(0, 20) && !s.step(0, 500));}           // the first ms of the counter: harmless
    {CoverSleep s; s.begin(0, 5000); assert(!s.step(0, 6000)); assert(!s.step(1, 7000)); assert(!s.step(0, 7100));   // a magnet passes
     assert(!s.step(1, 8000)); assert(s.step(0, 9000));}                                 // closed in sleep, then opened
    puts("cover rules: ok");
}
