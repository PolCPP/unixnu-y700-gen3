// SPDX-License-Identifier: GPL-2.0-or-later
#include <metal_stdlib>
using namespace metal;
kernel void fma_only(device float *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    out[i] = fma(float(i), 0.5f, 1.0f);
}
