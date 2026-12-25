// SPDX-License-Identifier: BSD-2-Clause-Patent
// Copyright (c) 2026 Leo Zhang.
// What VideoToolbox's host half must know of a VP9 stream: the 'vpcC' record and the first bits of each frame. Cut down from
// Sm8750VideoVP9.h of UniXNU-baldur (https://github.com/lenzhang/UniXNU-xiaomipad8pro). The frames themselves go to the firmware as
// they are, superframes whole, as Linux gives them (V4L2_PIX_FMT_VP9).
#pragma once
#include <stdint.h>

namespace iris { namespace vp9 {

// version(1) 1, flags(3), profile, level, bitDepth:4 chromaSubsampling:3 fullRange:1, primaries, transfer, matrix, initDataSize(2) 0.
// Profile 0 (8 bits) and 2 (10 bits), 4:2:0: what the VPU decodes and the NV12 and P010 pixel buffers hold.
inline bool config(const uint8_t *p, uint32_t n, bool &tenBit) {
    if (!p || n < 12 || p[0] != 1 || p[10] || p[11]) return false;
    const unsigned depth = p[6] >> 4, chroma = (p[6] >> 1) & 7;
    tenBit = p[4] == 2;
    return chroma <= 1 && ((p[4] == 0 && depth == 8) || (p[4] == 2 && depth == 10));
}

struct Frame { bool key = false, shown = false; };

inline bool header(const uint8_t *p, uint32_t n, Frame &out) {
    if (!n) return false;
    uint32_t at = 0;
    auto bit = [&]() -> unsigned { const unsigned v = at / 8 < n ? (p[at / 8] >> (7 - at % 8)) & 1u : 0u; ++at; return v; };
    if (bit() != 1 || bit() != 0) return false;            // frame_marker 2
    const unsigned low = bit(), profile = low | bit() << 1;
    if (profile == 3) bit();                               // reserved
    if (bit()) { out.shown = true; return true; }          // show_existing_frame: one byte in all
    const bool key = !bit(), shown = bit();
    bit();                                                 // error_resilient_mode
    if (key) {
        uint32_t sync = 0;
        for (unsigned i = 0; i < 24; ++i) sync = sync << 1 | bit();
        if (sync != 0x498342) return false;
    }
    if (at > n * 8) return false;
    out.key |= key;
    out.shown |= shown;
    return true;
}

// One sample: a frame, or a superframe (frames one after another, then an index whose first and last byte are alike).
// key: it can start a stream; shown: a picture comes out of it.
inline bool sample(const uint8_t *p, uint32_t n, Frame &out) {
    out = Frame{};
    if (!p || !n) return false;
    const uint8_t marker = p[n - 1];
    if ((marker & 0xe0) == 0xc0) {
        const uint32_t width = ((marker >> 3) & 3) + 1, count = (marker & 7) + 1, index = 2 + width * count;
        if (n > index && p[n - index] == marker) {
            const uint8_t *size = p + n - index + 1;
            uint32_t at = 0;
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t bytes = 0;
                for (uint32_t b = 0; b < width; ++b) bytes |= uint32_t(*size++) << 8 * b;
                if (!bytes) continue;                      // an empty frame says nothing
                if (bytes > n - index - at || !header(p + at, bytes, out)) return false;
                at += bytes;
            }
            return at != 0;
        }
    }
    return header(p, n, out);
}

} }
