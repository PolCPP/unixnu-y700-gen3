// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// Whose fingers the touch screen carries: the panel's or the ones a computer sends over the cable. Each source reports all of its own fingers, so
// with both at work macOS saw one finger land and lift 240 times a second, and its gesture code never came back from one event (WindowServer at
// 100 %, screen frozen; run-7p-214747 at 1168 s). The panel wins: a stroke from the cable is lifted first and the rest of it dropped.
#ifndef TB321FU_TOUCH_TURN_H
#define TB321FU_TOUCH_TURN_H
struct TouchTurn {
    enum Who : unsigned char {Nobody, Panel, Cable} who;
    bool skip;                                     // the rest of the cable's stroke is dropped, up to its last finger's lift
    enum Verdict {Pass, Drop, LiftThenPass};
    Verdict next(bool cable, unsigned count)
    {
        if (!cable) {
            if (!count && who == Cable) {
                return Drop;
            }
            const bool lift = count && who == Cable;
            skip = skip || lift;
            who = count ? Panel : Nobody;
            return lift ? LiftThenPass : Pass;
        }
        if (skip || who == Panel) {
            skip = count != 0;
            return Drop;
        }
        who = count ? Cable : Nobody;
        return Pass;
    }
};
#endif
