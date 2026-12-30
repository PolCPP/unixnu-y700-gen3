// SPDX-License-Identifier: GPL-2.0-only
// state - ../camera.c on a made-up camera block that others left in any state: closed memory network, hanging receiver, half of it off. Does the next start
// cure it? And is nothing spoken to that has no power or clock (on the tablet that stops everything), nor power cut under a transfer?
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
static int fake(int fd, unsigned long what, void *arg);
static double clockMs;
static int fakeTime(clockid_t c, struct timespec *t) { (void)c; const double x = clockMs + 1e6; t->tv_sec = (time_t)(x / 1000); t->tv_nsec = (long)((x - (double)t->tv_sec * 1000) * 1e6); return 0; }
#define ioctl fake
#ifdef DRIVER                                      // test/off.c: the same camera block, but behind the real driver
#include <stdbool.h>
#include <stdarg.h>
void tb321fu_camera_opened(void);
#define open(...) (tb321fu_camera_opened(), 7)
#else
#define open(...) 7
#endif
#define close(n) ((void)(n))
#define usleep(n) ((void)(clockMs += (n) / 1000.0))
#define clock_gettime fakeTime
static ssize_t memoryRead(void *to, size_t n, off_t at);
#define pread(fd, to, n, at) memoryRead(to, n, at)
#include "../camera.c"
#undef open
#undef close
enum { Fine, Drains, Strong, Power, Never };       // a hanging receiver ends: - / when the network opens / by the stronger reset / only without power / never
enum { used = 4096 };
static struct { uint64_t at; uint32_t v; } regs[used];
static int depth, fatal, cuts, bad, handshakes, address;
static int room = Slots;
static bool hangs, flowing, quiet, resetDone, done;       // quiet: the network does not answer the handshake, as it often does
static char why[128];
// The writer: it takes the addresses in the order they were given, queueLong later; each picture carries its number, in its last line too.
static uint32_t given[1 << 16], stored[Slots], shots; static int givens, queueLong; static bool black; static double nextShot;
static ssize_t memoryRead(void *to, size_t n, off_t at) { memset(to, 0, n); const uint32_t v = black ? 0 : stored[(uint32_t)at / size % Slots]; memcpy(to, &v, 4); return (ssize_t)n; }
static uint32_t *reg(uint64_t a) { for (uint32_t i = (uint32_t)(a >> 2) * 2654435761u >> 20, n = 0; n < used; ++n, i = (i + 1) % used) { if (!regs[i].at) regs[i].at = a; if (regs[i].at == a) return &regs[i].v; } abort(); }
static bool pll(void) { return (*reg(CC) & 5) == 5; }
static bool domain(void) { return !(*reg(CC + 0x132bc) & 1); }
static bool gate(uint32_t g) { return *reg(CC + g) & 1; }
static bool network(void) { return domain() && pll() && *reg(GCC + 0x26010) & 1 && *reg(GCC + 0x2601c) & 1 && gate(0x13284) && gate(0x13274) && gate(0x131bc) && *reg(NETWORK) & 1; }
static void die(const char *what, uint64_t a) { if (!fatal++) snprintf(why, sizeof why, "%s %llx", what, a); }
static bool isGate(uint64_t a)
{
    static const uint32_t more[] = {0x131e4, 0x13200, 0x15018, 0x1506c, 0x1511c + 0x40, 0x15120 + 0x40, 0x1511c + 0x80, 0x15120 + 0x80, 0x132d0};       // control buses, sensors' clocks, lanes
    for (int i = 0; i < 5; ++i) if (a == CC + kBusGates[i]) return true;
    for (int i = 0; i < 3; ++i) if (a == CC + kNetworkGates[i]) return true;
    for (int i = 0; i < 6; ++i) if (a == CC + kReceiverGates[i]) return true;
    for (int i = 0; i < 9; ++i) if (a == CC + more[i]) return true;
    return false;
}
static void reach(uint64_t a)                      // may this address be spoken to now?
{
    if (a >= CC && a < CC + 0x20000 && !(*reg(GCC + 0x26004) & 1)) die("clock controller without its bus clock:", a);
    if (a < 0xac00000 || a >= CC) return;
    if (!domain() || !pll() || !gate(0x13220) || !gate(0x132d0)) die("no power or bus clock:", a);
    if (a >= 0xac15000 && a < 0xac17000 && !gate(a < 0xac16000 ? 0x131e4 : 0x13200)) die("control bus without clock:", a);
    if (a >= CSID && a < VFE + 0x1000) for (int i = 0; i < 5; ++i) if (!gate(kReceiverGates[i])) { die("receiver without clock:", a); break; }
}
static void drain(void) { if (hangs && depth == Drains && network()) hangs = false; }
static uint32_t look(uint64_t a)
{
    reach(a);
    if (isGate(a)) { const uint32_t v = *reg(a); return (v & 0x7fffffff) | (v & 1 ? 0 : 0x80000000); }
    if (a == CC) return *reg(a) | (*reg(a) & 4 && *reg(CC + 4) & 1 ? 0x80000000 : 0);
    if (a == CC + 0x132c0) return domain() ? 1 << 16 : 1 << 15;
    if (a == NETWORK + 4) return *reg(NETWORK) & 1 ? network() && !quiet : hangs ? 2 : 0;
    if (a == CSID + 0x7c) return resetDone;
    if (a == CSID + 0x8c) { if (flowing && !hangs && !network()) hangs = true; 
        if (!flowing || hangs) return done = false;
        if (nextShot < clockMs - 34 * 50) nextShot = clockMs;
        for (; clockMs >= nextShot; nextShot += 34) { const int k = givens - 1 - queueLong; stored[k < 0 ? (k + 4 * slots) % slots : (int)((given[k & 0xffff] - base) / size)] = ++shots; done = true; }
        return done; }
    if (a == 0xac15c0c || a == 0xac16c0c) return 0x111111;
    if ((a & 0xeff) == 0x01c && a >= 0xac15000 && a < 0xac17000) return 1;
    if ((a & 0xeff) == 0x018 && a >= 0xac15000 && a < 0xac17000) return address == 0x2f || !sensor ? 0 : (uint32_t)(sensor->value >> 8) << 8 | (uint32_t)(sensor->value & 255) << 16;
    return *reg(a);
}
static void put32(uint64_t a, uint32_t v)
{
    reach(a);
    const bool had = domain(), ran = pll();
    
    *reg(a) = v;
    if (ran && !pll() && domain()) die("clock source off under power", 0);
    if (a >= 0xac15000 && a < 0xac17000 && (a & 0xcff) == 0x010 && (a & 0xfff) >= 0x300 && (v & 15) == 1) address = (int)(v >> 4 & 0x7f);
    if (a == NETWORK && !(v & 1)) ++handshakes;
    if (a == CSID + 0x10) { if (v & 1 && !hangs) resetDone = true; if (v & 2 && (!hangs || depth == Strong)) resetDone = true, hangs = false; flowing = false; }
    if (a == CSID + 0x14) resetDone = false;
    if (a == CSID + 0x94) done = false;
    if (a == VFE + 0x404 && (!givens || given[(givens - 1) & 0xffff] != v << 8)) given[givens++ & 0xffff] = v << 8;      // the same once more is no new one
    if (a == CSID + 0x18) flowing = true;
    if ((a == CSID + 0x500 || a == VFE + 0x400) && !v) flowing = false;
    if (had && !domain()) {
        ++cuts;
        if (hangs && depth != Power) die("power cut under a transfer", 0);
        if (*reg(NETWORK) & 1) die("power cut with the network open", 0);
        if (flowing) die("power cut while pictures come", 0);
        for (int i = 0; i < used; ++i) if (regs[i].at >= 0xac00000 && regs[i].at < CC) regs[i].v = 0;
        hangs = flowing = false;
    }
    drain();
}
#ifndef DRIVER
static int fake(int fd, unsigned long what, void *arg)
{
    (void)fd; (void)what;
    struct tb321fu_camera_run *run = arg;
    struct tb321fu_camera_step *s = (void *)(uintptr_t)run->steps;
    run->error = 0;
    for (run->done = 0; run->done < run->count; ++run->done, ++s) switch (s->code) {
        case Tb321fuCameraRead: s->result = look(s->address); break;
        case Tb321fuCameraWrite: put32(s->address, s->value); break;
        case Tb321fuCameraUpdate: { const uint32_t v = *reg(s->address); reach(s->address); put32(s->address, (v & ~s->mask) | (s->value & s->mask)); break; }
        case Tb321fuCameraPoll: {
            const uint32_t v = look(s->address);
            // Commands and roots of clocks answer at once; everything the model knows must really be so.
            const bool known = s->address == NETWORK + 4 || s->address == CSID + 0x7c || s->address == CC + 0x132c0 || isGate(s->address);
            if (known && (v & s->mask) != s->value) { clockMs += s->result; s->result = v; run->error = ETIMEDOUT; return 0; }
            s->result = s->value; break; }
        case Tb321fuCameraWait: clockMs += s->value / 1000.0; break;
        case Tb321fuCameraMemory: if (s->value > (uint32_t)room * size + size / 2 && room < Slots) { run->error = ENOMEM; return 0; } s->result = 0x100000; break;
        case Tb321fuCameraLevel: s->result = 1; break;
        default: break;
    }
    return 0;
}
#endif
static void check(const char *what, bool ok) { printf("%-86s %s%s\n", what, ok && !fatal ? "right" : "WRONG ", fatal ? why : ""); bad += !ok || fatal; fatal = 0; }
static void restart(void) { nextShot = clockMs; memset(regs, 0, sizeof regs); *reg(GCC + 0x26004) = *reg(GCC + 0x26028) = 1; givens = queueLong = 0; black = false; room = Slots; *reg(CC + 0x132bc) = 1; hangs = flowing = resetDone = quiet = false; stuck = false; depth = Fine; cuts = handshakes = 0; sensor = NULL; lensOff = (struct timespec){0}; }
static void closed(void) { clocks(); *reg(NETWORK) = 0; for (int i = 0; i < 3; ++i) *reg(CC + kNetworkGates[i]) = 0; }      // as a tool of tests/camera left it
static void hung(int how) { closed(); depth = how; hangs = true; cuts = 0; }
static bool allOff(void)                           // as after a start of the tablet, and what must stay on is on
{
    for (int i = 0; i < used; ++i) if (isGate(regs[i].at) && regs[i].v & 1) { snprintf(why, sizeof why, "gate %llx is on", regs[i].at); printf("  %s\n", why); return false; }
    static const uint32_t roots[] = {0x10034, 0x10018, 0x1325c, 0x131a4, 0x131cc, 0x131e8, 0x1104c, 0x15104, 0x15144, 0x15184, 0x13000, 0x13028};
    for (int i = 0; i < 12; ++i) if (*reg(CC + roots[i] + 4) & 0x700 || *reg(CC + roots[i]) & 2) { snprintf(why, sizeof why, "root %x still on the source", roots[i]); printf("  %s\n", why); return false; }
    return !domain() && !(*reg(CC) & 5) && !*reg(CC + 4) && !(*reg(GCC + 0x26010) & 1) && !(*reg(GCC + 0x2601c) & 1) && !*reg(TLMM + 126 * 0x1000 + 4) && *reg(GCC + 0x26004) & 1 && *reg(GCC + 0x26028) & 1;
}
static bool works(int camera)
{
    uint32_t number = 0;
    if (camera_start(camera, "state.txt", (struct light){1000, 2})) return false;
    const bool ok = camera_next(&number, 400) && number == 1 && camera_next(&number, 400) && number == 2;
    camera_stop();
    return ok;
}
#ifndef DRIVER
int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    FILE *f = fopen("state.txt", "w"); fprintf(f, "[front]\n100 0 0\n[front on]\n100 1 0\n[rear]\n100 0 0\n[rear on]\n100 1 0\n"); fclose(f);
    for (int c = 0; c < 2; ++c) {
        printf("%s\n", kModes[c].name);
        restart(); check("after a start of the tablet", works(c) && !cuts);
        const int before = handshakes; check("again: clocks and network left as they are", works(c) && works(!c) && handshakes == before && !cuts);
        restart(); quiet = true; check("a network that does not answer its handshake", works(c) && works(c) && !cuts);
        restart(); closed(); check("clocks on, network closed (after focus.py): right at the first try", works(c) && !cuts);
        restart(); clocks(); *reg(CC + 0x132bc) |= 1; *reg(NETWORK) = 0; check("clock source on, power off", works(c));
        restart(); clocks(); *reg(CC + 0x13274) = 0; *reg(CC + 0x10018 + 4) = 0; check("a gate off, a clock at another speed", works(c) && *reg(CC + 0x1001c) == 0x203);
        restart(); hung(Drains); check("receiver hangs, its transfer ends when the network opens", works(c) && !cuts);
        restart(); hung(Strong); check("receiver hangs, the stronger reset ends it", works(c) && !cuts);
        restart(); hung(Power); *reg(NETWORK) = 1; quiet = false;
        const double t = clockMs; check("receiver hangs, network never at rest: no pictures, but the power is not cut", !works(c) && !cuts); printf("  (gave up after %.1f s)\n", (clockMs - t) / 1000);
        depth = Drains; check("and as soon as it comes to rest, the next start works", works(c));
        restart(); works(c); stuck = true; check("told to switch the camera's part off and on: does, and works", works(c) && cuts == 1 && !stuck);
        restart(); quiet = true; works(c); stuck = true; check("the same with a network that does not answer", works(c) && cuts == 1);
        // pictures stop while it runs
        restart(); camera_start(c, "state.txt", (struct light){1000, 2}); uint32_t n; camera_next(&n, 400); camera_next(&n, 400); hangs = true; depth = Never;
        for (int i = 0; i < 6; ++i) camera_next(&n, 400);
        camera_stop(); depth = Drains; check("pictures stop while it runs: the next start switches off and on", stuck && works(c) && cuts == 1 && !stuck);
        restart(); camera_start(c, "state.txt", (struct light){1000, 2}); sensor = NULL; camera_rescue(c, "state.txt"); check("killed while it ran, put away by the next program", works(c) && !cuts);
        restart(); camera_start(c, "state.txt", (struct light){1000, 2}); sensor = NULL; check("killed while it ran, not put away", works(!c) && !cuts);
        setenv("FRESH", "1", 1); restart(); check("FRESH=1", works(c) && cuts == 1); unsetenv("FRESH");
    }
    printf("which picture is handed out\n");
    for (int c = 0; c < 2; ++c) for (int have = Slots; have >= 2; --have) for (int behind = 0; behind < have; ++behind) {
        restart(); room = have; queueLong = behind;
        uint32_t n; int stale = 0, wrong = 0, told = 0;
        const bool on = !camera_start(c, "state.txt", (struct light){1000, 2});
        camera_next(&n, 400);
        for (int i = 0; i < 60 && on; ++i) {
            if (i % 7 == 3) clockMs += 20;         // the program needs long now and then, or misses one or two altogether
            if (i % 13 == 5) clockMs += 60;
            const uint8_t *raw = camera_next(&n, 400);
            uint32_t v = 0; if (raw) memcpy(&v, raw, 4);
            int b; camera_slot(&b); told += b == behind; stale += v < shots; wrong += !raw || v > shots;
        }
        camera_stop();
        char name[90]; snprintf(name, sizeof name, "%s, %d slots, writer %d behind: always the newest", kModes[c].name, have, behind);
        check(name, on && !stale && !wrong && slots == have && told > 40);
    }
    restart(); black = true; check("pictures without any noise: as before, no stop", works(1) && works(0));
    printf("all of it off\n");
    for (int c = 0; c < 2; ++c) {
        restart(); check("never used: nothing is written", !camera_off() && !*reg(TLMM + 126 * 0x1000));
        restart(); check("after a use everything is off, once more is fine, and the next start works", works(c) && !camera_off() && allOff() && !camera_off() && works(!c) && !camera_off() && allOff() && cuts == 2);
        restart(); quiet = true; check("the same with a network that does not answer", works(c) && !camera_off() && allOff() && works(c));
        restart(); hung(Drains); *reg(NETWORK) = 1; check("a transfer that ends later: off", !camera_off() && allOff());
        restart(); hung(Power); check("one that never ends: the power stays, and it says so", camera_off() && !cuts && domain());
        restart(); camera_start(c, "state.txt", (struct light){1000, 2}); check("not while a camera runs", camera_off() && domain()); camera_stop();
        camera_off(); double cold = clockMs; works(c); cold = clockMs - cold; double hot = clockMs; works(c); hot = clockMs - hot;
        printf("  (from all off a start takes %.1f ms longer)\n", cold - hot);
        quiet = true; camera_off(); cold = clockMs; works(c); cold = clockMs - cold; printf("  (%.1f ms if the network does not answer)\n", cold - hot);
    }
    unlink("state.txt");
    return printf("%s\n", bad ? "WRONG" : "all right"), bad != 0;
}
#endif
