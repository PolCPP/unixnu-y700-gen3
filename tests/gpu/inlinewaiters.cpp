// clang++ -std=c++20 -Wall -Wextra -I PATH/TO/NativeMetal/objc/NativeAdrenoMetalV2 -o /tmp/iw tests/gpu/inlinewaiters.cpp && /tmp/iw
#include "InlineWaiters.h"
#include <cstdio>
#include <thread>
#include <vector>
static int n, bad;
#define OK(x) do { ++n; if (!(x)) { ++bad; printf("line %d: %s\n", __LINE__, #x); } } while (0)
static int until(NMV2InlineWaiters &w) { int i = 0; while (i < 100000 && !w.commits(500, false)) { w.waits(); ++i; } return i; }
int main()
{
    { NMV2InlineWaiters w; for (int i = 0; i < 4; ++i) { OK(!w.commits(500, false)); w.waits(); } OK(w.commits(500, false)); w.waits(); OK(w.commits(1024, false)); w.waits(); OK(!w.commits(1025, false)); w.waits(); OK(w.commits(500, false)); }
    { NMV2InlineWaiters w; int want[] = {4, 32, 256, 2048, 4096, 4096};       // the wrong guess costs one commit, the next is back at once
      OK(until(w) == want[0]);
      for (int k = 1; k < 6; ++k) { OK(!w.commits(500, false)); OK(!w.commits(500, false)); w.waits(); OK(until(w) == want[k] - 1); } }
    { NMV2InlineWaiters w; int in = 0; for (int i = 0; i < 100000; ++i) in += w.commits(500, false); OK(in == 0); }   // never waited for
    { NMV2InlineWaiters w; int in = 0; for (int i = 0; i < 100000; ++i) { in += w.commits(500, true); w.waits(); } OK(in == 0); }   // pictures, waited for
    { NMV2InlineWaiters w; int in = 0; for (int i = 0; i < 100000; ++i) { in += w.commits(500, false); if (i % 4) w.waits(); } OK(in == 0); }   // three waits, one without
    { NMV2InlineWaiters w; int in = 0; until(w); w.waits();                   // a picture that is not waited for, between waited jobs
      for (int i = 0; i < 100000; ++i) { in += w.commits(500, false); w.waits(); OK(!w.commits(200, true)); } OK(in == 1); }
    { NMV2InlineWaiters w; int in = 0; for (int i = 0; i < 100000; ++i) { in += w.commits(500, false); if (i % 5 != 4) w.waits(); }   // the worst rhythm: four waits, one without
      OK(in == 1); printf("four waits and one without, 100000 commits: %d inline\n", in); }
    { NMV2InlineWaiters w; long in = 0, wrong = 0; bool last = false; int row = 0, need = 4;       // the cleverest opponent: stops exactly when it is tried
      for (int i = 0; i < 10000000; ++i) { bool y = w.commits(500, false); in += y; if (last) ++wrong; last = y; if (!y) w.waits(); (void)row; (void)need; }
      printf("one that stops waiting exactly when it is tried: %ld wrong guesses in 10000000 commits\n", in); OK(in < 2500); }
    { NMV2InlineWaiters a, b; until(a); OK(!b.commits(500, false)); }
    { NMV2InlineWaiters w; std::vector<std::thread> t; for (int k = 0; k < 4; ++k) t.emplace_back([&] { for (int i = 0; i < 300000; ++i) { w.commits(500, i % 7 == 0); if (i % 3) w.waits(); } });
      for (auto &x : t) x.join(); uint32_t v = w.needed; OK(v == 4 || v == 32 || v == 256 || v == 2048 || v == 4096); OK(w.inRow <= 4096u + 4); }
    printf("inlinewaiters %s: %d checks, %d bad\n", bad ? "FAIL" : "PASS", n, bad);
    return bad != 0;
}
