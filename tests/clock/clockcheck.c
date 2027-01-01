// SPDX-License-Identifier: BSD-2-Clause-Patent
// clockcheck [seconds]: is the clock programs read the clock the kernel keeps, how fast is it read, and does it keep time?
// On the tablet and on any Mac. cc -O2 -arch arm64 -o clockcheck clockcheck.c
// Test of its own last step: -DFAULT_MS=300 makes a clock that runs off, which must be FAILED at every priority (taskpolicy -b, taskpolicy -c utility).
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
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
#ifndef FAULT_MS
#define FAULT_MS 0
#endif
// How many ms too late a wait of 200 ms ends, by the counter: an ordinary one, or one with a timer that macOS must not delay. Both up to a time of the
// clock programs see.
static double late_ms(int strict, double ticks_per_ms, uint64_t hz) {
    static int queue = -1; if (queue < 0) queue = kqueue();
    const uint64_t a = counter(), end = mach_absolute_time() + (uint64_t)((200 + FAULT_MS) * ticks_per_ms);
    if (strict) {
        struct kevent64_s e, out; EV_SET64(&e, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_ABSOLUTE | NOTE_MACHTIME | NOTE_CRITICAL, end, 0, 0, 0);
        if (kevent64(queue, &e, 1, &out, 1, 0, NULL) != 1 || out.flags & EV_ERROR) { printf("no timer: %s\n", strerror(errno)); return 1e9; }
    } else mach_wait_until(end);
    return (double)(counter() - a) / hz * 1e3 - 200;
}
static int priority(void) {
    thread_extended_info_data_t x; mach_msg_type_number_t n = THREAD_EXTENDED_INFO_COUNT;
    return thread_info(pthread_mach_thread_np(pthread_self()), THREAD_EXTENDED_INFO, (thread_info_t)&x, &n) ? -1 : x.pth_priority;
}
static void never(int s) { (void)s; static const char t[] = "a wait of 200 ms has not ended after 30 s: the clock programs see is not the kernel's\nFAILED\n"; write(1, t, sizeof t - 1); _exit(1); }
static int right(double late) { return late > -0.05 && late <= 20; }
// macOS lets the timers of programs with a low priority come late, up to 150 or 200 ms on a Mac. That is no fault of the clock: a strict timer comes in time.
static int waits(double ticks_per_ms, uint64_t hz) {
    fflush(stdout); signal(SIGALRM, never); alarm(30);
    const double late = late_ms(0, ticks_per_ms, hz); double strict = late_ms(1, ticks_per_ms, hz);
    for (int i = 0; i < 4 && strict > 20; i++) { const double t = late_ms(1, ticks_per_ms, hz); if (t < strict) strict = t; }   // a busy moment
    alarm(0);
    const int p = priority();
    printf("a wait of 200 ms came %.3f ms late, one with a strict timer %.3f ms; priority %d (31 is usual)\n", late, strict, p);
    if (!right(strict)) { printf("waits up to a time end at the wrong one: the clock programs see is not the kernel's\n"); return 1; }
    if (right(late)) return 0;
    if (p >= 0 && p < 31 && late > 20 && late < 1000) { printf("the strict one is right: it is the low priority that is late, not the clock\n"); return 0; }
    printf("only the ordinary wait is wrong, and the priority does not explain it: a busy system, or mach_wait_until. Run it again\n"); return 1;
}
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
    bad |= waits(1e6 * b.denom / b.numer, hz);
    printf("%s\n", bad ? "FAILED" : "ok"); return bad;
}
