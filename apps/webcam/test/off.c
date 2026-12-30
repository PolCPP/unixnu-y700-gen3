// SPDX-License-Identifier: GPL-2.0-only
// off [PART OF] - ../camera.c, the real driver (Tb321fuCamera.cpp through driver.py) and state.c's made-up camera block together: the tablet goes to sleep at
// any moment, programs are killed at any step. After the driver's notice nothing of the camera may be on, or the driver must have said so.
#define DRIVER
#include "state.c"
#include <setjmp.h>
bool tb321fu_camera_sleep(bool going);
void driver_asks_for_sleep(void);
void driver_new_start(void);
bool driver_used(void);
uint32_t model_rd(uint64_t);
void model_wr(uint64_t, uint32_t);
int model_vote(uint32_t, uint32_t);
void model_wait(uint32_t, int);
uint64_t model_us(void);
void model_lock(int);
void model_say(const char *, ...);
static uint32_t mm0, mm1;
static bool voteFails, inside, told, slept, answer;
static int writes, sayings;
static char said[200];
static long left, steps, sleepIn, events;          // the program is killed after so many steps; the tablet wants to sleep at this access or wait of the driver (-1: never)
static double since, worst;
static jmp_buf dead;
static bool isRoot(uint64_t a) { static const uint32_t all[] = {0x132d4, 0x10034, 0x10018, 0x1325c, 0x131a4, 0x131cc, 0x131e8, 0x15000, 0x15054, 0x1104c, 0x15144, 0x15184, 0x13000, 0x13028}; for (int i = 0; i < 14; ++i) if (a == CC + all[i]) return true; return false; }
static void event(void);
uint32_t model_rd(uint64_t a) { event(); if (a >= 0x81000000) return 0; const uint32_t v = look(a); return a == 0xac15c0c || a == 0xac16c0c ? v | 1 << 24 : isRoot(a) ? v & ~1u : v; }
void model_wr(uint64_t a, uint32_t v) { event(); ++writes; put32(a, v); }
int model_vote(uint32_t a, uint32_t v) { event(); ++writes; clockMs += 0.1; if (voteFails) return ETIMEDOUT; if (a == 0x50028) mm0 = v; if (a == 0x5002c) mm1 = v; return 0; }
static void event(void) { ++events; if (sleepIn > 0 && !told && inside && !--sleepIn) { told = true; since = clockMs; driver_asks_for_sleep(); } }      // the other thread: says so, then waits for the lock
void model_wait(uint32_t us, int sleeps) { (void)sleeps; event(); clockMs += us / 1000.0; }
uint64_t model_us(void) { clockMs += 0.0005; return (uint64_t)(clockMs * 1000); }
void model_lock(int on) { inside = on; }
void model_say(const char *form, ...) { va_list v; va_start(v, form); vsnprintf(said, sizeof said, form, v); va_end(v); ++sayings; }
static void sleepNow(void)
{
    if (!told) { told = true; since = clockMs; }
    answer = tb321fu_camera_sleep(true); slept = true;
    worst = clockMs - since > worst ? clockMs - since : worst;
}
static int fake(int fd, unsigned long what, void *arg)
{
    (void)fd; (void)what;
    struct tb321fu_camera_run *run = arg;
    struct tb321fu_camera_step *s = (void *)(uintptr_t)run->steps;
    uint32_t n = run->count;
    if (s->code == Tb321fuCameraFlush) return run->error = 0;                      // the picture memory is not the driver's here
    if (s->code == Tb321fuCameraMemory) { s->result = 0x100000; return run->error = 0; }
    const bool kill = left >= 0 && left <= (long)n;
    if (kill) n = (uint32_t)left; else if (left >= 0) left -= (long)n;
    steps += n;
    run->error = tb321fu_camera_steps(s, n, &run->done);
    if (kill) longjmp(dead, 1);
    if (told && !slept) sleepNow();
    return 0;
}
static void newProgram(void) { sensor = NULL; count = 0; device = -1; lost = stuck = false; early = NULL; silent = 0; lensAt = -1; lensOff = (struct timespec){0}; left = sleepIn = -1; told = slept = false; }
static void newTablet(void) { restart(); newProgram(); driver_new_start(); mm0 = 0x6232909f; mm1 = 0x60000001; voteFails = false; writes = sayings = 0; *said = 0; }
static bool offForSleep(void) { return allOff() && mm0 == 0x6232909f && mm1 == 0x60000001 && !*reg(TLMM + 11 * 0x1000 + 4) && !*reg(TLMM + 109 * 0x1000 + 4); }
static bool wake(void) { tb321fu_camera_sleep(false); told = slept = false; sleepIn = -1; return true; }
static bool run(int c, bool all) { const bool ok = works(c); return all ? !camera_off() && ok : ok; }
static long length(int c) { newTablet(); steps = events = 0; run(c, true); return steps; }
int main(int n, char **v)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const int part = n > 2 ? atoi(v[1]) : 0, of = n > 2 ? atoi(v[2]) : 1;
    FILE *f = fopen("state.txt", "w"); fprintf(f, "[front]\n100 0 0\n[front on]\n100 1 0\n[rear]\n100 0 0\n[rear on]\n100 1 0\n"); fclose(f);
    if (!part) {
        newTablet(); sleepNow(); check("no camera used: a sleep writes nothing, says nothing", answer && !writes && !sayings); wake(); check("and the camera works after it", run(0, true) && offForSleep());
        writes = 0; told = slept = false; sleepNow(); check("the program has switched all off: the driver only makes sure", answer && offForSleep() && strstr(said, "was off already") != NULL);
        writes = 0; wake(); sleepNow(); check("the next sleep writes nothing again", answer && !writes); wake();
    }
    for (int c = 0; c < 2; ++c) {
        if (!part) {
            printf("%s\n", kModes[c].name);
            uint32_t k;
            newTablet(); camera_start(c, "state.txt", (struct light){1000, 2}); camera_next(&k, 400); since = clockMs; sleepNow();
            check("a sleep while pictures come: all off, and it says so", answer && offForSleep() && strstr(said, "off for the sleep, network at rest in") != NULL); printf("  \"%.*s\", %.1f ms\n", (int)strcspn(said, "\n"), said, clockMs - since);
            check("the program gets no pictures and no register is touched", !camera_next(&k, 400) && lost); camera_say(); camera_stop();
            check("a start while it sleeps fails", camera_start(c, "state.txt", (struct light){1000, 2}) && offForSleep());
            wake(); check("after the wake it works again", run(c, false) && run(!c, true) && offForSleep());
            newTablet(); camera_start(c, "state.txt", (struct light){1000, 2}); camera_next(&k, 400); sleepNow(); wake(); check("a program that has noticed nothing: still refused after the wake", !camera_next(&k, 400) && lost && offForSleep());
            tb321fu_camera_opened(); lost = false; check("nor does it touch a register without power after somebody else has opened the device", !camera_next(&k, 400) && lost); camera_stop();
            newTablet(); works(c); sleepNow(); check("a sleep between two uses", answer && offForSleep()); wake(); check("and on", run(c, true));
            newTablet(); quiet = true; works(c); sleepNow(); check("a network that does not answer its handshake", answer && offForSleep()); wake(); check("and on", run(c, true));
            newTablet(); camera_start(c, "state.txt", (struct light){1000, 2}); hangs = true; depth = Strong; sleepNow(); check("a hanging receiver, the reset ends it", answer && offForSleep()); wake(); camera_stop(); check("and on", run(c, true));
            newTablet(); camera_start(c, "state.txt", (struct light){1000, 2}); hangs = true; depth = Never; since = clockMs; sleepNow();
            check("a transfer that never ends: the power stays, the sleep is told", !answer && domain() && *reg(NETWORK) & 1 && !cuts && strstr(said, "NOT off for the sleep (-3") != NULL); printf("  \"%.*s\", %.1f ms\n", (int)strcspn(said, "\n"), said, clockMs - since);
            wake(); depth = Drains; drain(); told = slept = false; sleepNow(); check("and the next sleep tries again", answer && offForSleep()); wake(); camera_stop(); check("and on", run(c, true));
            newTablet(); works(c); voteFails = true; sleepNow(); check("the power controller does not answer: the sleep is told", !answer); voteFails = false; wake(); sleepNow(); check("the next one is fine", answer && offForSleep()); wake();
            newTablet(); clocks(); *reg(NETWORK) = 0; for (int i = 0; i < 3; ++i) *reg(CC + kNetworkGates[i]) = 0; mm0 = 0x60000001; sleepNow(); check("as a tool of tests/camera leaves it, network closed", answer && offForSleep()); wake();
            newTablet(); clocks(); *reg(CC) &= ~1u; sleepNow(); check("power without a clock source: nothing is touched, the sleep is told", !answer && domain()); wake(); check("and the next start cures it", run(c, true));
        }
        length(c);                                 // the first ever reads the list of the supplies
        const long all = length(c), most = events;
        long bads = 0, light = 0, tried = 0;
        // Killed after every single step; then the tablet sleeps, or another program starts, or both.
        for (long at = part; at <= all; at += of) for (int then = 0; then < 3; ++then, ++tried) {
            newTablet(); left = at;
            if (!setjmp(dead)) run(c, true);
            newProgram();
            bool ok = true;
            if (then != 1) { sleepNow(); ok = answer ? offForSleep() : (++light, !cuts); wake(); newProgram(); }
            if (then) ok = ok && run(then == 1 ? !c : c, true) && offForSleep();
            if (!ok || fatal) { if (!bads++) printf("  killed after step %ld, then %d: %s\n", at, then, why); fatal = 0; }
        }
        char text[120]; snprintf(text, sizeof text, "%s, killed after any of %ld steps, then sleep or start: %ld runs, %ld light sleeps", kModes[c].name, all, tried, light);
        check(text, !bads); bads = light = tried = 0;
        // The tablet wants to sleep at any step, in the middle of a list as well; the program goes on, the tablet wakes, the program starts again.
        for (long at = part + 1; at <= most; at += of, ++tried) {
            newTablet(); sleepIn = at;
            run(c, true);
            bool ok = true;
            if (slept) ok = answer ? offForSleep() : (++light, !cuts);
            wake();
            if (!ok || !run(c, true) || !offForSleep() || fatal) { if (!bads++) printf("  wanted at access %ld: %s\n", at, why); fatal = 0; }
        }
        snprintf(text, sizeof text, "%s, sleep wanted at any moment while it runs: %ld runs, %ld light sleeps", kModes[c].name, tried, light);
        check(text, !bads);
    }
    printf("  (the longest from the notice to the end: %.0f ms)\n", worst); check("never a second", worst < 1000);
    unlink("state.txt");
    return printf("%s\n", bad ? "WRONG" : "all right"), bad != 0;
}
