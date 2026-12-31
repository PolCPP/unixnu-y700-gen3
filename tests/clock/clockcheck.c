// SPDX-License-Identifier: BSD-2-Clause-Patent
// clockcheck [seconds]: is the clock programs read the clock the kernel keeps, how fast is it read, and does it keep time?
// On the tablet and on any Mac. cc -O2 -arch arm64 -o clockcheck clockcheck.c
#include <mach/mach_time.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
extern kern_return_t mach_get_times(uint64_t *absolute, uint64_t *continuous, struct timespec *wall);       // read by the kernel itself
static uint64_t counter(void) { uint64_t v; __asm__ volatile("isb\n\tmrs %0, cntvct_el0" : "=r"(v)); return v; }
static uint64_t traps(void) { uint64_t v = 0; size_t n = sizeof v; return sysctlbyname("machdep.timebase_traps", &v, &n, NULL, 0) ? UINT64_MAX : v; }
static double wall(void) { struct timeval t; gettimeofday(&t, NULL); return (double)t.tv_sec + t.tv_usec / 1e6; }
int main(int argc, char **argv) {
    const double seconds = argc > 1 ? atof(argv[1]) : 3;
    uint64_t hz; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    mach_timebase_info_data_t b; mach_timebase_info(&b);
    int bad = 0;
    printf("counter %.1f MHz, shown to programs as %.1f MHz (%u/%u)\n", hz / 1e6, 1000.0 * b.denom / b.numer, b.numer, b.denom);
    int outside = 0, back = 0; uint64_t last = 0, worst = 0;
    for (int i = 0; i < 200000; i++) {
        uint64_t k, c; struct timespec w; const uint64_t a = mach_absolute_time(); mach_get_times(&k, &c, &w); const uint64_t z = mach_absolute_time();
        if (k < a || k > z) { outside++; const uint64_t d = k < a ? a - k : k - z; if (d > worst) worst = d; }
        back += a < last; last = z;
    }
    printf("program and kernel: %d of 200000 readings outside each other (worst %llu ticks), %d went back\n", outside, (unsigned long long)worst, back); bad |= outside || back;
    const uint64_t t1 = traps(), r0 = mach_absolute_time(); volatile uint64_t sink = 0; for (int i = 0; i < 10000000; i++) sink += mach_absolute_time();
    const uint64_t r1 = mach_absolute_time(), t2 = traps();
    printf("one reading %.1f ns", (double)(r1 - r0) * b.numer / b.denom / 1e7);
    if (t1 == UINT64_MAX) printf(", traps not counted here\n"); else { printf(", %llu traps for ten million readings, %llu since the start of the system\n", (unsigned long long)(t2 - t1), (unsigned long long)t2); bad |= t2 - t1 > 100000; }
    int died = 0; for (int i = 0; i < 300; i++) { pid_t p; int s = 1; char *args[] = {"/usr/bin/true", NULL}; if (posix_spawn(&p, args[0], NULL, NULL, args, environ) || waitpid(p, &s, 0) < 0 || s) died++; }
    printf("300 programs started, %d failed (dyld's page is checked at each start)\n", died); bad |= died;
    const double w0 = wall(); const uint64_t c0 = counter(), m0 = mach_absolute_time(), d0 = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW); usleep((useconds_t)(seconds * 1e6));
    const double w1 = wall(); const uint64_t c1 = counter(), m1 = mach_absolute_time(), d1 = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    const double cs = (double)(c1 - c0) / hz, ms = (double)(m1 - m0) * b.numer / b.denom / 1e9, ds = (double)(d1 - d0) / 1e9;
    printf("%.3f s by the counter, %.6f by mach_absolute_time, %.6f continuous, %.6f by the wall clock (%+.1f ppm)\n", cs, ms, ds, w1 - w0, ((w1 - w0) / cs - 1) * 1e6);
    bad |= ms / cs < 0.9999 || ms / cs > 1.0001;
    const uint64_t s0 = mach_absolute_time(); mach_wait_until(s0 + (uint64_t)(0.2e9 * b.denom / b.numer)); const double late = (double)(mach_absolute_time() - s0) * b.numer / b.denom / 1e6 - 200;
    printf("a wait of 200 ms came %.3f ms late\n%s\n", late, bad || late < 0 || late > 20 ? "FAILED" : "ok"); return bad;
}
