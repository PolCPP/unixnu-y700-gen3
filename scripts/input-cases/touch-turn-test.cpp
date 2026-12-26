// SPDX-License-Identifier: BSD-2-Clause-Patent
// c++ -std=c++20 -I ../../package/input touch-turn-test.cpp && ./a.out - no mix of the two sources may reach the touch screen
#include <cstdio>
#include <cstdlib>
#include "TouchTurn.h"
int main()
{
    unsigned lifts = 0, passed[2] = {}, bad = 0;
    for (unsigned seed = 1; seed <= 20000; ++seed) {
        srand(seed);
        TouchTurn t = {};
        unsigned down[2] = {};             // what each source holds
        int shown = -1;                    // whose fingers macOS sees, -1 nobody
        bool cableSkips = false;
        for (unsigned n = 0; n < 200; ++n) {
            const unsigned s = rand() % 2;
            down[s] = rand() % 6 == 0 ? !down[s] : down[s];
            const auto v = t.next(s, down[s]);
            if (v == TouchTurn::LiftThenPass) { ++lifts; bad += shown != 1 || s; shown = -1; cableSkips = true; }
            if (v == TouchTurn::Drop) { bad += !s && down[0]; if (s && !down[1]) cableSkips = false; else if (s) cableSkips = true; continue; }
            bad += shown >= 0 && shown != int(s);                      // never one source's report over the other's fingers
            bad += s && down[1] && cableSkips;                         // never the middle of a stroke that was taken away
            if (s && !down[1]) cableSkips = false;
            shown = down[s] ? int(s) : -1;
            ++passed[s];
        }
        t.next(false, 0); t.next(true, 0);
        bad += t.next(true, 1) != TouchTurn::Pass || t.next(true, 0) != TouchTurn::Pass || t.who != TouchTurn::Nobody;
    }
    printf("%s: %u wrong, panel %u cable %u passed, %u taken over\n", bad ? "FAIL" : "PASS", bad, passed[0], passed[1], lifts);
    return bad != 0;
}
