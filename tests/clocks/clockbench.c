// SPDX-License-Identifier: BSD-2-Clause-Patent
// Measures on the tablet what the clock drivers change.  cc -O2 clockbench.c -framework IOKit -framework CoreFoundation -o clockbench
//   clockbench mem           bandwidth on one and on all cores, and the delay of one access near by and far away (25 s)
//   clockbench mhz           what the cores really run at, from a chain of additions that takes one tick each (3 s)
//   clockbench smooth [s]    60 pieces of work a second, as a compositor has them: how long does each take?
//   clockbench power [s]     battery current and power, temperature, and what the drivers ask for (default 60 s; leave the tablet alone)
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

static double now(void)
{
    static mach_timebase_info_data_t b;
    if (!b.denom) mach_timebase_info(&b);
    return (double)mach_absolute_time() * b.numer / b.denom / 1e9;
}
static void asked(void)
{
    char text[640];
    size_t n = sizeof text;
    if (!sysctlbyname("debug.tb321fu_clocks", text, &n, NULL, 0)) printf("  drivers: %s\n", text);
}

// ---- memory ----
enum { READ, WRITE, COPY, PLAIN };
struct job { int kind; size_t bytes; char *a, *b; double seconds, rate; uint64_t sum; };
static volatile int go;
static void *worker(void *p)
{
    struct job *j = p;
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    while (!go) usleep(100);
    double from = now(), end = from + j->seconds, moved = 0;
    do {
        if (j->kind == READ) {
            const uint64_t *q = (const uint64_t *)j->a, *e = q + j->bytes / 8;
            uint64_t s0 = 0, s1 = 0, s2 = 0, s3 = 0;
            for (; q < e; q += 8) s0 += q[0] ^ q[1], s1 += q[2] ^ q[3], s2 += q[4] ^ q[5], s3 += q[6] ^ q[7];
            j->sum += s0 ^ s1 ^ s2 ^ s3;
        } else if (j->kind == WRITE) {
            memset(j->a, (int)j->sum++, j->bytes);
        } else if (j->kind == PLAIN) {                         // the loop of bench/speed/android/n.c: macOS' memcpy may go another way
            char *to = j->b;
            const char *from2 = j->a;
            for (size_t n = j->bytes; n >= 64; n -= 64, to += 64, from2 += 64)
                __asm__ volatile("ldp q0, q1, [%1]\n\tldp q2, q3, [%1, #32]\n\tstp q0, q1, [%0]\n\tstp q2, q3, [%0, #32]" :: "r"(to), "r"(from2) : "v0", "v1", "v2", "v3", "memory");
        } else {
            memcpy(j->b, j->a, j->bytes);
            __asm__ volatile("" ::: "memory");
        }
        moved += j->bytes;
    } while (now() < end);
    j->rate = moved / (now() - from) / 1e9;
    return NULL;
}
static double stream(int kind, int threads)
{
    struct job jobs[16] = {{0}};
    pthread_t t[16];
    const size_t bytes = 48u << 20;
    go = 0;
    for (int i = 0; i < threads; i++) {
        jobs[i] = (struct job){kind, bytes, malloc(bytes), kind >= COPY ? malloc(bytes) : NULL, 1.2, 0, 0};
        memset(jobs[i].a, i + 1, bytes);
        if (jobs[i].b) memset(jobs[i].b, 1, bytes);
        pthread_create(&t[i], NULL, worker, &jobs[i]);
    }
    go = 1;
    double all = 0;
    for (int i = 0; i < threads; i++) {
        pthread_join(t[i], NULL);
        all += jobs[i].rate;
        free(jobs[i].a), free(jobs[i].b);
    }
    return all;
}
static void *chain_get(unsigned long n) { void *p = valloc(n); if (!p) exit(1); return memset(p, 0, n); }
static void chain_put(void *p, unsigned long n) { (void)n; free(p); }
#include "chain.h"
static void memory(void)
{
    int cores = 0;
    size_t n = sizeof cores;
    sysctlbyname("hw.ncpu", &cores, &n, NULL, 0);
    cores = cores > 16 ? 16 : cores < 1 ? 1 : cores;
    asked();
    static const char *name[] = {"read", "write", "copy", "copy as on Android"};
    for (int k = READ; k <= PLAIN; k++) printf("  %-18s one core %5.1f GB/s, %d cores %5.1f GB/s\n", name[k], stream(k, 1), cores, stream(k, cores));
    printf("  one access: in the caches (64 KB) %.1f ns, shared cache (4 MB) %.1f ns, memory (128 MB) near by %.1f ns, far away %.0f ns\n", chain(64 << 10, 1), chain(4 << 20, 1),
           chain(128u << 20, 1), chain(128u << 20, 0));
    asked();
}

// ---- cores ----
static double megahertz(double seconds)
{
    const double from = now();
    double best = 0;
    while (now() - from < seconds) {
        uint64_t n = 200000, x = 1;
        const double t = now();
        __asm__ volatile("1:\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\t"
                         "subs %0, %0, #1\n\tb.ne 1b" : "+r"(n), "+r"(x) :: "cc");
        const double mhz = 200000 * 8 / (now() - t) / 1e6;
        best = mhz > best ? mhz : best;
    }
    return best;
}
static void *clocked(void *p)
{
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    while (!go) usleep(100);
    *(double *)p = megahertz(1.5);
    return NULL;
}
static void cores(void)
{
    double one = 0, r[8] = {0};
    pthread_t t[8];
    go = 1;
    clocked(&one);
    go = 0;
    for (int i = 0; i < 8; i++) pthread_create(&t[i], NULL, clocked, &r[i]);
    go = 1;
    printf("  one thread %.0f MHz; eight:", one);
    for (int i = 0; i < 8; i++) pthread_join(t[i], NULL), printf(" %.0f", r[i]);
    puts(" MHz");
}

// ---- smoothness ----
static int rising(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static void smooth(double seconds)
{
    const int count = (int)(seconds * 60) < 60 ? 60 : (int)(seconds * 60);
    double *took = malloc(sizeof(double) * (size_t)count), start = now() + 0.1;
    const size_t bytes = 6 << 20;
    char *a = malloc(bytes), *b = malloc(bytes);
    memset(a, 1, bytes), memset(b, 1, bytes);
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    int late = 0;
    for (int i = 0; i < count; i++) {
        const double due = start + i / 60.0;
        while (now() < due - 0.0003) usleep(200);
        uint64_t n = 1000000, x = 1;                            // about 3 ms of additions and 1 ms of copying
        __asm__ volatile("1:\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\tadd %1, %1, #1\n\t"
                         "subs %0, %0, #1\n\tb.ne 1b" : "+r"(n), "+r"(x) :: "cc");
        memcpy(b, a, bytes);
        __asm__ volatile("" ::: "memory");
        took[i] = (now() - due) * 1000;
        late += took[i] > 1000 / 60.0;
    }
    qsort(took, (size_t)count, sizeof *took, rising);
    printf("  %d pieces of work, from due to done: half within %.1f ms, 95 of 100 within %.1f, 99 within %.1f, worst %.1f; %d later than a picture\n", count, took[count / 2],
           took[count * 95 / 100], took[count * 99 / 100], took[count - 1], late);
    asked();
    free(took), free(a), free(b);
}

// ---- battery ----
static int number(CFDictionaryRef d, const char *key, long long *out)
{
    CFStringRef k = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    CFNumberRef n = CFDictionaryGetValue(d, k);
    const int good = n && CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue(n, kCFNumberSInt64Type, out);
    CFRelease(k);
    return good;
}
static void power(int seconds)
{
    double current = 0, watts = 0, least = 1e9, most = -1e9;
    int n = 0;
    long long heat = 0, mv = 0, ma = 0;
    for (int s = 0; s < seconds; s += 2, sleep(2)) {
        io_service_t battery = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("AppleSmartBattery"));
        CFMutableDictionaryRef d = NULL;
        if (!battery || IORegistryEntryCreateCFProperties(battery, &d, NULL, 0) || !d) {
            puts("  no battery to ask");
            return;
        }
        IOObjectRelease(battery);
        if (number(d, "Voltage", &mv) && (number(d, "InstantAmperage", &ma) || number(d, "Amperage", &ma))) {
            const double w = (double)mv * (double)ma / 1e6;
            current += (double)ma, watts += w, n++;
            least = w < least ? w : least, most = w > most ? w : most;
        }
        (void)number(d, "Temperature", &heat);
        CFRelease(d);
    }
    if (n) printf("  battery over %d s: %.0f mA, %.2f W on average (%.2f to %.2f; minus: it is drained), battery %.1f C\n", seconds, current / n, watts / n, least, most, heat > 2000 ? (double)heat / 10 - 273.15 : 0);        // a tenth of a kelvin
    asked();
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";
    const int s = argc > 2 ? atoi(argv[2]) : 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!strcmp(what, "mem")) memory();
    else if (!strcmp(what, "mhz")) cores();
    else if (!strcmp(what, "smooth")) smooth(s > 0 && s < 600 ? s : 10);
    else if (!strcmp(what, "power")) power(s > 0 && s < 36000 ? s : 60);
    else return fputs("clockbench mem | mhz | smooth [s] | power [s]\n", stderr), 2;
    return 0;
}
