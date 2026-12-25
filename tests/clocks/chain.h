// SPDX-License-Identifier: BSD-2-Clause-Patent
// One chain of accesses through memory, the same code in clockbench.c (macOS) and chain-android.c. The caller has: void *chain_get(unsigned long),
// void chain_put(void *, unsigned long), double now(void) in seconds.
// near: all lines of one 4 KB page in random order, then the next page, so an address is translated once in 64 accesses.
// far: every access somewhere else (what bench/speed measures). far minus near is mostly translation, which no memory clock cures.
static unsigned long chain_seed = 88172645463325252ul;
static unsigned chain_random(unsigned below)
{
    chain_seed ^= chain_seed << 13, chain_seed ^= chain_seed >> 7, chain_seed ^= chain_seed << 17;
    return (unsigned)((chain_seed >> 20) % below);
}
static void chain_mix(unsigned *o, unsigned n)
{
    for (unsigned i = n - 1; i; i--) { unsigned k = chain_random(i + 1), x = o[i]; o[i] = o[k], o[k] = x; }
}
static double chain(unsigned long bytes, int near)
{
    const unsigned lines = (unsigned)(bytes / 64), pages = lines / 64, steps = 3000000;
    char *m = chain_get(bytes);
    unsigned *o = chain_get(lines * 4ul), *page = chain_get(pages * 4ul);
    for (unsigned i = 0; i < pages; i++) page[i] = i;
    for (unsigned i = 0; i < lines; i++) o[i] = i;
    if (near) {
        chain_mix(page, pages);
        for (unsigned p = 0; p < pages; p++) {
            for (unsigned i = 0; i < 64; i++) o[p * 64 + i] = page[p] * 64 + i;
            chain_mix(o + p * 64, 64);
        }
    } else {
        chain_mix(o, lines);
    }
    for (unsigned i = 0; i < lines; i++) *(void *volatile *)(m + 64ul * o[i]) = m + 64ul * o[i + 1 < lines ? i + 1 : 0];
    void *p = m + 64ul * o[0];
    const double from = now();
    for (unsigned i = 0; i < steps; i++) p = *(void *volatile *)p;
    const double ns = (now() - from) * 1e9 / steps;
    chain_put(m, bytes), chain_put(o, lines * 4ul), chain_put(page, pages * 4ul);
    return ns;
}
