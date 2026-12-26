// mem.c - memory as the cores see it: waiting time of dependent reads by size (any argument: only this), then copy and read speed with 1 and 4 threads. About 7 s.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <pthread/qos.h>
#include <time.h>
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
static size_t *chain; static char *big; enum { B = 256 << 20 };
static volatile size_t sink;
struct job { int copy; char *a, *b; size_t n; double end; double bytes; };
static void *run(void *p) { struct job *j = p; pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); uint64_t s = 0;
    while (now() < j->end) { if (j->copy) memcpy(j->a, j->b, j->n); else for (size_t i = 0; i < j->n / 8; i += 8) { uint64_t *q = (uint64_t *)j->a + i; s += q[0] + q[2] + q[4] + q[6]; } j->bytes += j->copy ? 2.0 * j->n : j->n; }
    sink = s; return 0; }
static double speed(int copy, int threads) { pthread_t t[8]; struct job j[8]; double b = now(); size_t part = B / 8;
    for (int i = 0; i < threads; ++i) { j[i] = (struct job){copy, big + 2 * i * (part / 2), big + (2 * i + 1) * (part / 2), part / 2, b + 0.5, 0}; pthread_create(t + i, 0, run, j + i); }
    double sum = 0; for (int i = 0; i < threads; ++i) { pthread_join(t[i], 0); sum += j[i].bytes; } return sum / (now() - b) / 1e9; }
int main(int c, char **v_) { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    big = mmap(0, B, 3, MAP_ANON | MAP_PRIVATE, -1, 0); memset(big, 1, B); chain = (size_t *)big;
    // Every address follows from the word just read, and none repeats in an order the core could learn.
    memset(big, 0, B); printf("wait ns:"); static const int mb[] = {1, 4, 8, 12, 16, 20, 24, 32, 64, 128};
    for (int m = 0; m < 10; ++m) { uint64_t lines = ((uint64_t)mb[m] << 20) / 64, at = 1; double best = 1e9; for (uint64_t i = 0; i < lines; ++i) sink = chain[i * 8];
        for (int r = 0; r < 5; ++r) { size_t steps = 0; double b = now(); while (now() - b < 0.05) { for (int k = 0; k < 5000; ++k) { at = at * 6364136223846793005ull + 1442695040888963407ull; at += chain[(((at >> 32) * lines) >> 32) * 8]; } steps += 5000; }
            double v = (now() - b) / steps * 1e9; if (v < best) best = v; }
        sink = at; printf(" %dM %.0f", mb[m], best); }
    memset(big, 1, B); double v[4] = {0}; if (c > 1) { puts(""); return 0; } for (int r = 0; r < 2; ++r) for (int k = 0; k < 4; ++k) { double s = speed(k & 1, k & 2 ? 4 : 1); if (s > v[k]) v[k] = s; }
    printf("\nGB/s: read 1 thread %.1f, copy 1 %.1f, read 4 %.1f, copy 4 %.1f\n", v[0], v[1], v[2], v[3]); }
