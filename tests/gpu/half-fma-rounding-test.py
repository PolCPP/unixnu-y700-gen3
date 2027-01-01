#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Host model for the half FMA lowering, using the actual prepared source's default.

This models each FP32 operation with round-to-nearest-even. The oracle uses
integer arithmetic in units of 2**-48, not an intermediate float. It does
not compile NIR, execute the GPU or test flushed subnormals/NaNs.
"""
import argparse
import bisect
import math
import random
import re
import struct
from pathlib import Path


def half(bits):
    return struct.unpack("<e", struct.pack("<H", bits))[0]


def half_bits(value):
    try:
        return struct.unpack("<H", struct.pack("<e", value))[0]
    except OverflowError:
        return 0x7c00 | (0x8000 if value < 0 else 0)


def single(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def single_bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def from_single_bits(bits):
    return struct.unpack("<f", struct.pack("<I", bits))[0]


# Exact binary16 values scaled to integer units. Use the next unbounded
# binade value as the overflow rounding boundary (encoding 0x7c00).
positive_units = [int(half(i) * 2**48) for i in range(0x7c00)] + [65536 * 2**48]


def exact_fma(x, y, z):
    a, b, c = (int(v * 2**24) for v in (x, y, z))
    n = a * b + c * 2**24
    sign = 0x8000 if n < 0 else 0
    n = abs(n)
    if n >= positive_units[-1]:
        return sign | 0x7c00
    i = bisect.bisect_left(positive_units, n)
    if i and positive_units[i] != n:
        lo = n - positive_units[i - 1]
        hi = positive_units[i] - n
        if lo < hi or (lo == hi and i & 1):
            i -= 1
    return sign | i


def widened(x, y, z):
    # Two half operands' product is exactly representable in float.
    return half_bits(single(single(x * y) + z))


def compensated(x, y, z):
    # The half branch of fused_multiply_add in air_to_nir.cpp:
    # recover the exact sum's rounding error with TwoSum, then round to odd.
    p = single(x * y)
    s = single(p + z)
    t = single(s - p)
    error = single(single(p - single(s - t)) + single(z - t))
    bits = single_bits(s)
    if not (bits & 1 or math.isnan(error) or error == 0.0):
        step = -1 if ((single_bits(error) ^ bits) & 0x80000000) else 1
        bits += step
    return half_bits(from_single_bits(bits))


def normal(bits):
    return bool(bits & 0x7c00)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native_metal", type=Path, help="prepared NativeMetal source tree")
    source = (parser.parse_args().native_metal /
              "cpp/air-to-nir/src/air_to_nir.cpp").read_text()
    # Read the production default in the explicit FMA branch, not a
    # test-side setting. The source's separate contractable MAD branch
    # must remain direct and must not select the half correction.
    fast_start = source.index('if ((starts_with(name, "air.fast_fma.")')
    explicit_start = source.index('if ((starts_with(name, "air.fma.")', fast_start)
    explicit_end = source.index('if (starts_with(op, "air.saturate.")', explicit_start)
    fast = source[fast_start:explicit_start]
    explicit = source[explicit_start:explicit_end]
    assert "nir_fmad(&b_, a0(), a1(), a2())" in fast
    assert "NM_AIR_HALF_FMA" not in fast and "fused_multiply_add" not in fast
    assert 'a0()->bit_size == 16u && s_half == \'0\'' in explicit
    assert "wants_exact_math()" in explicit
    match = re.search(r'static const char s_half = .*?getenv\("NM_AIR_HALF_FMA"\).*?'
                      r"e\[0\] : '([012])';", explicit)
    assert match, "cannot find production half FMA default"
    default = match.group(1)
    assert default in ("0", "2"), "unexpected production default"
    impl = compensated if default == "0" else widened

    vectors = [(23454, 0xa65e, 0x5b6d, 0x5b6e),
               (24385, 0x929e, 0x5f3f, 0x5f40)]
    for xb, yb, good, bad in vectors:
        x, y = half(xb), half(yb)
        assert exact_fma(x, y, x) == good
        assert widened(x, y, x) == bad
        assert compensated(x, y, x) == good

    # Match halftest.m's half FMA input and normal/NaN exclusions.
    compared = wrong = widened_wrong = 0
    for xb in range(65536):
        yb = (xb * 40503 >> 3) & 0xbfff
        x, y = half(xb), half(yb)
        if not (math.isfinite(x) and math.isfinite(y)):
            # Infinity cases are outside the finite arithmetic model.
            continue
        expected = exact_fma(x, y, x)
        if not (normal(xb) and normal(yb) and normal(expected)):
            continue
        compared += 1
        wrong += impl(x, y, x) != expected
        widened_wrong += widened(x, y, x) != expected

    # Independently vary all three operands, rather than c=x in halftest.
    rng = random.Random(0)
    random_compared = random_wrong = 0
    for _ in range(200000):
        x, y, z = (half(rng.randrange(65536)) for _ in range(3))
        if not all(map(math.isfinite, (x, y, z))):
            continue
        expected = exact_fma(x, y, z)
        if not normal(expected):
            continue
        random_compared += 1
        random_wrong += impl(x, y, z) != expected

    print(f"mode {default}: {compared} finite halftest inputs, {wrong} wrong "
          f"(widened: {widened_wrong}); {random_compared} independent inputs, "
          f"{random_wrong} wrong")
    assert widened_wrong == 2, "the regression vectors must expose double rounding"
    assert wrong == random_wrong == 0, "half FMA must round once"


if __name__ == "__main__":
    main()
