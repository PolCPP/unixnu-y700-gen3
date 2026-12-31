// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host test of the 24 MHz timebase: the kernel's own functions, cut out of the patched sources by gen.py, on real signed files of macOS.
//   clocktest <dyld> <libsystem_kernel.dylib> [more files]      (files are only read)
#include <CommonCrypto/CommonDigest.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#undef PAGE_SIZE
#define PAGE_SIZE 4096
#undef PAGE_MASK
#define PAGE_MASK 4095
#define __probable(x) __builtin_expect(!!(x), 1)
#define __improbable(x) __builtin_expect(!!(x), 0)
#define os_atomic_add(p, v, m) (*(p) += (v))
#define os_atomic_inc(p, m) (++*(p))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define NULLVP ((struct vnode *)0)
#define TIMEBASE_SCALE_NO_SHIFT 64
typedef uint64_t memory_object_offset_t;
static uint32_t ml_timebase_scale_num = 5, ml_timebase_scale_den = 4, ml_timebase_scale_den_shift = 2;
static uint64_t ml_timebase_scale_num_inverse = UINT64_MAX / 5 + 1;
static bool scaledOn = true;
static bool ml_timebase_user_scaled(void) { return scaledOn; }
#include "routine.inc"
#include "convert.inc"
struct vnode { const char *v_name; };
union cs_hash_union { CC_SHA256_CTX sha256; };
struct cs_hash { size_t cs_size; void (*cs_init)(void *); void (*cs_update)(void *, const void *, size_t); void (*cs_final)(void *, void *); };
static void hInit(void *c) { CC_SHA256_Init(c); }
static void hUpdate(void *c, const void *d, size_t n) { CC_SHA256_Update(c, d, (CC_LONG)n); }
static void hFinal(void *o, void *c) { CC_SHA256_Final(o, c); }
static const struct cs_hash sha = {32, hInit, hUpdate, hFinal};
#define CS_TEXT_FIXUP_MAX 32
#define CS_TEXT_FIXUP_BYTES 16
struct cs_text_fixup { char name[64]; uint64_t offset; uint8_t original[16], replacement[16]; uint32_t length; };
static struct cs_text_fixup cs_text_fixups[CS_TEXT_FIXUP_MAX];
static uint32_t cs_text_fixup_count, cs_text_fixup_applied;
static int allocations;
static void *kalloc(size_t n) { allocations++; return malloc(n); }
#define Z_WAITOK 0
#define kalloc_data(n, f) kalloc(n)
#define printf(...) ((void)0)
#include "fixup.inc"
#undef printf
static int bad, checks;
#define CHECK(x) do { checks++; if (!(x)) { bad++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
static uint64_t rnd(void) { static uint64_t s = 88172645463325252ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static uint64_t user(uint64_t c) { return c + (c >> 2); }

static void conversions(void) {
    uint64_t last = 0;
    for (int i = 0; i < 20000000; i++) {
        uint64_t c = rnd() >> (rnd() & 63);
        if (c > UINT64_MAX / 5 * 4) c >>= 1;                               // where the result still fits 64 bits
        const uint64_t want = (uint64_t)((__uint128_t)c * 5 / 4);
        if (timebase_from_counter(c) != want || user(c) != want) { CHECK(!"scaled read"); return; }
    }
    checks++;
    const uint64_t year = 19200000ull * 86400 * 365;
    for (uint64_t c = 100 * year; c < 100 * year + 1000000; c++) {       // never back, never more than two ahead per tick
        const uint64_t t = timebase_from_counter(c);
        if (last && (t <= last || t - last > 2)) { CHECK(!"steps"); return; }
        last = t;
    }
    checks++;
    CHECK(timebase_from_counter(19200000ull * 3600 * 24 * 30) == 24000000ull * 3600 * 24 * 30);    // a month is a month
    // The timer: at the deadline or up to one counter tick after it, for every distance the kernel can ask for
    for (int i = 0; i < 20000000; i++) {
        const uint32_t dec = (uint32_t)(rnd() >> 33) >> (rnd() & 31);
        const uint64_t now = rnd() >> 12, ticks = timebase_decrementer_to_counter(dec);
        const uint64_t at = timebase_from_counter(now), then = timebase_from_counter(now + ticks);
        if (ticks != ((uint64_t)dec * 4 + 4) / 5 || then + 1 < at + dec || then > at + dec + 2) { CHECK(!"decrementer"); return; }
    }
    checks++;
    uint32_t early = 0;
    for (uint32_t d = 1; d < 5000000; d++) { const uint64_t now = rnd() >> 12; early += timebase_from_counter(now + timebase_decrementer_to_counter(d)) < timebase_from_counter(now) + d; }
    printf("timer: one 24 MHz tick (42 ns) early in %u of 4999999 cases, from the two roundings down\n", early);
    CHECK(timebase_decrementer_to_counter(0) == 0 && timebase_decrementer_to_counter(1) == 1 && timebase_decrementer_to_counter(0x7fffffff) == 1717986918);
    CHECK((uint64_t)(((__uint128_t)100000000000ull * 24000000) / 1000000000) == 2400000000ull && 100000000000ull * 3 / 125 == 2400000000ull);  // Swift's own 3/125
}

static void hash(const uint8_t *d, size_t n, uint32_t shift, uint8_t *out) {
    CC_SHA256_CTX c;
    if (!shift) { CC_SHA256(d, (CC_LONG)n, out); return; }
    CC_SHA256_Init(&c);
    for (size_t i = 0; i < n; i += 1u << shift) { uint8_t p[32]; CC_SHA256(d + i, (CC_LONG)MIN(n - i, (size_t)1 << shift), p); CC_SHA256_Update(&c, p, 32); }
    CC_SHA256_Final(out, &c);
}

static int file(const char *path) {
    struct vnode vp = {strrchr(path, '/') ? strrchr(path, '/') + 1 : path};
    struct stat s; const int fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &s)) { printf("cannot read %s\n", path); return 1; }
    const uint8_t *m = mmap(0, (size_t)s.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    const size_t blocks = (size_t)s.st_size / 16384;
    uint8_t *b = malloc(16384); int routines = 0, pages = 0;
    for (size_t i = 0; i < blocks; i++) {
        const uint64_t at = i * 16384;
        uint8_t before[32], after[32], multi[32], got[32];
        memcpy(b, m + at, 16384);
        int changed = 0;
        for (int p = 0; p < 4; p++) {                                       // as the kernel does: 4 KiB pages, each on its own
            size_t slow = 0;                                                   // the plain search, word by word
            const uint32_t *w = (const uint32_t *)(b + 4096 * p);
            for (size_t k = 0; k + 9 <= 1024; k++) slow += !memcmp(w + k, ml_timebase_routine_head, 24) && !memcmp(w + k + 6, ml_timebase_routine_signed, 12);
            const uint32_t had = ml_timebase_user_fixups;
            const unsigned r = ml_timebase_user_fixup(b + 4096 * p);
            if (r != (slow ? 3u : 0u) || ml_timebase_user_fixups - had != slow) { CHECK(!"found all"); return 1; }
            if (r) {
                routines += (int)slow; pages++; changed++;
                CHECK(ml_timebase_user_fixup(b + 4096 * p) == 2);              // again: nothing to do, but the page holds one
                hash(m + at + 4096 * p, 4096, 0, before); hash(b + 4096 * p, 4096, 0, after); CHECK(memcmp(before, after, 32));
                cs_text_fixup_hash(&vp, at + 4096 * p, b + 4096 * p, 4096, &sha, 0, after); CHECK(!memcmp(before, after, 32));
                b[4096 * p + 1] ^= 1;                                          // any other byte still counts
                cs_text_fixup_hash(&vp, at + 4096 * p, b + 4096 * p, 4096, &sha, 0, after); CHECK(memcmp(before, after, 32));
                b[4096 * p + 1] ^= 1;
                for (size_t k = 0; k < 1024; k++) if (((uint32_t *)(b + 4096 * p))[k] != ((const uint32_t *)(m + at + 4096 * p))[k])
                    printf("  %s 0x%llx: %08x\n", vp.v_name, (unsigned long long)at + 4096 * p + 4 * k, ((uint32_t *)(b + 4096 * p))[k]);
            }
        }
        const int had = allocations;
        void *copy = cs_text_fixup_signed_copy(&vp, (off_t)at, b, 16384);
        if (!changed) { if (copy || allocations != had) { CHECK(!"no copy without a change"); return 1; } continue; }
        CHECK(copy && !memcmp(copy, m + at, 16384)); free(copy);
        hash(m + at, 16384, 0, before); memset(got, 0, 32); cs_text_fixup_hash(NULL, at, b, 16384, &sha, 0, got); CHECK(!memcmp(before, got, 32));
        hash(m + at, 16384, 12, multi); cs_text_fixup_hash(&vp, at, b, 16384, &sha, 12, got); CHECK(!memcmp(multi, got, 32));
        CHECK(cs_text_fixup_restore(&vp, at, b, 16384) > 0 && !memcmp(b, m + at, 16384));
        memset(got, 7, 32); cs_text_fixup_hash(&vp, at, b, 16384, &sha, 0, got); CHECK(got[0] == 7 && got[31] == 7);   // nothing changed: left alone
    }
    printf("%s: %zu blocks, %d routines in %d pages\n", vp.v_name, blocks, routines, pages);
    munmap((void *)m, (size_t)s.st_size); close(fd); free(b);
    return 0;
}

static void placed(void) {
    // One routine at every place of a page: whole within nine words or left alone; then two side by side; configured fixups beside it
    static uint32_t page[1024], want[1024];
    for (size_t at = 0; at < 1024; at++) {
        for (size_t k = 0; k < 1024; k++) page[k] = 0xf9400061;             // the commonest of the routine's own words everywhere
        const uint32_t whole[10] = {0xd5033fdf, 0xf9400061, 0xd53be040, 0xf9400062, 0xeb02003f, 0x54ffff81, 0x8b010000, 0xd65f03c0, 0xf9400061, 0xd53be0c0};
        for (size_t k = 0; k < 10 && at + k < 1024; k++) page[at + k] = whole[k];
        memcpy(want, page, 4096);
        const unsigned r = ml_timebase_user_fixup(page);
        if (r != (at + 9 <= 1024 ? 3u : 0u)) { CHECK(!"every place"); return; }
        if (r) {
            if (page[at + 6] != 0x8b400800 || page[at + 7] != 0x8b010000 || page[at + 8] != 0xd65f03c0) { CHECK(!"words"); return; }
            if (cs_text_fixup_restore(NULL, 0, page, 4096) != 1) { CHECK(!"restore"); return; }
        }
        if (memcmp(want, page, 4096)) { CHECK(!"as before"); return; }
    }
    checks++;
    struct vnode vp = {"thing"};
    for (int i = 0; i < 200000; i++) {
        for (size_t k = 0; k < 1024; k++) page[k] = (uint32_t)rnd();
        size_t at = rnd() % 40; int n = 0;
        while (at + 9 <= 1024) { memcpy(page + at, ml_timebase_routine_head, 24); memcpy(page + at + 6, ml_timebase_routine_signed, 12); n++; at += 9 + rnd() % 300 * (rnd() & 1); }
        cs_text_fixup_count = (uint32_t)(rnd() % 4);
        for (uint32_t f = 0; f < cs_text_fixup_count; f++) {                 // configured fixups between the routines, not over them
            struct cs_text_fixup *c = &cs_text_fixups[f]; strcpy(c->name, rnd() & 7 ? "thing" : "other"); c->length = 4; size_t k;
            for (k = rnd() % 1024; ; k = (k + 1) % 1024) { bool in = false; for (size_t q = k >= 8 ? k - 8 : 0; q <= k && q + 9 <= 1024; q++) in |= !memcmp(page + q, ml_timebase_routine_head, 24); for (uint32_t g = 0; g < f; g++) in |= cs_text_fixups[g].offset == 0x8000 + 4 * k; if (!in) break; }
            c->offset = 0x8000 + 4 * k; memcpy(c->original, page + k, 4); const uint32_t v = (uint32_t)rnd(); memcpy(c->replacement, &v, 4);
        }
        memcpy(want, page, 4096);
        uint8_t h1[32], h2[32]; hash((void *)want, 4096, 0, h1);
        const uint32_t f1 = cs_text_fixup_page(&vp, 0x8000, page); const unsigned r = ml_timebase_user_fixup(page);
        if (r != (n ? 3u : 0u) || cs_text_fixup_page(&vp, 0x8000, page) != f1) { CHECK(!"mixed"); break; }
        if (n || f1) { cs_text_fixup_hash(&vp, 0x8000, (void *)page, 4096, &sha, 0, h2); if (memcmp(h1, h2, 32)) { CHECK(!"mixed hash"); break; } }
        if (cs_text_fixup_restore(&vp, 0x8000, page, 4096) != f1 + (uint32_t)n || memcmp(want, page, 4096)) { CHECK(!"mixed restore"); break; }
    }
    checks++; cs_text_fixup_count = 0;
    scaledOn = false;                                                          // the switch off: nothing is touched
    memcpy(page + 100, ml_timebase_routine_head, 24); memcpy(page + 106, ml_timebase_routine_signed, 12); memcpy(want, page, 4096);
    CHECK(ml_timebase_user_fixup(page) == 0 && !memcmp(want, page, 4096)); scaledOn = true;
}

int main(int argc, char **argv) {
    conversions(); placed();
    for (int i = 1; i < argc; i++) bad += file(argv[i]);
    uint32_t *page = malloc(4096); for (int k = 0; k < 1024; k++) page[k] = (uint32_t)rnd();
    mach_timebase_info_data_t tb; mach_timebase_info(&tb); volatile unsigned sink = 0;
    const uint64_t t = mach_absolute_time(); for (int i = 0; i < 1000000; i++) sink += ml_timebase_user_fixup(page);
    printf("one page without the routine: %.0f ns on this Mac\n", (double)(mach_absolute_time() - t) * tb.numer / tb.denom / 1e6);
    printf("%s: %d checks, %d failed\n", bad ? "FAILED" : "ok", checks, bad); return bad != 0;
}
