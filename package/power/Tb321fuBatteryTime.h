// SPDX-License-Identifier: BSD-2-Clause-Patent
// How long the battery lasts, or takes to fill, from its charge and an average of its current. From the OPPO Pad Mini project
// (github.com/GuangYiDing/OPPO-Pad-Mini-macOS-Release, Opd2515PowerProto.h), names and rules unchanged. 65535 = not known; 20 hours at most.
// ma: positive charges the battery, as macOS counts.
#pragma once
#include <stdint.h>

namespace tb321fu_power {
constexpr int32_t kBatteryTimeUnknown    = 65535;
constexpr int32_t kBatteryTimeMaxMin     = 1200;
constexpr int32_t kBatteryMinDischgEstMa = 20;
constexpr int32_t kBatteryMinChgEstMa    = 50;
constexpr int32_t kBatteryWarnPct        = 10;

struct BatteryTimeEstimate {
    int32_t timeRemaining;
    int32_t avgTimeToEmpty;
    int32_t avgTimeToFull;
    bool    atWarnLevel;
};

// Convert raw PMIC-GLINK uA (positive = discharging) to macOS signed mA
// (positive = charging) without signed overflow on INT32_MIN.
inline int32_t batteryRawUaToSignedMa(int32_t rawIbatUa) {
    return static_cast<int32_t>(-static_cast<int64_t>(rawIbatUa) / 1000LL);
}

// Decode PMIC-GLINK kPropCapacity (0..10000 centi-percent -> 0..100%) with strict
// range validation; negative or > 10000 raw values are rejected instead of clamped.
inline bool batteryDecodeSocPct(bool hasRaw, int32_t rawCentiPct, int32_t &outPct) {
    if (!hasRaw || rawCentiPct < 0 || rawCentiPct > 10000) return false;
    outPct = static_cast<int32_t>((static_cast<int64_t>(rawCentiPct) + 50LL) / 100LL);
    if (outPct > 100) outPct = 100;
    return true;
}

// Resolve current capacity in mAh: reject missing/negative values, and treat 0
// (or < 1000 uAh truncating to 0 mAh) as invalid unless SOC is genuinely 0%.
inline int32_t batteryResolveCurMah(bool hasCurUah, int32_t curUah,
                                    bool hasPct, int32_t pct) {
    if (!hasCurUah || curUah < 0) return -1;
    const int32_t curMah = curUah / 1000;
    if (curMah > 0) return curMah;
    return (hasPct && pct == 0) ? 0 : -1;
}

// Resolve max capacity in mAh: prefer FullChargeCapacity (prop 17), fall back
// to DesignCapacity (prop 16) when missing or <= 0 mAh.
inline int32_t batteryResolveMaxMah(bool hasFullUah, int32_t fullUah,
                                    bool hasDesignUah, int32_t designUah) {
    if (hasFullUah && fullUah > 0) {
        const int32_t fullMah = fullUah / 1000;
        if (fullMah > 0) return fullMah;
    }
    if (hasDesignUah && designUah > 0) {
        const int32_t designMah = designUah / 1000;
        if (designMah > 0) return designMah;
    }
    return 0;
}

struct BatteryTimeEstimator {
    uint8_t mode   = 0u; // 0=none, 1=discharging, 2=charging, 3=ac_idle_or_full
    bool    hasAvg = false;
    int32_t avgMa  = 0;

    void reset() {
        mode   = 0u;
        hasAvg = false;
        avgMa  = 0;
    }

    BatteryTimeEstimate update(bool present, bool ext, bool charging, bool full,
                               bool hasPct, int32_t pct,
                               bool hasCurMah, int32_t curMah,
                               bool hasMaxMah, int32_t maxMah,
                               bool hasMa, int32_t ma) {
        if (!present) {
            reset();
            return { kBatteryTimeUnknown, kBatteryTimeUnknown, kBatteryTimeUnknown, false };
        }

        const bool warn = hasPct && !ext && pct >= 0 && pct <= kBatteryWarnPct;
        const int32_t effMax = (hasMaxMah && maxMah > 0) ? maxMah : 0;
        const bool validCurMah = hasCurMah && (curMah > 0 || (curMah == 0 && hasPct && pct == 0));
        const int32_t effCur = validCurMah
            ? curMah
            : ((effMax > 0 && hasPct && pct >= 0 && pct <= 100)
                   ? static_cast<int32_t>((static_cast<int64_t>(effMax) * pct + 50LL) / 100LL)
                   : -1);

        const uint8_t nextMode = !ext ? 1u : ((charging && !full) ? 2u : 3u);
        if (nextMode != mode) {
            mode   = nextMode;
            hasAvg = false;
            avgMa  = 0;
        }

        if (ext && full) {
            hasAvg = false;
            avgMa  = 0;
            return { 0, kBatteryTimeUnknown, 0, warn };
        }

        if (ext && !charging) {
            hasAvg = false;
            avgMa  = 0;
            return { kBatteryTimeUnknown, kBatteryTimeUnknown, kBatteryTimeUnknown, warn };
        }

        if (ext) {
            // Mode 2: ext && charging && !full
            if (hasMa) {
                if (ma > 0) {
                    if (!hasAvg) {
                        avgMa  = ma;
                        hasAvg = true;
                    } else {
                        avgMa = static_cast<int32_t>(
                            (3LL * static_cast<int64_t>(avgMa) + static_cast<int64_t>(ma) + 2LL) / 4LL);
                    }
                } else {
                    hasAvg = false;
                    avgMa  = 0;
                    return { kBatteryTimeUnknown, kBatteryTimeUnknown, kBatteryTimeUnknown, warn };
                }
            }

            const int32_t remMah = (effMax > 0 && effCur >= 0 && effMax > effCur) ? (effMax - effCur) : 0;
            if (effMax <= 0 || effCur < 0 || remMah == 0 || !hasAvg || avgMa < kBatteryMinChgEstMa) {
                return { kBatteryTimeUnknown, kBatteryTimeUnknown, kBatteryTimeUnknown, warn };
            }

            int64_t mins = (static_cast<int64_t>(remMah) * 60LL + static_cast<int64_t>(avgMa) / 2LL) /
                           static_cast<int64_t>(avgMa);
            if (mins < 1LL) mins = 1LL;
            if (mins > kBatteryTimeMaxMin) mins = kBatteryTimeMaxMin;
            const int32_t m = static_cast<int32_t>(mins);
            return { m, kBatteryTimeUnknown, m, warn };
        }

        // Mode 1: !ext (discharging)
        if (hasPct && pct <= 0 && effCur == 0) {
            hasAvg = false;
            avgMa  = 0;
            return { 0, 0, kBatteryTimeUnknown, warn };
        }

        if (hasMa) {
            if (ma < 0) {
                int64_t mag = -static_cast<int64_t>(ma);
                if (mag > static_cast<int64_t>(INT32_MAX)) {
                    mag = static_cast<int64_t>(INT32_MAX);
                }
                if (!hasAvg) {
                    avgMa  = static_cast<int32_t>(mag);
                    hasAvg = true;
                } else {
                    avgMa = static_cast<int32_t>(
                        (3LL * static_cast<int64_t>(avgMa) + mag + 2LL) / 4LL);
                }
            } else {
                hasAvg = false;
                avgMa  = 0;
                return { kBatteryTimeUnknown, kBatteryTimeUnknown, kBatteryTimeUnknown, warn };
            }
        }

        if (effCur < 0 || !hasAvg || avgMa < kBatteryMinDischgEstMa) {
            return { kBatteryTimeUnknown, kBatteryTimeUnknown, kBatteryTimeUnknown, warn };
        }

        int64_t mins = (static_cast<int64_t>(effCur) * 60LL + static_cast<int64_t>(avgMa) / 2LL) /
                       static_cast<int64_t>(avgMa);
        if (mins < 1LL) mins = 1LL;
        if (mins > kBatteryTimeMaxMin) mins = kBatteryTimeMaxMin;
        const int32_t m = static_cast<int32_t>(mins);
        return { m, m, kBatteryTimeUnknown, warn };
    }
};

}  // namespace tb321fu_power
