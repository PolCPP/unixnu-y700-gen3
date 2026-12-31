// SPDX-License-Identifier: MIT
// join.c - eight equal parts, wait for all of them, again: how long does such a round take? Prints rounds a second, middle, 99th and worst round in ms. 6 s for each size.
#include <pthread.h>
#include <pthread/qos.h>
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
static volatile uint64_t out[8 * 16];
static void work(size_t i, long n) { uint64_t x = i + 88172645463325252ull; for (long k = 0; k < n; k++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; } out[i % 8 * 16] = x; }
static int up(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return d < 0 ? -1 : d > 0; }
static double t[200000];
static void rounds(const char *name, int parts, long n) { int c = 0; double t0 = now(), last = t0; while (last - t0 < 6 && c < 200000) { dispatch_apply(parts, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^(size_t i) { work(i, n); }); double e = now(); t[c++] = e - last; last = e; }
  double all = last - t0; qsort(t, c, sizeof *t, up); printf("%-22s %.1f rounds/s  middle %.2f  99%% %.2f  worst %.2f ms\n", name, c / all, t[c / 2] * 1000, t[(int)(c * .99)] * 1000, t[c - 1] * 1000); }
int main(void) { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); rounds("8 equal parts, short", 8, 2000000); rounds("8 equal parts, long", 8, 20000000); rounds("64 small parts", 64, 1000000); }
