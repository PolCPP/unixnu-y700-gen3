# Optional precise CPU accounting for performance diagnosis

The standard DEVELOPMENT build deliberately enables `config_skip_precise_user_kernel_time` in `tb321fu-strip-dev-sanitizers.patch` to reduce hot-path overhead. On the TB321FU this can make the system column of Activity Monitor or `top` read zero while kernel work is actually included in user time. This is the XNU accounting policy, not evidence that kernel work is absent.

Inspect `sysctl -n kern.precise_user_kernel_time` on the booted image. A value of 0 means separate user/kernel counters are not supported by that build; report the combined non-idle CPU time and do not invent a split.

For an explicitly instrumented diagnostic build, append `optional/tb321fu-precise-cpu-accounting.patch` to the end of the device XNU `patches/xnu-12377/series` in a local build copy, then prepare and rebuild the kernel from a clean object directory using the usual build instructions. This removes only the precise-time skip from MACH_DEV; the release profile and other sanitizer/debug reductions are unchanged. The patch is **not** in the normal series and does not change the default image.

Verify all of the following before using the diagnostic results:
- `sysctl -n kern.precise_user_kernel_time` reports 1.
- With a short controlled syscall workload, the system CPU ticks actually advance and the total user + system + idle counter remains monotonic.
- Use the same mode, power, temperature, workload and accounting build setting for direct benchmark comparisons. Measure the diagnostic overhead separately; do not treat the extra bookkeeping as a device performance regression.

The separate counters and the overhead still require same-device verification; the optional patch is not a claim of verified performance improvement.
