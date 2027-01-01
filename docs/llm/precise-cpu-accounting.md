# Optional precise CPU accounting for performance diagnosis

The standard DEVELOPMENT build deliberately enables `config_skip_precise_user_kernel_time` in `tb321fu-strip-dev-sanitizers.patch` to reduce hot-path overhead. On the TB321FU this can make the system column of Activity Monitor or `top` read zero while kernel work is actually included in user time. This is the XNU accounting policy, not evidence that kernel work is absent.

Inspect `sysctl -n kern.precise_user_kernel_time` on the booted image. This sysctl only reports the compiled kernel option; it is read-only and cannot switch the accounting mode at runtime. A value of 0 means separate user/kernel counters are not supported by that build; report the combined non-idle CPU time and do not invent a split.

For an explicitly instrumented diagnostic build, append `optional/tb321fu-precise-cpu-accounting.patch` to the end of the device XNU `patches/xnu-12377/series` in a local build copy, then prepare and rebuild the kernel from a clean object directory. After a kernel-option change, run the kernel build twice as described in [build-and-test.md](build-and-test.md#build); use the kernel from the second checked build. This removes only the precise-time skip from MACH_DEV; the release profile and other sanitizer/debug reductions are unchanged. The patch is **not** in the normal series and does not change the default image.

For an A/B comparison, use two kernels from the same source and build settings that differ only in this option. Keep the same mode, power, temperature and workload, then record:
- `sysctl -n kern.precise_user_kernel_time` on both builds (expected 0 on the normal build and 1 on the optional build).
- Whether the system CPU ticks advance during the same controlled syscall workload on both builds, with the total user + system + idle counter remaining monotonic.
- Time per call for the same short system call on both builds, measured in repeated batches. Precise accounting adds work on entry to and return from the kernel; short system calls should expose that overhead first.

For other direct performance comparisons, keep the accounting build setting the same. Measure the diagnostic overhead separately; do not treat the extra bookkeeping as a device performance regression.

## Same-tablet diagnostic comparison (2027-01-02 local)

The two DEVELOPMENT kernels came from PolCPP 2dac378. A is the normal kernel (SHA-256 ffbbb956...), B has the optional setting (87b0cc2d...); both required builds of B produced identical bytes. The actual prepared XNU trees differ only in the MACH_DEV line of config/MASTER.arm64.bcm2837. Compile records contained 1088 instances of CONFIG_SKIP_PRECISE_USER_KERNEL_TIME in A and none in B. The images passed the normal kernel and payload checks; the only changed payload FAT entry was the kernel. No default patch series changes are proposed.

Use the [read-only syscall probe](../../tests/precise-ab-probe.c), compiled once with Apple CLT clang and the official macOS 27.3 SDK. Set SDKROOT to the installed official SDK directory:

~~~sh
/Library/Developer/CommandLineTools/usr/bin/clang -O2 -Wno-deprecated-declarations -isysroot "$SDKROOT" tests/precise-ab-probe.c -o /tmp/precise-ab-probe
codesign --force --sign - /tmp/precise-ab-probe
codesign --verify --strict /tmp/precise-ab-probe
~~~

Run the same signed executable on A and B with no recompilation between boots, using the normal safe boot procedure: on each boot run `sysctl -n kern.precise_user_kernel_time` and `/tmp/precise-ab-probe`. It reads kern.precise_user_kernel_time, checks the real syscall(SYS_getpid) return value, warms up with 5,000 calls, then times 15 batches of 100,000 calls with 80 ms pauses. mach_absolute_time provides the same monotonic time source (timebase 125/3 on both). HOST_CPU_LOAD_INFO gives system-wide CPU ticks and getrusage(RUSAGE_SELF) gives only the probe process's times. The overall active time is the sum of the call loops, whereas the overall CPU counters include pauses, snapshots, and report output. Each test returned 0, with all 1.5 million measured calls correct and all CPU counters monotonic. The measured binary SHA-256 prefix was c5e6247b on both boots. The source is the one used in the test, with only the SPDX comment added afterward (tested source SHA-256 d84ca7aff633852e39007abbd2f76ca2c040d13884ca17525dd4a711544a01ad). Share only the aggregate values rather than raw probe output containing boot timestamps.

| Measurement | A: default | B: precise diagnostic |
|---|---:|---:|
| kern.precise_user_kernel_time | 0 | 1 |
| Median active ns per call (15 batches) | 219.939 | 377.503 |
| Sum of active time (1,500,000 calls) | 333.281 ms | 563.231 ms |
| Aggregate active ns per call | 222.187 | 375.487 |
| Overall host system-tick delta | 0 | 39 |
| Overall process system time delta | 0 us | 226,016 us |
| Battery temperature at start | 27.65 C | 30.25 C |

The optional build reports separate system activity as intended: the measured host and process system columns advance. For this short-syscall loop, the observed median time/call rose 71.6%, and the aggregate active time/call rose 69.0%. Both tests used a locked screen, the same brightness mode (2), Core Calls enabled and AC present. However the battery temperatures, charging current and boot ages differed, and CPU frequency was not fixed or verified equal. These are a real same-device short-system-call comparison and functional accounting check, not a controlled estimate of whole-system overhead or energy. Do not extrapolate this cost to user workloads. The default build should keep its existing accounting policy; the precise setting remains optional solely for diagnostics.
