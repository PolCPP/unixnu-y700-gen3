// SPDX-License-Identifier: BSD-2-Clause-Patent
// The one key of Apple's SMC chip that this tablet answers: 'CHLS', where macOS writes the charge limit of System Settings > Battery. Two bytes: the
// percentage (0 none), and flags that are kept and given back but not acted on. Every other key: "no such key"; the list of keys is empty. No value
// is made up here.
//
// The facts and the rules of who may open and write are from the OPPO Pad Mini project (GuangYiDing/OPPO-Pad-Mini-macOS-Release,
// Opd2515SmcProto.h and pull request 322, BSD-2-Clause-Patent), which names its own sources: yzddmr6/onepluspad-2pro-macos and Linux' macsmc-power.
// One call, the same layout both ways, 80 or 168 bytes:
//   0x00 u32 key   0x1c u32 size of the data   0x20 u32 type   0x24 u8 attributes   0x28 u8 result   0x2a u8 command   0x30 data
#ifndef TB321FU_SMC_KEYS_H
#define TB321FU_SMC_KEYS_H
#include <stddef.h>
#include <stdint.h>
#include "Tb321fuChargeLimit.h"

namespace tb321fu_smc {
constexpr uint32_t code(const char (&t)[5]) {
    return uint32_t(uint8_t(t[0])) << 24 | uint32_t(uint8_t(t[1])) << 16 | uint32_t(uint8_t(t[2])) << 8 | uint32_t(uint8_t(t[3]));
}
constexpr uint32_t kChargeLimit = code("CHLS"), kTypeWord = code("ui16");      // the type is a guess, nobody is known to look
enum : size_t { kAtKey = 0x00, kAtSize = 0x1c, kAtType = 0x20, kAtAttributes = 0x24, kAtResult = 0x28, kAtCommand = 0x2a, kAtData = 0x30,
                kLeast = kAtData + 2, kMost = 0x200 };
enum : uint8_t { kRead = 5, kWrite = 6, kKeyAt = 8, kDescribe = 9 };
enum : uint8_t { kOk = 0, kBadCommand = 0x82, kNoKey = 0x84, kNotWritable = 0x86, kWrongSize = 0x87, kBadValue = 0x89, kNoIndex = 0xb8 };
enum Done { kNotACall, kAnswered, kWritten };

inline uint32_t word(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
inline void put(uint8_t *p, uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(v >> 8 * i); }

// Kind 1 is IOKit's own, for anybody; kind 0 is libSMC's, only for who may set the limit or read keys. Refused, thermalmonitord asks again every
// second for ever; let in, it learns once that there is nothing. Others (CoreBrightness) do without an SMC, as before.
constexpr bool mayOpen(uint32_t kind, bool setsLimit, bool readsKeys) { return kind == 1 || (kind == 0 && (setsLimit || readsKeys)); }

// limit: percent | flags << 8, as macOS wrote it last. kWritten: it is a new one. A write that is refused changes nothing, and the caller learns of it.
inline Done call(const uint8_t *in, size_t inBytes, uint8_t *out, size_t outBytes, uint32_t &limit, bool mayWrite) {
    if (!in || !out || inBytes < kLeast || inBytes > kMost || outBytes < kLeast || outBytes > kMost) return kNotACall;
    const uint32_t key = word(in + kAtKey), size = word(in + kAtSize);
    const uint8_t command = in[kAtCommand], percent = in[kAtData], flags = in[kAtData + 1];      // out may be in
    for (size_t i = 0; i < outBytes; ++i) out[i] = i < kAtData && i < inBytes ? in[i] : 0;
    put(out + kAtSize, 0);
    put(out + kAtType, 0);
    out[kAtAttributes] = 0;
    out[kAtResult + 1] = 0;
    uint8_t &result = out[kAtResult];
    if (command == kKeyAt) { result = kNoIndex; return kAnswered; }
    if (key != kChargeLimit) { result = kNoKey; return kAnswered; }
    if (command == kWrite) {
        result = !mayWrite ? kNotWritable : size != 2 ? kWrongSize : !tb321fu_charge::validMacos(percent) ? kBadValue : kOk;
        if (result != kOk) return kAnswered;
        limit = percent | uint32_t(flags) << 8;
        return kWritten;
    }
    if (command != kRead && command != kDescribe) { result = kBadCommand; return kAnswered; }
    result = kOk;
    put(out + kAtSize, 2);
    put(out + kAtType, kTypeWord);
    out[kAtAttributes] = 0xc0;                                                                   // may be read and written
    if (command == kRead) { out[kAtData] = uint8_t(limit); out[kAtData + 1] = uint8_t(limit >> 8); }
    return kAnswered;
}
}  // namespace tb321fu_smc
#endif
