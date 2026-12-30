// SPDX-License-Identifier: GPL-2.0-only
#include "camera.h"
#include "../../package/camera/Tb321fuCamera.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#define CC 0xade0000ull
#define GCC 0x100000ull
#define TLMM 0xf100000ull
#define CSID 0xaccb000ull
#define VFE 0xaccc000ull
enum { XO = 0, Slots = 4, Pad = 4096 };

// ---- steps ----
static int device = -1, failed;
static struct tb321fu_camera_step list[512];
static unsigned count;
static uint32_t *add(struct tb321fu_camera_step s) { if (count == 512) abort(); list[count] = s; return &list[count++].result; }
static uint32_t *r(uint64_t a) { return add((struct tb321fu_camera_step){.code = Tb321fuCameraRead, .address = a}); }
static void w(uint64_t a, uint32_t v) { add((struct tb321fu_camera_step){.code = Tb321fuCameraWrite, .address = a, .value = v}); }
static void u(uint64_t a, uint32_t mask, uint32_t v) { add((struct tb321fu_camera_step){.code = Tb321fuCameraUpdate, .address = a, .mask = mask, .value = v}); }
static void p(uint64_t a, uint32_t mask, uint32_t v, uint32_t ms) { add((struct tb321fu_camera_step){.code = Tb321fuCameraPoll, .address = a, .mask = mask, .value = v, .result = ms}); }
static void d(uint32_t us) { add((struct tb321fu_camera_step){.code = Tb321fuCameraWait, .value = us}); }
static void s(const char *name, uint32_t at, uint32_t v)
{
    struct tb321fu_camera_step x = {.code = Tb321fuCameraSupply, .mask = at, .value = v};
    strncpy(x.name, name, 8);
    add(x);
}
static uint32_t *l(const char *name, uint32_t v)
{
    struct tb321fu_camera_step x = {.code = Tb321fuCameraLevel, .value = v};
    strncpy(x.name, name, 8);
    return add(x);
}
static int go(const char *what)                    // what: NULL when a failure is fine
{
    struct tb321fu_camera_run run = {(uint64_t)(uintptr_t)list, count, 0, 0, 0};
    const int bad = ioctl(device, TB321FU_CAMERA_RUN, &run) ? errno : run.error;
    if (bad && what) {
        fprintf(stderr, "camera: %s: step %u of %u (%llx) failed: %d, %x\n", what, run.done, count, list[run.done].address, bad, list[run.done].result);
        failed = bad;
    }
    count = 0;
    return bad;
}
static uint32_t one(uint64_t a) { const uint32_t *x = r(a); return go("read") ? 0 : *x; }

// ---- clocks ----
static void on(uint64_t reg, bool wait) { u(reg, 1, 1); if (wait) p(reg, 0x80000000, 0, 5); }
static void rcg(uint32_t cmd, uint32_t source, uint32_t div2)
{
    u(CC + cmd, 2, 2); p(CC + cmd, 0x80000000, 0, 5); u(CC + cmd + 4, 0x10371f, source << 8 | div2); u(CC + cmd, 1, 1); p(CC + cmd, 1, 0, 5); u(CC + cmd, 2, 0);
}
static int clocks(void)
{
    const uint32_t *a = l("mxc.lvl", 256), *b = l("mmcx.lvl", 256);
    if (go("levels")) return -1;
    const uint32_t mxc = *a, mmcx = *b;
    s("mxc.lvl", 0, mxc); s("mmcx.lvl", 0, mmcx); s("MM1", 0, 1u << 30 | 1 << 29 | 1); s("MM0", 0, 1u << 30 | 1 << 29 | 1);
    if (go("votes")) return -1;
    on(GCC + 0x26004, false); on(GCC + 0x26028, false);
    if (go("global clocks")) return -1;
    if ((one(CC) & 5) == 5 && !(one(CC + 0x132bc) & 1)) return 0;         // already up: never touched while the buses run from it
    static const uint32_t pll[][2] = {{0x10, 0x3e | 0x44 << 16 | 0x44u << 24}, {0x14, 0x8000}, {0x20, 0x20485699}, {0x24, 0x00182261}, {0x28, 0x82aa299c},
                                      {0x18, 0x8400}, {0x1c, 5}, {0x30, 3}, {0x34, 0x9000}, {0x38, 0x34}};
    for (unsigned i = 0; i < sizeof pll / sizeof *pll; ++i) w(CC + pll[i][0], pll[i][1]);
    u(CC, 1, 0); w(CC + 4, 0); u(CC, 4, 4);
    on(CC + 0x132ec, false); on(CC + 0x13308, false); on(CC + 0x13314, false);
    w(CC + 4, 1); p(CC, 0x80000000, 0x80000000, 5); u(CC + 0x18, 7, 7); u(CC, 1, 1);
    if (go("pll")) return -1;
    u(CC + 0x132bc, 0xfff006, 2 << 20 | 2 << 16 | 0xf << 12); u(CC + 0x132bc, 1, 0); p(CC + 0x132c0, 1 << 16, 1 << 16, 10); d(5); u(CC + 0x132bc, 1 << 11, 1 << 11);
    if (go("camera domain")) return -1;
    on(GCC + 0x26010, false); on(GCC + 0x2601c, false);
    rcg(0x132d4, XO, 1); rcg(0x10034, 2, 14); rcg(0x10018, 2, 3); rcg(0x1325c, 2, 3);
    on(CC + 0x132d0, false);
    static const uint32_t bus[] = {0x13220, 0x1322c, 0x13274, 0x13290, 0x13294};
    for (unsigned i = 0; i < sizeof bus / sizeof *bus; ++i) on(CC + bus[i], true);
    if (go("buses")) return -1;
    rcg(0x131a4, 1, 5); on(CC + 0x131bc, true); on(CC + 0x131c8, true); on(CC + 0x13284, true);      // the memory network needs them for its handshake
    if (go("network clocks")) return -1;
    w(0xac1305c, 0); d(100); w(0xac1305c, 1); p(0xac13060, 1, 1, 1000);   // the answer often does not come and the pictures do
    if (go(NULL) && getenv("TALK")) fprintf(stderr, "camera: the memory network did not answer the handshake\n");
    return 0;
}

// ---- pins and the control bus ----
static void pin(int n, int function, int pull, int drive, int out)
{
    w(TLMM + n * 0x1000, pull | function << 2 | drive << 6 | (function == 0 && out >= 0 ? 0x200 : 0));
    if (out >= 0) w(TLMM + n * 0x1000 + 4, out << 1);
}
static uint64_t bus(int n) { return 0xac15000 + n * 0x1000; }
static int busUp(int n)
{
    const uint64_t a = bus(n);
    static const uint32_t rate[2] = {0x131cc, 0x131e8}, gate[2] = {0x131e4, 0x13200};
    if (n) { s("ldob10", 0, 1800); s("ldob10", 4, 1); pin(117, 1, 3, 0, -1); pin(118, 1, 3, 0, -1); }
    else for (int i = 113; i <= 116; ++i) pin(i, 1, 3, 0, -1);
    d(1000); rcg(rate[n], 2, 31); on(CC + gate[n], true);
    w(a + 0xc04, 0x7fffffff & (0x18000ee6 | 0x60ee6000 | 0x07111111)); w(a + 4, 0x0f73f3f7);
    p(a + 0xc0c, 1 << 24, 1 << 24, 100); w(a + 0xc08, 1 << 24); w(a + 0xc00, 1);
    for (int m = 0; m < 2; ++m) {
        const uint64_t t = a + 0x100 * m;
        w(t + 0x100, 38 << 16 | 56); w(t + 0x104, 40 << 16 | 40); w(t + 0x108, 22 << 16 | 35); w(t + 0x10c, 62); w(t + 0x110, 1 << 8 | 6 << 4 | 3);
    }
    return go("control bus");
}
static int queue(int n, int m, int q, const uint32_t *words, int k)
{
    const uint64_t a = bus(n), at = a + 0x300 + 0x200 * m + 0x100 * q;
    for (int i = 0; i < k; ++i) w(at + 0x10, words[i]);
    const uint32_t *level = r(at + 4);
    if (go("control bus queue")) return EIO;
    const uint32_t done = 0x111u << 12 * m, bad = m ? 0x60ee6000 : 0x18000ee6;
    uint32_t st = 0;
    w(at, *level); w(a + 8, 1 << (m * 2 + q)); d(100);
    const uint32_t *now = r(a + 0xc0c);
    for (int i = 0; i < 60; ++i) {
        if (go("control bus")) return EIO;
        st = *now;
        if (st & (done | bad)) break;
        d(200); now = r(a + 0xc0c);
    }
    w(a + 0xc08, st); w(a + 0xc00, 1); go(NULL);
    if (!(st & bad) && st & done) return 0;
    w(a + 0x34, 1 << m); d(2000); w(a + 4, m ? 0x3f001 : 0x3f1); w(a + 0xc08, 0xffffffff); w(a + 0xc00, 1); go(NULL);
    return ENXIO;
}
static int put(int n, int m, int address, const uint8_t *bytes, int k)
{
    uint8_t raw[12] = {(uint8_t)(9 | k << 4)};
    uint32_t words[6] = {1u | (uint32_t)address << 4};
    memcpy(raw + 1, bytes, (size_t)k);
    const int more = (k + 4) / 4;
    memcpy(words + 1, raw, (size_t)more * 4);
    words[1 + more] = 8 | 1 << 8;
    return queue(n, m, 0, words, more + 2);
}
static int get(int n, int m, int address, const uint8_t *reg, int k, uint8_t *out, int bytes)
{
    const uint32_t words[2] = {1u | (uint32_t)address << 4, 10u | (uint32_t)bytes << 4};
    const uint64_t a = bus(n) + 0x100 * m;
    if (put(n, m, address, reg, k) || queue(n, m, 1, words, 2)) return ENXIO;
    uint8_t raw[16] = {0};
    const uint32_t have = one(a + 0x11c);
    for (uint32_t i = 0; i < have; ++i) { const uint32_t v = one(a + 0x118); if (i < 4) memcpy(raw + 4 * i, &v, 4); }
    memcpy(out, raw + 1, (size_t)bytes);
    return 0;
}

// ---- the cameras ----
static const uint16_t kPhy[][3] = {                 // csiphy 2.2.0, four lanes: register, value (0x100: the settle count), pause in us
    {0xe94,0,0},{0xea0,0,0},{0xe90,0xf,0},{0xe98,8,0},{0xe94,7,209},{0xe30,0,0},{0xe28,4,0},{0xe00,0x80,0},{0xe0c,0xff,0},{0xe38,0x1f,0},{0xe2c,1,0},{0xe34,0xf,0},
    {0xe1c,0xa,0},{0xe14,0x60,0},{0xe3c,0xb8,0},{0xe04,0xc,0},{0xe20,0,0},{0xe08,0x100,0},{0xe10,0x52,0}};
static const uint16_t kLane[][3] = {
    {0x94,0,0},{0xa0,0,0},{0x90,0xf,0},{0x98,8,0},{0x94,7,209},{0x30,0,0},{0x00,0x8e,0},{0x38,0xfe,0},{0x2c,1,0},{0x34,0xf,0},{0x1c,0xa,0},{0x14,0x60,0},
    {0x3c,0xb8,0},{0x04,0xc,0},{0x20,0,0},{0x08,0x100,0},{0x10,0x52,0}};
static const struct sensor {
    int bus, line, address, ident, value, reset, clock, clockPin, phy, lanes;
    uint32_t link;
    struct { int ldo, ms; } up[4];
    struct { int level, ms; } pulse[3];
} kSensors[] = {
    {1, 0, 0x36, 0x3107, 0xd154, 109, 0x15054, 103, 5, 4, 364800000, {{7, 1}, {2, 1}, {3, 2}}, {{1, 5}}},
    {0, 0, 0x11, 0x03f0, 0x13a0, 11, 0x15000, 100, 3, 4, 302400000, {{5, 5}, {7, 1}, {1, 1}, {4, 1}}, {{1, 1}}},
};
// The rear sensor's longest exposure. How many lines a picture has with its pauses stands in the maker's list, registers 340 and 341, and is left
// out here. 2400, what the program starts with, is short enough; build with -DREAR_LINES=(that number - 16) for more light in dark rooms.
#ifndef REAR_LINES
#define REAR_LINES 2400
#endif
static const struct mode kModes[] = {
    {"front", 1632, 1224, 2048, 0, 4984, 32, 0.35f, {1.50f, -0.38f, -0.12f, -0.24f, 1.46f, -0.22f, -0.03f, -0.47f, 1.50f}},
    // Whole lines, 16 fewer than a picture has with its pauses, gain 1 to 16: as Linux has it for the sensor's sisters gc08a3 and gc05a2.
    {"rear", 2104, 1560, 2640, 1, REAR_LINES, 16, 0, {1, 0, 0, 0, 1, 0, 0, 0, 1}},
};
enum { Cameras = sizeof kModes / sizeof *kModes };
static const uint8_t kVolts[8] = {0, 0x5a, 0x5a, 0xa2, 0xa2, 0xa2, 0xa2, 0x2c};
static const struct sensor *sensor;
static const struct mode *mode;
static uint32_t base, size;
static uint8_t *copies[3];
static int writing, copy, slots = Slots;
static uint32_t frames, late, resets;
static struct light wanted, asked;

const struct mode *camera_mode(int camera) { return &kModes[camera]; }

static int ldo(int n, bool up)
{
    uint8_t reg = 0xe, now = 0;
    if (up && put(1, 0, 0x2f, (uint8_t[]){(uint8_t)(2 + n), kVolts[n]}, 2)) return -1;
    if (get(1, 0, 0x2f, &reg, 1, &now, 1)) return -1;
    now = (uint8_t)(up ? now | 1 << (n - 1) : now & ~(1 << (n - 1)));
    return put(1, 0, 0x2f, (uint8_t[]){0xe, now}, 2);
}
static int power(bool up)
{
    pin(126, 0, 0, 0, 1); pin(sensor->reset, 0, 0, 0, 0); d(up ? 5000 : 0);   // the supply chip needs a moment after its enable pin
    go("reset held");
    if (!up) {
        u(CC + sensor->clock + 0x18, 1, 0); pin(sensor->clockPin, 0, 1, 0, -1); go("sensor clock");
        for (int i = 3; i >= 0; --i) if (sensor->up[i].ldo) { ldo(sensor->up[i].ldo, false); d(1000); go(NULL); }
        return 0;
    }
    for (int i = 0; i < 4 && sensor->up[i].ldo; ++i) {
        if (ldo(sensor->up[i].ldo, true)) { fprintf(stderr, "camera: the supply chip does not answer\n"); return -1; }
        d((uint32_t)sensor->up[i].ms * 1000); go(NULL);
    }
    for (int i = 0; i < 3 && sensor->pulse[i].ms; ++i) { pin(sensor->reset, 0, 0, 0, sensor->pulse[i].level); d((uint32_t)sensor->pulse[i].ms * 1000); }
    rcg((uint32_t)sensor->clock, XO, 1); pin(sensor->clockPin, 1, 0, 1, -1); on(CC + sensor->clock + 0x18, true); d(5000);
    return go("sensor clock");
}
static int set(int reg, int value) { return put(sensor->bus, sensor->line, sensor->address, (uint8_t[]){(uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)value}, 3); }

static void applyGalaxy(struct light x, bool live) // GalaxyCore: exposure in lines, gain in 1024ths, both high byte first; held back until all is there
{
    const int gain = (int)(x.gain * 1024);
    if (live) set(0x104, 1);
    set(0x202, x.exposure >> 8); set(0x203, x.exposure & 255); set(0x204, gain >> 8); set(0x205, gain & 255);
    if (live && set(0x104, 0)) set(0x104, 0);      // never left held: nothing would change any more
}
static void apply(struct light x, bool live)                       // SmartSens: exposure in half lines, coarse and fine gain, all taken over at once
{
    if (sensor->address == 0x11) return applyGalaxy(x, live);
    int coarse = 0, digital = 0;
    float left = x.gain;
    static const uint8_t kCoarse[] = {0, 1, 3, 7, 0xf};
    while (coarse < 4 && left >= 2) left /= 2, ++coarse;
    while (digital < 1 && left >= 2) left /= 2, ++digital;
    int fine = (int)(left * 128);
    fine = fine < 128 ? 128 : fine > 252 ? 252 : fine & ~3;
    set(0x3812, 0);
    set(0x3e00, x.exposure >> 12 & 15); set(0x3e01, x.exposure >> 4 & 255); set(0x3e02, (x.exposure & 15) << 4);
    set(0x3e09, kCoarse[coarse]); set(0x3e06, digital); set(0x3e07, fine);
    set(0x3812, 0x30);
}
void camera_light(struct light x) { wanted = x; }

static int settings(const char *file, const char *section)      // "[name]" lines, then "register value pause-in-us", hexadecimal, hexadecimal, decimal
{
    FILE *f = fopen(file, "r");
    char line[128];
    bool here = false;
    int n = 0;
    if (!f) { fprintf(stderr, "camera: %s: %s\n", file, strerror(errno)); return -1; }
    while (fgets(line, sizeof line, f)) {
        unsigned reg, value, pause;
        if (*line == '[') { here = !strncmp(line + 1, section, strlen(section)) && line[1 + strlen(section)] == ']'; continue; }
        if (!here || sscanf(line, "%x %x %u", &reg, &value, &pause) != 3) continue;
        if (set((int)reg, (int)value)) { fprintf(stderr, "camera: the sensor refuses %x\n", reg); n = -1; break; }
        if (pause) usleep(pause);
        ++n;
    }
    fclose(f);
    return n > 0 ? 0 : -1;
}

static uint32_t slot(int i) { return base + (uint32_t)i * size; }
static int receiver(void)
{
    const int phy = sensor->phy;
    const uint32_t step = (uint32_t)(phy - 1) * 0x20, a5 = 5;
    rcg(0x1104c, 1, a5); rcg(0x15104 + step, 1, a5); rcg(0x13000, 1, a5); rcg(0x13028, 1, a5);
    const uint32_t gates[] = {0x15120 + step, 0x1511c + step, 0x13050, 0x13018, 0x13024, 0x13040, 0x1304c, 0x132b8};
    for (unsigned i = 0; i < sizeof gates / sizeof *gates; ++i) on(CC + gates[i], true);
    if (go("receiver clocks")) return -1;
    s("ldoi2", 0, 880); s("ldoi2", 4, 1); s("ldoi3", 0, 1200); s("ldoi3", 4, 1); go("receiver supplies");
    const uint64_t a = 0xace4000 + phy * 0x2000, c = a + 0x1000;
    const uint32_t settle = (uint32_t)((85000 + 6 * (1000000000000ull / sensor->link / 2)) / 2500 - 6);
    w(c, 1); d(6000); w(c, 0); d(1000); w(c + 24, 2); w(c + 20, 0xd5); w(c + 24, 1); w(c + 28, 2); w(c, 0);
    for (unsigned i = 0; i < sizeof kPhy / sizeof *kPhy; ++i) { w(a + kPhy[i][0], kPhy[i][1] == 0x100 ? settle : kPhy[i][1]); if (kPhy[i][2]) d(kPhy[i][2]); }
    for (uint32_t n = 0; n < 4; ++n)
        for (unsigned i = 0; i < sizeof kLane / sizeof *kLane; ++i) { w(a + n * 0x400 + kLane[i][0], kLane[i][1] == 0x100 ? settle : kLane[i][1]); if (kLane[i][2]) d(kLane[i][2]); }
    for (int i = 11; i < 22; ++i) w(c + 4 * i, 0);
    if (go("receiver lanes")) return -1;
    w(CSID + 0x200, 0); w(CSID + 0x204, 0); w(CSID + 0x84, 1); w(CSID + 0x14, 1); w(CSID + 0x80, 1); w(CSID + 0xc, 0x11); w(CSID + 0x10, 5); p(CSID + 0x7c, 1, 1, 200);
    w(CSID + 0x84, 0xffffffff); w(CSID + 0x94, 0xffffffff); w(CSID + 0xa4, 0xffffffff); w(CSID + 0xf4, 0xffffffff); w(CSID + 0x14, 1);
    if (go("receiver reset")) return -1;
    w(CSID + 0x500, 1 << 6 | 2 << 8 | 0xf << 12 | 0x2b << 16 | 1u << 31); w(CSID + 0x510, 8); w(CSID + 0x514, 9); w(CSID + 0x580, 3); w(CSID + 0x504, 1);
    const uint64_t b = VFE + 0x200, m = b + 0x200;
    w(b + 0x20, 0xffffffff); w(b + 0x30, 1); w(b + 0x18, 0xffffffff); w(b + 0x60, 0xffffffff); w(b + 8, 0x7ffffff); w(b + 0xdc, 0);
    w(m + 8, size >> 8); w(m + 0xc, 0xffff); w(m + 0x14, 0xffff); w(m + 0x18, 0); w(m + 0x38, 0); w(m + 0x3c, 1); w(m + 0x30, 0); w(m + 0x34, 1);
    w(m + 0x60, 1); w(m + 0x64, 0xffffffff); w(m + 4, slot(0) >> 8); w(m, 1 | 1 << 16);
    w(CSID + 0x80, 0xffffffff); w(CSID + 0x90, 0xffffffff); w(CSID + 0xa0, 0xffffffff); w(CSID + 0xf0, 0xffffffff);
    w(CSID + 0x200, (uint32_t)(sensor->lanes - 1) | 0x3210 << 4 | (uint32_t)(phy + 1) << 20); w(CSID + 0x204, 1 << 6 | 1); w(CSID + 0x18, 0x00100010);
    writing = 0;
    return go("receiver");
}

// The kernel makes the picture memory once, as big as the first who asks wants it, until the next start of the tablet. So everybody asks for the
// biggest camera's; if an older program was there first, what is there is used, with fewer pictures in it.
static int memory(void)
{
    uint32_t biggest = size;
    for (int i = 0; i < Cameras; ++i) {
        const uint32_t its = (uint32_t)(kModes[i].stride * kModes[i].height + Pad - 1) & ~(uint32_t)(Pad - 1);
        if (its > biggest) biggest = its;
    }
    const uint32_t *at = add((struct tb321fu_camera_step){.code = Tb321fuCameraMemory, .value = Slots * biggest});
    slots = Slots;
    if (go(NULL))
        for (;; --slots) {
            at = add((struct tb321fu_camera_step){.code = Tb321fuCameraMemory, .value = (uint32_t)slots * size});
            if (!go(slots > 2 ? NULL : "memory")) break;
            if (slots == 2) return -1;
        }
    if (slots != Slots) fprintf(stderr, "camera: room for %d pictures only until the next start\n", slots);
    base = *at;
    return 0;
}

static int start(int camera, const char *file, struct light first)
{
    sensor = &kSensors[camera]; mode = &kModes[camera]; failed = 0; frames = late = resets = 0; copy = 0;
    size = (uint32_t)(mode->stride * mode->height + Pad - 1) & ~(uint32_t)(Pad - 1);
    if (device < 0 && (device = open("/dev/tb321fu-camera", O_RDONLY | O_CLOEXEC)) < 0) { fprintf(stderr, "camera: no device: %s\n", strerror(errno)); return -1; }
    for (int i = 0; i < 3; ++i) if (!(copies[i] = realloc(copies[i], size))) return -1;
    if (clocks() || busUp(1) || (sensor->bus == 0 && busUp(0))) return sensor = NULL, -1;
    if (power(true)) return camera_stop(), -1;
    uint8_t id[2] = {0};
    if (get(sensor->bus, sensor->line, sensor->address, (uint8_t[]){(uint8_t)(sensor->ident >> 8), (uint8_t)sensor->ident}, 2, id, 2) || (id[0] << 8 | id[1]) != sensor->value) {
        fprintf(stderr, "camera: another sensor answers: %02x%02x\n", id[0], id[1]);
        return camera_stop(), -1;
    }
    if (memory()) return camera_stop(), -1;
    char name[32];
    snprintf(name, sizeof name, "%s", mode->name);
    if (settings(file, name)) return camera_stop(), -1;
    apply(wanted = asked = first, false);
    if (receiver()) return camera_stop(), -1;
    snprintf(name, sizeof name, "%s on", mode->name);
    return settings(file, name) ? (camera_stop(), -1) : 0;
}
int camera_start(int camera, const char *file, struct light first)
{
    for (int tries = 0; tries < 4; ++tries) {              // soon after it was switched off the sensor may answer and then stop answering
        if (tries) usleep(200000);
        if (!start(camera, file, first)) return 0;
    }
    return -1;
}

const uint8_t *camera_next(uint32_t *number, int ms)
{
    struct timespec t0, t;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
        const uint32_t *path = r(CSID + 0xec), *done = r(CSID + 0x8c), *wire = r(CSID + 0x9c), *writer = r(VFE + 0x228);
        if (go("picture")) return NULL;
        const uint32_t a = *path, b = *done, c = *wire, e = *writer;
        if (a) w(CSID + 0xf4, a);
        if (b) w(CSID + 0x94, b);
        if (c) w(CSID + 0xa4, c);
        if (a | b | c) w(CSID + 0x14, 1);
        if (e) { w(VFE + 0x220, e); w(VFE + 0x230, 1); }
        const bool whole = b || (e & 2);
        const int full = writing;
        if (whole) { writing = (writing + 1) % slots; w(VFE + 0x404, slot(writing) >> 8); w(CSID + 0x18, 0x00100010); }
        else if (a & 0x10) { w(VFE + 0x404, slot(writing) >> 8); w(CSID + 0x18, 0x00100010); }   // a picture begins: without the order again the writer stops for good after one that was missed
        if (count) go("picture");
        if (whole) {
            // The writer took over the slot set at the end of the picture before this one, so what is whole now lies one slot back.
            const uint32_t at = (uint32_t)full * size;
            add((struct tb321fu_camera_step){.code = Tb321fuCameraFlush, .address = at, .value = size});
            if (go("flush")) return NULL;
            copy = (copy + 1) % 3;
            for (uint32_t have = 0; have < size;) {
                const ssize_t n = pread(device, copies[copy] + have, size - have, (off_t)(at + have));
                if (n <= 0) return NULL;
                have += (uint32_t)n;
            }
            if ((wanted.exposure != asked.exposure || wanted.gain != asked.gain) && !(frames & 1)) apply(asked = wanted, true);
            *number = ++frames;
            return copies[copy];
        }
        clock_gettime(CLOCK_MONOTONIC, &t);
        if ((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000 > ms) { ++late; return NULL; }
        usleep(1500);
    }
}

void camera_stop(void)
{
    if (device < 0 || !sensor) return;
    const uint32_t step = (uint32_t)(sensor->phy - 1) * 0x20;
    const uint32_t gates[] = {0x15120 + step, 0x1511c + step, 0x13050, 0x13018, 0x13024, 0x13040, 0x1304c};
    const uint32_t *state[sizeof gates / sizeof *gates];
    bool running = true;                           // the receiver may only be spoken to while its clocks run; a start that failed early never got there
    for (unsigned i = 0; i < sizeof gates / sizeof *gates; ++i) state[i] = r(CC + gates[i]);
    if (go("receiver's clocks")) running = false;
    for (unsigned i = 0; i < sizeof gates / sizeof *gates && running; ++i) running = (*state[i] & 0x80000001) == 1;
    set(0x100, 0); usleep(40000);
    if (running) { w(VFE + 0x400, 0); w(CSID + 0x500, 0); w(CSID + 0x200, 0); w(0xace4000 + sensor->phy * 0x2000 + 0x1014, 0); go("stop"); }
    power(false);
    for (unsigned i = 0; i < sizeof gates / sizeof *gates; ++i) u(CC + gates[i], 1, 0);
    go("receiver off");
    sensor = NULL;
}
void camera_rescue(int camera)
{
    if (camera < 0 || camera >= Cameras || sensor) return;
    if (device < 0 && (device = open("/dev/tb321fu-camera", O_RDONLY | O_CLOEXEC)) < 0) return;
    sensor = &kSensors[camera]; mode = &kModes[camera];
    if (clocks() || busUp(1) || (sensor->bus == 0 && busUp(0))) { sensor = NULL; return; }
    camera_stop();
}
void camera_say(void)
{
    static const uint64_t at[] = {CSID + 0x240, CSID + 0x244, CSID + 0x248, VFE + 0x264, VFE + 0x268, VFE + 0x404, VFE + 0x470, VFE + 0x474, VFE + 0x478, VFE + 0x47c, VFE + 0x480};
    for (unsigned i = 0; i < sizeof at / sizeof *at; ++i) r(at[i]);
    if (go("state")) return;
    fprintf(stderr, "camera: %u pictures, %u late; slot %d;", frames, late, writing);
    for (unsigned i = 0; i < sizeof at / sizeof *at; ++i) fprintf(stderr, " %llx=%x", at[i] & 0xfff, list[i].result);
    fprintf(stderr, "\n");
}
