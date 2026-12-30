// SPDX-License-Identifier: BSD-2-Clause-Patent
// The rule that wakes the USB port for a computer and lets it rest after one, on a computer:
#include <cstdio>
#include "../../package/usb/Tb321fuUsb.h"
static int bad;
#define CHECK(x) do { if (!(x)) { ++bad; std::printf("line %d: %s\n", __LINE__, #x); } } while (0)
static int mute(void)
{
    int wrong = 0;
    auto expect = [&](bool ok, const char *what) { if (!ok) { ++wrong; std::printf("mute: %s\n", what); } };
    ConsoleMute m;
    bool any = false;
    for (uint32_t i = 1; i <= 100; ++i) any |= m.second(true, i, true);
    expect(!any, "restarted while reports arrive");
    int n = 0, first = 0;
    for (int s = 1; s <= 60; ++s) if (m.second(true, 100, true)) { ++n; if (!first) first = s; }
    expect(n == 3 && first == 5, "silent: afresh after 5 s, three times at most");
    expect(!m.second(true, 101, true), "a report ends the count");
    n = 0;
    for (int s = 0; s < 5; ++s) n += m.second(true, 101, true);
    expect(n == 1, "a new silence counts anew");
    ConsoleMute q;
    any = q.second(false, 7, true);
    for (int s = 0; s < 60; ++s) any |= q.second(false, 7, true);      // nothing to say
    for (int s = 0; s < 60; ++s) any |= q.second(true, 7, false);      // nobody there
    expect(!any, "left alone without text or without a computer");
    return wrong;
}

int main()
{
    using P = PortCare;
    {   // a start from storage, nothing plugged, then a computer
        P p;
        for (int i = 0; i < 100; ++i) CHECK(p.second(1, false) == P::Nothing);
        CHECK(p.second(1, true) == P::Wake);
        for (int i = 0; i < 1000; ++i) CHECK(p.second(2, true) == P::Nothing);
        for (int i = 0; i < 4; ++i) CHECK(p.second(2, false) == P::Nothing);
        CHECK(p.second(2, true) == P::Nothing);             // a short gap starts the count again
        for (int i = 0; i < 4; ++i) CHECK(p.second(2, false) == P::Nothing);
        CHECK(p.second(2, false) == P::Rest);
        for (int i = 0; i < 100; ++i) CHECK(p.second(1, false) == P::Nothing);
        CHECK(p.second(1, true) == P::Wake);                // the next plug
    }
    {   // it does not wake: four tries, the later ones with supplies, then only at the next plug
        P p;
        int plain = 0, rails = 0;
        for (int i = 0; i < 1000; ++i) { const P::Do d = p.second(1, true); plain += d == P::Wake; rails += d == P::WakeRails; CHECK(d != P::Rest); }
        CHECK(plain == 1 && rails == 3);
        CHECK(p.second(1, false) == P::Nothing && p.second(1, true) == P::Wake);
    }
    {   // a start over USB before the type-C manager is up: no rest before it named a source once
        P p;
        for (int i = 0; i < 100; ++i) CHECK(p.second(2, false) == P::Nothing);
        CHECK(p.second(2, true) == P::Nothing);
        int rests = 0;
        for (int i = 0; i < 6; ++i) rests += p.second(2, false) == P::Rest;
        CHECK(rests == 1);
    }
    {   // not asked for, or lent to a host or a sleep: hands off
        P p;
        CHECK(p.second(2, true) == P::Nothing);
        for (int i = 0; i < 100; ++i) CHECK(p.second(3, i & 1) == P::Nothing && p.second(0, true) == P::Nothing);
        for (int i = 0; i < 100; ++i) CHECK(p.second(3, false) == P::Nothing);
        for (int i = 0; i < 4; ++i) CHECK(p.second(2, false) == P::Nothing);
        CHECK(p.second(2, false) == P::Rest);
    }
    bad += mute();
    std::puts(bad ? "FAILED" : "port care: all good");
    return bad != 0;
}
