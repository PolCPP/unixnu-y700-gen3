// crowd.c - more threads than the storage has places: 32 threads read and write 4 to 32 KB pieces at random for N seconds and check what they read. Usage: crowd FILE [SECONDS]  (512 MiB file, deleted)
// A lost wake shows as "longest" near the whole time, or as a program that never ends. Each block starts with its number and a count; only its owner writes it.
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
enum { kThreads = 32, kBlock = 4096 };
static const char *path; static uint64_t blocks = (512ull << 20) / kBlock; static double seconds = 20;
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
struct T { int id; uint64_t reads, writes, wrong, failed; double longest; };
static void fill(uint64_t *b, uint64_t n, uint64_t gen) { for (int i = 0; i < kBlock / 8; i += 2) b[i] = n, b[i + 1] = gen; }
static void *run(void *v) {
    struct T *t = v; int fd = open(path, O_RDWR); fcntl(fd, F_NOCACHE, 1); char *b = valloc(8 * kBlock);
    uint64_t *gen = calloc(blocks / kThreads + 1, 8); unsigned s = t->id * 7919 + 1; double end = now() + seconds;
    while (now() < end) {
        uint64_t r = ((uint64_t)rand_r(&s) << 16) ^ rand_r(&s); double a = now();
        if (r & 1) {                                             // a block of its own, straight back
            uint64_t k = (r >> 1) % (blocks / kThreads), n = k * kThreads + t->id; fill((uint64_t *)b, n, ++gen[k]);
            if (pwrite(fd, b, kBlock, n * kBlock) != kBlock) t->failed++;
            memset(b, 0, kBlock); if (pread(fd, b, kBlock, n * kBlock) != kBlock) t->failed++;
            uint64_t *w = (uint64_t *)b; for (int i = 0; i < kBlock / 8; i += 2) if (w[i] != n || w[i + 1] != gen[k]) { t->wrong++; break; }
            t->writes++;
        } else {                                                 // up to eight blocks of anybody
            uint64_t c = 1 + ((r >> 1) & 7), n = (r >> 4) % (blocks - 8);
            if (pread(fd, b, c * kBlock, n * kBlock) != (ssize_t)(c * kBlock)) t->failed++;
            for (uint64_t k = 0; k < c; k++) if (*(uint64_t *)(b + k * kBlock) != n + k) t->wrong++;
            t->reads++;
        }
        double d = now() - a; if (d > t->longest) t->longest = d;
    }
    close(fd); return 0;
}
int main(int c, char **v) {
    if (c < 2) return 2;
    path = v[1]; if (c > 2) seconds = atof(v[2]);
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600); char *b = valloc(1 << 20); if (fd < 0) return 2;
    for (uint64_t n = 0; n < blocks; n += 256) { for (int k = 0; k < 256; k++) fill((uint64_t *)(b + k * kBlock), n + k, 0); if (pwrite(fd, b, 1 << 20, n * kBlock) != 1 << 20) return 2; }
    fcntl(fd, F_FULLFSYNC); close(fd);
    pthread_t p[kThreads]; struct T t[kThreads] = {0}; uint64_t r = 0, w = 0, x = 0, f = 0; double l = 0;
    for (int i = 0; i < kThreads; i++) t[i].id = i, pthread_create(p + i, 0, run, t + i);
    for (int i = 0; i < kThreads; i++) { pthread_join(p[i], 0); r += t[i].reads; w += t[i].writes; x += t[i].wrong; f += t[i].failed; if (t[i].longest > l) l = t[i].longest; }
    unlink(path); printf("%.0f reads/s, %.0f writes with reading back/s, longest %.0f ms, wrong %llu, failed %llu\n", r / seconds, w / seconds, l * 1e3, x, f);
    return x || f;
}
