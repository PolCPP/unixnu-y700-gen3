// The parts that decide: wrong tries, who may do what, when the normal login comes back, and that only the right PIN opens the password.
#include "OPDUnlockCore.h"
#include <cassert>
using namespace opd_unlock;
int main() {
    assert(!mustRescue(119, 119, true) && mustRescue(120, 120, false) && !mustRescue(5000, 9, false) && mustRescue(600, 9, true) && !mustRescue(599, 9, true));
    const std::string helper = "/System/Library/Frameworks/Security.framework/Versions/A/MachServices/SecurityAgent.bundle/Contents/XPCServices/SecurityAgentHelper-arm64.xpc/Contents/MacOS/SecurityAgentHelper-arm64";
    assert(peerRights(92, helper).lockScreen && !peerRights(501, helper).lockScreen && !peerRights(92, "/tmp" + helper).lockScreen);
    const std::string app = "/Applications/PIN Lock.app/Contents/MacOS/pin-lock";
    assert(peerRights(501, app).controlCentre && mayDisableAuthDb(peerRights(501, app), true) && !mayDisableAuthDb(peerRights(501, app), false) && !mayDisableAuthDb(peerRights(501, "/tmp/x"), true));
    assert(peerRights(501, "/System/Volumes/Data" + app).controlCentre && !peerRights(501, "/x" + app).controlCentre);
    assert(!mayTrySecret(peerRights(501, app)) && mayTrySecret(peerRights(0, "")));
    std::string n; assert(normalizePin("482913", n) && n == "482913" && !normalizePin("123", n) && !normalizePin("123456789", n));
    LockoutState l; int64_t t = 1000; LockoutDecision d{};
    for (int i = 0; i < 5; i++) d = recordFailedAttempt(l, t);
    assert(d.cooldownRemaining == 30 && !evaluateLockout(l, t + 5).allowed && evaluateLockout(l, t + 31).allowed);
    for (int i = 0; i < 5; i++) d = recordFailedAttempt(l, t += 1000);
    assert(d.forceNativePassword); recordSuccessfulAuth(l, t); assert(evaluateLockout(l, t).allowed);
    uint8_t salt[kSaltLen] = {1}, iv[kIvLen] = {2}; VaultSlot s; std::string out;
    assert(encryptSlot("482913", "secret \"\\ñ", "me", "UUID", "pin", salt, iv, kDefaultPbkdf2Iters, s));
    assert(decryptSlot(s, "482913", "me", "UUID", 1, "pin", out) && out == "secret \"\\ñ");
    assert(!decryptSlot(s, "482914", "me", "UUID", 1, "pin", out) && !decryptSlot(s, "482913", "me", "OTHER", 1, "pin", out));
    std::string back; assert(json_detail::findJsonString("{\"a\":\"" + json_detail::escape("p\"\\/ñ") + "\"}", "a", back) && back == "p\"\\/ñ");
    puts("lock parts: ok");
}
