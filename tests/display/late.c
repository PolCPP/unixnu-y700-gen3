// SPDX-License-Identifier: BSD-2-Clause-Patent
// late SECONDS [PID] > file     ON the tablet, no root: every moment the kernel notes between the pictures (sysctl debug.tb321fu_trace) and every picture
// (debug.tb321fu_frames). Kept in memory and written at the end, so that the recording itself moves nothing. PID: a program of yours, e.g. the Finder; its
// processor time goes along. Lines, all times in us: H head, E time what more, P number arrival flip shown compositor-time core slot, C time app-cpu-us app-wakes, L entries lost. late.py on the Mac reads it.
#include <libproc.h>
#include <mach/mach_time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <unistd.h>
#define RING 2048u
static struct { uint32_t head[12]; uint64_t e[RING][2]; } t;
static struct { uint32_t head[16]; uint64_t f[128][5]; } s;
typedef struct { uint64_t a, b, c; } Event; typedef struct { uint32_t n; uint64_t f[5]; } Picture;
int main(int c, char **v)
{
    const int seconds = c > 1 ? atoi(v[1]) : 10, pid = c > 2 ? atoi(v[2]) : 0;
    if (seconds < 1 || seconds > 900) return fputs("late SECONDS (1 to 900) [PID]\n", stderr), 2;
    const size_t room = (size_t)seconds * 3000 + 4096, shots = (size_t)seconds * 130 + 256;
    Event *all = malloc(room * sizeof *all); Picture *pics = malloc(shots * sizeof *pics); Event *app = malloc(((size_t)seconds * 5 + 8) * sizeof *app);
    size_t n = 0, k = 0, m = 0; uint32_t seen = 0, shown = 0, lost = 0, missed = 0; mach_timebase_info_data_t mine; mach_timebase_info(&mine);
    if (!all || !pics || !app) return 1;
    const uint64_t end = mach_absolute_time() + (uint64_t)seconds * 1000000000ull * mine.denom / mine.numer;
    for (int first = 1, last = 0; !last; first = 0) {
        if (!first) usleep(200000);
        last = mach_absolute_time() >= end;
        size_t size = sizeof t;
        if (sysctlbyname("debug.tb321fu_trace", &t, &size, 0, 0) || size != sizeof t || t.head[0] != 1 || t.head[1] != RING) return puts("H no recording in this kernel"), 1;
        size = sizeof s;
        if (sysctlbyname("debug.tb321fu_frames", &s, &size, 0, 0) || size != sizeof s || s.head[0] != 1) return puts("H no picture list in this kernel"), 1;
        if (pid && m < (size_t)seconds * 5 + 8) { struct rusage_info_v4 r; if (!proc_pid_rusage(pid, RUSAGE_INFO_V4, (rusage_info_t *)&r)) app[m++] = (Event){mach_absolute_time(), r.ri_user_time + r.ri_system_time, r.ri_interrupt_wkups + r.ri_pkg_idle_wkups}; }
        const uint32_t now = t.head[2], done = s.head[1] > 2 ? s.head[1] - 2 : 0;
        if (first) { seen = now; shown = done; continue; }
        if (now - seen > RING) { lost += now - seen - RING; seen = now - RING; }
        for (; seen != now; ++seen) {
            const uint64_t *e = t.e[seen % RING];
            if ((uint8_t)(e[1] >> 48) != (uint8_t)seen || !e[1]) { ++lost; continue; }     // written over, or not yet written, while it was read
            if (n < room) all[n++] = (Event){e[0], e[1] >> 56, e[1] & 0xffffffffffffull};
        }
        if (done - shown > 124) { missed += done - shown - 124; shown = done - 124; }
        for (; shown != done; ++shown) if (k < shots) { pics[k].n = shown; memcpy(pics[k++].f, s.f[shown & 127], sizeof s.f[0]); }
    }
#define US(x) ((unsigned long long)((__uint128_t)(x) * t.head[4] / t.head[5] / 1000))
    printf("H 1 compositor %u warm %u beat %u spins %u met %u\n", t.head[3], t.head[6], t.head[7], t.head[8], t.head[9]);
    for (size_t i = 0; i < n; ++i) printf("E %llu %llu %llu\n", US(all[i].a), (unsigned long long)all[i].b, (unsigned long long)all[i].c);
    for (size_t i = 0; i < k; ++i) printf("P %u %llu %llu %llu %llu %llu %llu\n", pics[i].n, (unsigned long long)pics[i].f[0], (unsigned long long)pics[i].f[1], (unsigned long long)pics[i].f[2], (unsigned long long)pics[i].f[3], (unsigned long long)(pics[i].f[4] & 255), (unsigned long long)(pics[i].f[4] >> 8 & 255));
    for (size_t i = 0; i < m; ++i) printf("C %llu %llu %llu\n", US(app[i].a), US(app[i].b), (unsigned long long)app[i].c);
    printf("L %u %u\n", lost, missed); return 0;
}
