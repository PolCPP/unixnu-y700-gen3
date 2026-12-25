// bench.c [FILE] - about 20 s: processor, cache and memory, kernel calls, process starts, and storage (FILE read without the cache).
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
static double chase(size_t bytes) {
    size_t n = bytes / 128; size_t *p = mmap(0, bytes, 3, MAP_ANON | MAP_PRIVATE, -1, 0), *order = malloc(n * sizeof *order);
    for (size_t i = 0; i < n; i++) order[i] = i;
    for (size_t i = n - 1; i; i--) { size_t j = arc4random_uniform((unsigned)i + 1), t = order[i]; order[i] = order[j]; order[j] = t; }
    for (size_t i = 0; i < n; i++) p[order[i] * 16] = order[(i + 1) % n] * 16;
    size_t at = 0, steps = 0; double t = now(), e;
    do { for (int i = 0; i < 100000; i++) at = p[at]; steps += 100000; e = now() - t; } while (e < 0.5);
    volatile size_t sink = at; (void)sink; munmap(p, bytes); free(order);
    return e / steps * 1e9;
}
static void *copy(void *arg) {
    size_t s = 64 << 20; char *a = malloc(s), *b = malloc(s); memset(a, 1, s); memset(b, 2, s);
    double t = now(), e; size_t done = 0;
    do { memcpy(b, a, s); __asm__ volatile("" : : "r"(b), "r"(a) : "memory"); done += s; e = now() - t; } while (e < 1); *(double *)arg = done / e / 1e9; free(a); free(b); return 0;
}
static double copies(int n) {
    pthread_t t[8]; double r[8], sum = 0;
    for (int i = 0; i < n; i++) pthread_create(&t[i], 0, copy, &r[i]);
    for (int i = 0; i < n; i++) { pthread_join(t[i], 0); sum += r[i]; }
    return sum;
}
int main(int c, char **v) {
    double t = now(), e; long n = 0; unsigned long x = 1; char build[64] = ""; size_t bs = sizeof build;
    sysctlbyname("kern.osbuildconfig", build, &bs, 0, 0); printf("kernel build %s, page %d\n", build, getpagesize());
    for (long i = 0; i < 1000000000; i++) __asm__ volatile("add %0, %0, #1" : "+r"(x)); e = now() - t; printf("cpu one core %.2f GHz\n", 1 / e);
    printf("latency ns: 256K %.1f, 2M %.1f, 8M %.1f, 128M %.1f\n", chase(256 << 10), chase(2 << 20), chase(8 << 20), chase(128 << 20));
    printf("copy GB/s: one %.1f, four %.1f\n", copies(1), copies(4));
    t = now(); n = 0; do { for (int i = 0; i < 1000; i++) getppid(); n += 1000; e = now() - t; } while (e < 0.5); printf("getppid %.0f ns\n", e / n * 1e9);
    int fds[2]; pipe(fds); char b = 0; t = now(); n = 0;
    do { for (int i = 0; i < 500; i++) { write(fds[1], &b, 1); read(fds[0], &b, 1); } n += 500; e = now() - t; } while (e < 0.5); printf("pipe write+read %.0f ns\n", e / n * 1e9);
    struct stat st; t = now(); n = 0; do { for (int i = 0; i < 500; i++) stat("/System/Library/CoreServices/Finder.app/Contents/Info.plist", &st); n += 500; e = now() - t; } while (e < 0.5); printf("stat %.0f ns\n", e / n * 1e9);
    size_t s = 256 << 20; char *p = mmap(0, s, 3, MAP_ANON | MAP_PRIVATE, -1, 0); t = now(); for (size_t i = 0; i < s; i += getpagesize()) p[i] = 1; e = now() - t; printf("new memory %.0f ns a page, %.2f GB/s\n", e / (s / getpagesize()) * 1e9, s / e / 1e9);
    t = now(); munmap(p, s); printf("give back 256 MB %.1f ms\n", (now() - t) * 1e3);
    t = now(); for (int i = 0; i < 100; i++) { pid_t pid; int w; char *a[] = {"/usr/bin/true", 0}; if (!posix_spawn(&pid, a[0], 0, 0, a, environ)) waitpid(pid, &w, 0); } printf("start a program %.2f ms\n", (now() - t) * 10);
    if (c > 1) {
        int f = open(v[1], O_RDONLY); fcntl(f, F_NOCACHE, 1); fstat(f, &st); size_t big = 1 << 20; char *buf = valloc(big); off_t at = 0; size_t got = 0; ssize_t r; double cpu0 = clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID) / 1e9;
        t = now(); while ((e = now() - t) < 2 && (r = pread(f, buf, big, at)) > 0) at += r, got += r;
        printf("storage in order %.0f MB/s (%.0f MB, processor %.0f%%)\n", got / e / 1e6, got / 1e6, (clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID) / 1e9 - cpu0) / e * 100);
        t = now(); n = 0; while ((e = now() - t) < 1.5) { pread(f, buf, 16384, (off_t)arc4random_uniform((unsigned)(st.st_size >> 14)) << 14); n++; }
        printf("storage at random %.0f us for 16 KB\n", e / n * 1e6);
    }
    return 0;
}
