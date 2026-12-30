// SPDX-License-Identifier: GPL-2.0-only
// steps CAMERA SETTINGS [ROOM [FAIL]] - ../camera.c against made-up registers: every step it asks for, as text, for test/steps.py.
// ROOM: MiB of picture memory an older program left behind (0: none). FAIL: the sensor does not answer.
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
static int fake(int fd, unsigned long what, void *arg);
#define ioctl fake
#define open(...) 7
#define close(n) ((void)(n))
#define usleep(n) ((void)(n))
#define pread(fd, to, n, at) ((void)(at), memset(to, 0, n), (ssize_t)(n))
#include CAMERA_C
static struct { uint64_t at; uint32_t v; } regs[4096];
static int used, room, dead;
static uint32_t *reg(uint64_t a) { for (int i = 0; i < used; ++i) if (regs[i].at == a) return &regs[i].v; regs[used].at = a; return &regs[used++].v; }
static uint32_t look(uint64_t a)
{
    if (a >= CC + 0x13000 && a < CC + 0x16000) { const uint32_t v = *reg(a); return (v & 0x7fffffff) | (v & 1 ? 0 : 0x80000000); }
    if ((a & ~0x3000ull) == 0xac14c0c || a == 0xac15c0c || a == 0xac16c0c) {
        const int address = (int)(*reg(0xfff0) >> 4 & 0x7f);
        return dead && address != 0x2f ? 0x18000ee6 : 0x111111;
    }
    if ((a & 0xeff) == 0x01c && a >= 0xac15000 && a < 0xac17000) return 1;
    if ((a & 0xeff) == 0x018 && a >= 0xac15000 && a < 0xac17000) return (*reg(0xfff0) >> 4 & 0x7f) == 0x2f ? 0 : sensor ? (uint32_t)(sensor->value >> 8) << 8 | (uint32_t)(sensor->value & 255) << 16 : 0;
    if (a == CSID + 0x8c) return 1;                // a picture is there
    return *reg(a);
}
static int fake(int fd, unsigned long what, void *arg)
{
    (void)fd; (void)what;
    struct tb321fu_camera_run *run = arg;
    struct tb321fu_camera_step *s = (void *)(uintptr_t)run->steps;
    for (run->done = 0; run->done < run->count; ++run->done, ++s) switch (s->code) {
        case Tb321fuCameraRead: s->result = look(s->address); break;
        case Tb321fuCameraWrite: *reg(s->address) = s->value; printf("w %llx %x\n", s->address, s->value);
            if (s->address >= 0xac15000 && s->address < 0xac17000 && (s->address & 0xcff) == 0x010 && (s->address & 0xfff) >= 0x300 && (s->value & 15) == 1) *reg(0xfff0) = s->value;
            break;
        case Tb321fuCameraUpdate: *reg(s->address) = (*reg(s->address) & ~s->mask) | (s->value & s->mask); printf("u %llx %x %x\n", s->address, s->mask, s->value); break;
        case Tb321fuCameraPoll: s->result = s->value; break;
        case Tb321fuCameraWait: printf("d %d\n", s->value); break;
        case Tb321fuCameraSupply: printf("s %.8s %d %x\n", s->name, s->mask, s->value); break;
        case Tb321fuCameraMemory:
            if (!room) room = (int)((s->value + 0xfffff) >> 20);
            fprintf(stderr, "memory: %u bytes asked, %d MiB there\n", s->value, room);
            if (s->value > (uint32_t)room << 20) { run->error = ENOMEM; return 0; }
            s->result = 0x100000; break;
        case Tb321fuCameraLevel: s->result = 1; break;
        default: break;
    }
    run->error = 0;
    return 0;
}
int main(int n, char **v)
{
    const int which = atoi(v[1]);
    room = n > 3 ? atoi(v[3]) : 0; dead = n > 4;
    *reg(CC + 0x132bc) = 0x22f801;                 // as after a start of the tablet: the camera's part has no power
    const struct light first = {2400, 4};
    const int e = camera_start(which, v[2], first);
    fprintf(stderr, "start %d, %d pictures of %u bytes\n", e, slots, size);
    if (!e) { printf("live\n"); apply((struct light){1000, 16}, true); printf("stop\n"); camera_stop(); }
    return e ? 1 : 0;
}
