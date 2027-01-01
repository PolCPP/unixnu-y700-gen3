// SPDX-License-Identifier: BSD-2-Clause-Patent
// The charge limit and passthrough: when charging rests, and how the one switch of the charger's firmware is kept as wanted. Nothing of the
// kernel in here, so tests/charge.cpp runs the same code on a computer.
//
// The switch only pauses and resumes charging. The charger goes on feeding the tablet, the battery rests. The shape of the limit (two wishes, the
// lower one holds; a raised limit charges at once) and the bit macOS is told follow the OPPO Pad Mini project (GuangYiDing/OPPO-Pad-Mini-macOS-Release,
// pull request 322, BSD-2-Clause-Patent).
#ifndef TB321FU_CHARGE_LIMIT_H
#define TB321FU_CHARGE_LIMIT_H
#include <stdint.h>

namespace tb321fu_charge {

constexpr uint32_t kLimitLeast = 50, kLimitMost = 95;            // kern.tb321fu_charge_limit; macOS itself may ask for up to 100, which is none
constexpr int      kLimitGap = 5;                                // charging starts again so far below the limit
constexpr int      kBypassAbove = 20, kBypassUntil = 15;         // passthrough begins above the first and gives up at the second
constexpr int      kAsleepLeast = 20;                            // with less than this no pause goes into a sleep: nobody could end it there
constexpr unsigned kBlindRounds = 2;                             // so many rounds in a row without percentage and cable: charge
constexpr int64_t  kReasonLimit = 1LL << 24;                     // NotChargingReason: held by the charge limit

constexpr bool validOwn(uint32_t percent) { return percent == 0 || (percent >= kLimitLeast && percent <= kLimitMost); }
constexpr bool validMacos(uint32_t percent) { return percent == 0 || (percent >= kLimitLeast && percent <= 100); }

// Two may ask for a limit: whoever writes kern.tb321fu_charge_limit, and macOS (System Settings, by way of Tb321fuSmc.cpp). Each is kept by itself.
struct Wishes { uint32_t own, macos; bool bypass, keepAsleep; };
constexpr uint32_t inForce(const Wishes &w) {
    const uint32_t own = w.own && w.own < 100 ? w.own : 100, macos = w.macos && w.macos < 100 ? w.macos : 100, lower = own < macos ? own : macos;
    return lower < 100 ? lower : 0;
}

struct Seen { bool good, online; int percent; };                 // good: percentage and cable are known
enum Going { kStays, kSleeps, kEnds };                           // awake; about to sleep; about to restart or to turn off
enum Hold { kCharge, kLimit, kBypass };

// The temperature has no say: a pause can only cool the battery, and what the firmware does against heat it does whatever is asked here. A pause that
// ended with the heat would start charging in the middle of a hot game.
struct Rules {
    bool limitHold = false, bypassHold = false;
    int last = -1;                                               // the last percentage known
    uint32_t lastLimit = 0;
    unsigned blind = 0;

    Hold hold() const { return limitHold ? kLimit : bypassHold ? kBypass : kCharge; }
    Hold charge() { limitHold = bypassHold = false; return kCharge; }
    Hold rest(uint32_t limit) { limitHold = true; lastLimit = limit; return hold(); }   // into a sleep, a little below the limit (Tb321fuChargeWatch.h)
    Hold decide(const Wishes &w, const Seen &s, Going going) {
        const uint32_t limit = inForce(w);
        if (!limit) limitHold = false;
        if (!w.bypass) bypassHold = false;
        if (s.good) last = s.percent, blind = 0;
        if (going == kEnds) return charge();
        if (going == kSleeps) return w.keepAsleep && last >= kAsleepLeast ? hold() : charge();
        if (!s.good) {
            if (blind < kBlindRounds) ++blind;
            return blind >= kBlindRounds ? charge() : hold();
        }
        if (!s.online) return charge();
        bypassHold = w.bypass && s.percent > (bypassHold ? kBypassUntil : kBypassAbove);
        const bool held = limitHold && limit <= lastLimit;       // a limit that went up: charge to the new one at once
        limitHold = limit && (held ? s.percent > static_cast<int>(limit) - kLimitGap : s.percent >= static_cast<int>(limit));
        lastLimit = limit;
        return hold();
    }
};

// What the firmware was asked and what it has confirmed. A request can be lost, or its answer, or be refused; a firmware that starts again forgets.
struct Switch {
    enum Known : uint8_t { kUnknown, kCharging, kPaused };
    enum Say : uint8_t { kNothing, kSayPaused, kSayCharging, kSayGaveUp };
    static constexpr unsigned kTries = 5, kDenials = 3, kMuteRounds = 3;
    static constexpr uint64_t kAgainMs = 2000, kSlowMs = 60000, kSettleMs = 15000;

    bool pause = false;                  // wanted
    Known have = kUnknown;               // confirmed
    bool mayPause = false;               // a pause was sent, and nothing has proved since that charging is on
    bool gaveUp = false, told = false;
    unsigned fails = 0, denied = 0, mute = 0;
    uint64_t next = 0, agreed = 0;       // agreed: when the firmware last said yes, or did as it had said
    uint32_t sent = 0, acknowledged = 0, refused = 0, lost = 0;

    bool right() const { return have == (pause ? kPaused : kCharging); }
    void news() { fails = denied = 0; gaveUp = false; next = 0; }        // another wish, cable, link or a wake: try afresh
    void forget() { have = kUnknown; news(); }
    void want(bool now) { if (now != pause) { pause = now; news(); } }

    // The value to send now: 0 pauses, 1 resumes, -1 nothing. A pause is given up; a resume that is owed never is, it only becomes rare.
    int due(uint64_t now) const {
        if (right() || now < next || (gaveUp && (pause || !mayPause))) return -1;
        return pause ? 0 : 1;
    }
    void sending(int value) { ++sent; if (value == 0) mayPause = true; }
    // result: 1 acknowledged, 0 no answer, -1 refused.
    Say answered(int value, int result, uint64_t now) {
        if (result > 0) {
            ++acknowledged;
            have = value ? kCharging : kPaused;
            fails = 0; next = 0; mute = 0;
            agreed = now;
            gaveUp = false;
            if (!denied) told = false;
            return value ? kSayCharging : kSayPaused;
        }
        if (result < 0) ++refused;
        else { ++lost; have = kUnknown; }
        next = now + kAgainMs;
        return ++fails >= kTries ? giveUp(now) : kNothing;
    }
    // Only while a pause is or may be in force: what the firmware says it does (1 charging allowed, 0 not, -1 no answer). It looks at the switch
    // every two seconds, and only with a charger; only a contradiction that lasts counts.
    bool curious() const { return have == kPaused || mayPause; }
    Say applied(int charging, bool online, uint64_t now) {
        if (have == kUnknown) return kNothing;
        if (!online || charging < 0) {
            agreed = now;
            if (have == kCharging && (!online || ++mute >= kMuteRounds)) { mayPause = false; mute = 0; }
            return kNothing;
        }
        mute = 0;
        if ((charging != 0) == (have == kCharging)) {
            denied = 0;
            agreed = now;
            if (have == kCharging) mayPause = false;
            return kNothing;
        }
        if (now - agreed < kSettleMs) return kNothing;
        have = kUnknown;
        next = 0;
        return ++denied >= kDenials ? giveUp(now) : kNothing;
    }
private:
    Say giveUp(uint64_t now) {
        gaveUp = true;
        next = now + kSlowMs;
        if (told) return kNothing;
        told = true;
        return kSayGaveUp;
    }
};

}  // namespace tb321fu_charge
#endif
