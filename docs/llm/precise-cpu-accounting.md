# Optional precise CPU accounting for performance diagnosis

The standard DEVELOPMENT build deliberately enables `config_skip_precise_user_kernel_time` in `tb321fu-strip-dev-sanitizers.patch` to reduce hot-path overhead. On the TB321FU this can make the system column of Activity Monitor or `top` read zero while kernel work is actually included in user time. This is the XNU accounting policy, not evidence that kernel work is absent.

Inspect `sysctl -n kern.precise_user_kernel_time` on the booted image. This sysctl only reports the compiled kernel option; it is read-only and cannot switch the accounting mode at runtime. A value of 0 means separate user/kernel counters are not supported by that build; report the combined non-idle CPU time and do not invent a split.

For an explicitly instrumented diagnostic build, append `optional/tb321fu-precise-cpu-accounting.patch` to the end of the device XNU `patches/xnu-12377/series` in a local build copy, then prepare and rebuild the kernel from a clean object directory. After a kernel-option change, run the kernel build twice as described in [build-and-test.md](build-and-test.md#build); use the kernel from the second checked build. This removes only the precise-time skip from MACH_DEV; the release profile and other sanitizer/debug reductions are unchanged. The patch is **not** in the normal series and does not change the default image.

For an A/B comparison, use two kernels from the same source and build settings that differ only in this option. Keep the same mode, power, temperature and workload, then record:
- `sysctl -n kern.precise_user_kernel_time` on both builds (expected 0 on the normal build and 1 on the optional build).
- Whether the system CPU ticks advance during the same controlled syscall workload on both builds, with the total user + system + idle counter remaining monotonic.
- Time per call for the same short system call on both builds, measured in repeated batches. Precise accounting adds work on entry to and return from the kernel; short system calls should expose that overhead first.

For other direct performance comparisons, keep the accounting build setting the same. Measure the diagnostic overhead separately; do not treat the extra bookkeeping as a device performance regression.

The separate counters and the overhead still require same-device verification; the optional patch is not a claim of verified performance improvement.
