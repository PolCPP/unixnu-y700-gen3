// SPDX-License-Identifier: BSD-2-Clause-Patent
// What VideoToolbox's host half must know of an AV1 stream: the 'av1C' record and the first bits of each temporal unit (AV1
// Bitstream & Decoding Process Specification, 5.3 to 5.9; AV1 Codec ISO Media File Format Binding, 2.3). Each unit goes to the
// firmware as it is (V4L2_PIX_FMT_AV1), the record's sequence header before the first one that has none of its own.
#pragma once
#include <stdint.h>

namespace iris { namespace av1 {

// marker:1 version:7 (0x81), seq_profile:3 level:5, tier:1 high_bitdepth:1 twelve_bit:1 monochrome:1 subsampling x:1 y:1
// position:2, 3 reserved .. delay:5, then the sequence header's OBU. Main profile, 4:2:0, 8 or 10 bits: what the VPU decodes.
constexpr uint32_t RecordBytes = 4;
inline bool config(const uint8_t *p, uint32_t n, bool &tenBit) {
    if (!p || n < RecordBytes || p[0] != 0x81) return false;
    tenBit = (p[2] >> 6) & 1;
    return !(p[1] >> 5) && !(p[2] & 0x30) && (p[2] & 0x0c) == 0x0c;
}

// key: it can start a stream. sequence: it brings its own sequence header. delimiter: the bytes of the temporal delimiter it
// starts with. A temporal unit always has exactly one shown frame (7.5), whatever hidden frames come with it.
struct Unit { bool key = false, sequence = false; uint32_t delimiter = 0; };

inline bool unit(const uint8_t *p, uint32_t n, Unit &out) {
    out = Unit{};
    if (!p || !n) return false;
    bool reduced = false, frame = false;
    for (uint32_t at = 0; at < n;) {
        const uint32_t begun = at;
        const uint8_t head = p[at++];
        if (head & 0x80) return false;                     // obu_forbidden_bit
        const unsigned type = (head >> 3) & 15;
        if (head & 4) { if (at >= n) return false; ++at; } // extension
        uint64_t size = n - at;                            // without a size of its own, the last one
        if (head & 2) {
            size = 0;
            unsigned i = 0;
            for (;; ++i) {
                if (i == 8 || at >= n) return false;
                const uint8_t b = p[at++];
                size |= uint64_t(b & 0x7f) << (7 * i);
                if (!(b & 0x80)) break;
            }
            if (size > n - at) return false;
        }
        if (type == 2 && !begun) out.delimiter = at + uint32_t(size);
        if (type == 1) {                                   // sequence header: seq_profile 3, still_picture 1, reduced header 1
            if (!size) return false;
            out.sequence = true;
            reduced = (p[at] >> 3) & 1;
        }
        if ((type == 3 || type == 6) && !frame) {          // the unit's first frame (header): show_existing_frame 1, frame_type 2
            if (!size) return false;
            frame = true;
            out.key = reduced || (!(p[at] & 0x80) && !((p[at] >> 5) & 3));
        }
        at += uint32_t(size);
    }
    return frame;
}

} }
