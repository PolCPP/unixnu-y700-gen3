// SPDX-License-Identifier: GPL-2.0-only
// motor - ../camera.c with a made-up control bus: supply chip, sensors, a lens motor and a calibration memory. Who is spoken to, with what, in what order;
// is the lens always let down before its supply goes? All values of the motor here are invented.
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
static int fake(int fd, unsigned long what, void *arg);
static double clockMs;
static int fakeTime(clockid_t c, struct timespec *t) { (void)c; const double ms = clockMs + 1e6; t->tv_sec = (time_t)(ms / 1000); t->tv_nsec = (long)((ms - (double)t->tv_sec * 1000) * 1e6); return 0; }
#define ioctl fake
#define open(...) 7
#define close(n) ((void)(n))
#define usleep(n) ((void)(clockMs += (n) / 1000.0))
#define clock_gettime fakeTime
#define pread(fd, to, n, at) ((void)(at), memset(to, 0, n), (ssize_t)(n))
#include "../camera.c"
#undef open
static struct { uint64_t at; uint32_t v; } regs[4096];
static int used;
static uint32_t *reg(uint64_t a) { for (int i = 0; i < used; ++i) if (regs[i].at == a) return &regs[i].v; regs[used].at = a; return &regs[used++].v; }
// ---- the chips ----
enum { Direct, Resting, First, Resets, Deaf };       // with its supply it: drives at 512 at once / rests until register 41 / rests until a position comes / as Resting, and 40 resets it / as Resting, deaf for positions until then
static struct { uint8_t mem[256]; int pointer, position, kind; bool drives, powered, mute; double since, off; } motor;
static uint8_t supplies[256]; static int supplyPointer, sensorPointer;
static struct talk { int bus, line, address, k; bool read; uint8_t b[12]; double at; } talks[20000];
static int talked, refuseReg = -1, memoryTouched, dropped, longest, tooSoon, tooEarly;
static bool transfer(int bus, int line, int address, bool read, uint8_t *b, int k)
{
    if (talked == 20000) abort();
    struct talk *t = &talks[talked++];
    *t = (struct talk){bus, line, address, k, read, {0}, clockMs};
    if (!read) memcpy(t->b, b, (size_t)k);
    if (address >= 0x50 && address <= 0x5f) { ++memoryTouched; return true; }
    if (bus == 1 && line == 0 && address == 0x2f) {
        if (read) { for (int i = 0; i < k; ++i) b[i] = supplies[(supplyPointer + i) & 255]; return true; }
        supplyPointer = b[0];
        if (k > 1) supplies[b[0]] = b[1];
        const bool on = supplies[0xe] >> 4 & 1;                                   // output 5
        if (on && !motor.powered) { if (motor.off && clockMs - motor.off < 100) ++tooSoon; const uint8_t id = motor.mem[0]; memset(motor.mem, 0, 256); motor.mem[0] = id; motor.mem[0x33] = 2; motor.since = clockMs; motor.drives = motor.kind == Direct; motor.position = motor.drives ? 512 : 0; }
        if (!on && motor.powered) { dropped = motor.position > dropped ? motor.position : dropped; motor.position = 0; motor.off = clockMs; }
        motor.powered = on;
        return true;
    }
    if (address == (bus ? 0x36 : 0x11) && line == 0) {
        if (read) { const int id = bus ? 0xd154 : 0x13a0; b[0] = (uint8_t)(id >> 8); if (k > 1) b[1] = (uint8_t)id; return true; }
        sensorPointer = b[0] << 8 | b[1];
        return k < 3 || sensorPointer != refuseReg;
    }
    if (bus == 0 && line == 0 && address == 0x0c && motor.powered && !motor.mute) {
        if (clockMs - motor.since < 10) ++tooEarly;
        if (read) { for (int i = 0; i < k; ++i) b[i] = motor.mem[(motor.pointer + i) & 255]; return true; }
        motor.pointer = b[0];
        if (k > 1 && b[0] == 0x33 && motor.kind == Deaf && !motor.drives) return true;
        for (int i = 1; i < k; ++i) motor.mem[(b[0] + i - 1) & 255] = b[i];
        if (k > 1 && b[0] == 0x40 && motor.kind == Resets) motor.mem[0x33] = 2, motor.mem[0x34] = 0;
        if (k > 1 && (b[0] == 0x41 || (b[0] == 0x33 && motor.kind == First))) motor.drives = true;
        if (k > 1 && motor.drives) { const int p = motor.mem[0x33] << 8 | motor.mem[0x34], way = abs(p - motor.position); longest = way > longest ? way : longest; motor.position = p; }
        return true;
    }
    return false;
}
// ---- the control bus ----
static uint32_t words[2][4][16]; static int have[2][4]; static uint32_t status[2], fifo[2][2][4]; static int filled[2][2], taken[2][2];
static uint32_t readReg(uint64_t a)
{
    if (a >= CC + 0x13000 && a < CC + 0x16000) { const uint32_t v = *reg(a); return (v & 0x7fffffff) | (v & 1 ? 0 : 0x80000000); }
    if (a >= 0xac15000 && a < 0xac17000) {
        const int n = (int)(a - 0xac15000) >> 12, r = a & 0xfff, m = r >= 0x200 && r < 0x300;
        if (r == 0xc0c) return status[n];
        if ((r & 0xeff) == 0x01c || r == 0x11c || r == 0x21c) return (uint32_t)(filled[n][m] - taken[n][m]);
        if (r == 0x118 || r == 0x218) return fifo[n][m][taken[n][m]++ & 3];
    }
    if (a == CSID + 0x8c) return 1;                // a picture is there
    return *reg(a);
}
static void writeReg(uint64_t a, uint32_t v)
{
    *reg(a) = v;
    if (a < 0xac15000 || a >= 0xac17000) return;
    const int n = (int)(a - 0xac15000) >> 12, r = a & 0xfff;
    if (r >= 0x300 && r < 0x700 && (r & 0xff) == 0x10) { const int q = (r - 0x300) >> 8; if (have[n][q] < 16) words[n][q][have[n][q]++] = v; }
    if (r == 8) for (int q = 0; q < 4; ++q) if (v & 1u << q && have[n][q]) {
        const int m = q >> 1, address = (int)(words[n][q][0] >> 4);
        uint8_t b[16] = {0};
        bool ok;
        if (q & 1) {
            const int k = (int)(words[n][q][1] >> 4);
            ok = transfer(n, m, address, true, b + 1, k);
            memcpy(fifo[n][m], b, 16); filled[n][m] = (k + 4) / 4; taken[n][m] = 0;
        } else { uint8_t raw[60]; memcpy(raw, &words[n][q][1], 60); ok = transfer(n, m, address, false, raw + 1, raw[0] >> 4); }
        have[n][q] = 0; clockMs += 0.1;
        status[n] = ok ? 0x111u << 12 * m : m ? 0x2000 : 2;
    }
}
static int fake(int fd, unsigned long what, void *arg)
{
    (void)fd; (void)what;
    struct tb321fu_camera_run *run = arg;
    struct tb321fu_camera_step *s = (void *)(uintptr_t)run->steps;
    run->error = 0;
    for (run->done = 0; run->done < run->count; ++run->done, ++s) switch (s->code) {
        case Tb321fuCameraRead: s->result = readReg(s->address); break;
        case Tb321fuCameraWrite: writeReg(s->address, s->value); break;
        case Tb321fuCameraUpdate: writeReg(s->address, (*reg(s->address) & ~s->mask) | (s->value & s->mask)); break;
        case Tb321fuCameraPoll: s->result = s->value; break;
        case Tb321fuCameraWait: clockMs += s->value / 1000.0; break;
        case Tb321fuCameraMemory: s->result = 0x100000; break;
        case Tb321fuCameraLevel: s->result = 1; break;
        default: break;
    }
    return 0;
}
// ---- tests ----
static int bad;
static void check(const char *what, bool ok) { printf("%-72s %s\n", what, ok ? "right" : "WRONG"); bad += !ok; }
static void begin(void) { talked = memoryTouched = dropped = longest = tooSoon = tooEarly = 0; refuseReg = -1; motor.mute = false; }
static int orders(void) { int n = 0; for (int i = 0; i < talked; ++i) n += talks[i].address == 0x0c && !talks[i].read && talks[i].k > 1; return n; }        // values, not only a register's number
static bool strangers(void) { for (int i = 0; i < talked; ++i) if (talks[i].address != 0x2f && talks[i].address != 0x11 && talks[i].address != 0x0c) return true; return false; }
static const char *settingsWith(const char *lens)
{
    static const char name[] = "motor.txt";
    FILE *f = fopen(name, "w");
    fprintf(f, "[front]\n100 0 0\n[front on]\n100 1 0\n[rear]\n100 0 0\n200 1 0\n[rear on]\n100 1 0\n300 1 0\n%s", lens);
    fclose(f);
    return name;
}
#define GOOD "[rear lens]\naddress c\nidentity 0 5a\nposition 33\nwrite 40 11 1000\nwrite 41 22 0\nrange 100 500\n"
int main(void)
{
    static const struct light first = {1000, 2};
    motor.kind = Resting;
    motor.mem[0] = 0x5a;
    begin(); int e = camera_start(1, settingsWith(""), first); camera_stop();
    check("no lens part: the motor is not spoken to", !e && !strangers() && !orders());

    begin(); e = camera_start(1, settingsWith(GOOD), first);
    check("right after a stop without the lens: its supply was off for 0.1 s", !tooSoon);
    int i = 0, k = 0; struct talk seen[8];
    for (; i < talked && k < 8; ++i) if (talks[i].address == 0x0c) seen[k++] = talks[i];
    check("start: the identity is read before anything is written", !e && !seen[0].read && seen[0].k == 1 && seen[0].b[0] == 0 && seen[1].read);
    struct talk order[4]; int orderly = 0;
    for (i = 0; i < talked && orderly < 4; ++i) if (talks[i].address == 0x0c && !talks[i].read && talks[i].k > 1) order[orderly++] = talks[i];
    check("then position 0, before anything can switch it on", order[0].k == 3 && order[0].b[0] == 0x33 && !order[0].b[1] && !order[0].b[2]);
    check("then the start sequence, in order", order[1].k == 2 && order[1].b[0] == 0x40 && order[1].b[1] == 0x11 && order[2].b[0] == 0x41 && order[2].b[1] == 0x22 && order[2].at - order[1].at >= 1);
    check("then slowly to its first place, the middle", motor.position == 300 && camera_lens() && camera_lens()->home == 300 && longest <= 16);
    longest = 0; camera_focus(500); check("a long way goes in steps", motor.position == 500 && longest <= 64);
    camera_focus(2000); check("not beyond the range", motor.position == 500);
    longest = 0; const double t = clockMs; camera_stop();
    check("stop: down to 0 in small steps before the supply goes", !motor.powered && !dropped && longest <= 16 && !motor.position);
    printf("  (stop took %.0f ms)\n", clockMs - t);
    check("nobody else was spoken to, the memory least of all", !strangers() && !memoryTouched);
    tooSoon = tooEarly = 0;
    camera_start(1, "motor.txt", first); camera_stop();
    check("at once again: its supply was off for a tenth of a second", !tooSoon);

    check("and 10 ms passed between its supply and the first word to it", !tooEarly);
    printf("  (supply back too soon %d times, spoken to too early %d times)\n", tooSoon, tooEarly);

    begin(); motor.mem[0] = 0x5b; e = camera_start(1, "motor.txt", first); camera_focus(400);
    check("another motor: camera works, nothing written to it", !e && !orders() && !camera_lens()); camera_stop(); motor.mem[0] = 0x5a;
    begin(); motor.mute = true; e = camera_start(1, "motor.txt", first); check("no answer: the same", !e && !orders() && !camera_lens()); camera_stop();
    static const char *const kWrong[] = {"50", "58", "57", "11", "2f", "3", "80"};
    bool fine = true;
    for (int w = 0; w < 7; ++w) {
        char part[200]; snprintf(part, sizeof part, "[rear lens]\naddress %s\nidentity 0 5a\nposition 33\nwrite 40 11 0\nrange 100 500\n", kWrong[w]);
        begin(); e = camera_start(1, settingsWith(part), first); camera_focus(400); fine &= !e && !camera_lens() && !memoryTouched && !strangers() && !orders(); camera_stop(); fine &= !memoryTouched;
    }
    check("addresses of other chips and memories in the settings are refused", fine);
    begin(); e = camera_start(1, settingsWith("[rear lens]\naddress c\nposition 33\nwrite 40 11 0\nrange 100 500\n"), first);
    check("without an identity in the settings: not used", !e && !camera_lens() && !orders()); camera_stop();
    begin(); camera_start(1, settingsWith(GOOD "focus off\n"), first); check("focus off: not touched", !camera_lens() && !orders()); camera_stop();
    begin(); camera_start(1, settingsWith(GOOD "focus 222\n"), first); check("focus 222: there it stands", camera_lens() && camera_lens()->fixed == 222 && motor.position == 222); camera_stop();
    check("and is let down as well", !dropped && !motor.powered);
    begin(); camera_start(1, settingsWith(GOOD "far 200 10\nnear 520 0.08\n"), first);
    check("with the calibration: range and 50 cm from it", camera_lens() && camera_lens()->low == 168 && camera_lens()->high == 500 && camera_lens()->home == 249); camera_stop();
    static const struct { const char *what, *line; int kind, most; } kWake[] = {
        {"wakes at 512, rests until it is switched on: never a jump", "", Resting, 16}, {"wakes at 512, rests until the first position: never a jump", "", First, 16},
        {"the same, and the start sequence resets it to 512: never a jump", "", Resets, 16}, {"drives at 512 at once, \"awake\" in the settings: down in steps", "awake\n", Direct, 16},
        {"drives at 512 at once, settings do not know: one jump, then in steps", "", Direct, 512}, {"deaf until switched on: one jump, then from where it really is", "", Deaf, 512}};
    for (int w = 0; w < 6; ++w) {
        char part[400]; snprintf(part, sizeof part, GOOD "far 240 10\nnear 500 0.08\nrange 100 600\n%s", kWake[w].line);
        begin(); motor.kind = kWake[w].kind; e = camera_start(1, settingsWith(part), first);
        const int most = longest; longest = 0;
        bool right = !e && most <= kWake[w].most && motor.position == 280 && camera_lens() && camera_lens()->home == 280 && camera_lens()->low == 214 && camera_lens()->high == 526;
        camera_stop(); right &= !dropped && longest <= 16 && !motor.powered && !memoryTouched && !strangers();
        printf("  (longest way at the start %d)\n", most); check(kWake[w].what, right);
    }
    motor.kind = Resting;
    begin(); settingsWith(GOOD); refuseReg = 0x300; motor.position = 0;
    e = camera_start(1, "motor.txt", first); check("a start that fails late: let down each time", e && !dropped && !motor.powered && orders() > 40);
    begin(); camera_start(1, "motor.txt", first); camera_focus(480); motor.mute = true; camera_stop(); check("the motor dies on the way: the camera still goes off", !motor.powered); motor.position = 0;
    begin(); camera_start(1, "motor.txt", first); camera_focus(480);
    sensor = NULL; lensAt = -1; longest = 0; talked = 0;                          // as after a kill: a new program knows nothing
    camera_rescue(1, "motor.txt"); check("left on by a killed program: found at its place and let down", !motor.powered && !dropped && longest <= 16 && orders() == 30);
    begin(); e = camera_start(0, "motor.txt", first); camera_focus(400); camera_stop();
    fine = !e; for (i = 0; i < talked; ++i) fine &= talks[i].bus == 1; check("the front camera: nothing on the other bus at all", fine);
    unlink("motor.txt");
    return printf("%s\n", bad ? "WRONG" : "all right"), bad != 0;
}
