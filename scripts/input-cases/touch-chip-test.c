// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// cc -fsanitize=address,undefined -Ipackage/input -Ipackage/input/novatek -o /tmp/touch-chip-test scripts/input-cases/touch-chip-test.c \
//    package/input/TouchChip.c package/input/novatek/NvtProtocol.c && /tmp/touch-chip-test FIRMWARE   (your own tablet's novatek_ts_csot_fw.bin)
// A pretend NT36523N behind the bus: 24-bit memory, a page register, the boot loader's copy, checksums and start.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "TouchChip.h"

static uint8_t mem[1 << 24];
static uint32_t page;
static unsigned resets, starts, polls, magic, breakLoad;
static uint8_t image[1 << 20];
static uint32_t word3(uint32_t a) { return mem[a] | mem[a + 1] << 8 | (uint32_t)mem[a + 2] << 16; }
static uint32_t word4(uint32_t a) { return word3(a) | (uint32_t)mem[a + 3] << 24; }

static int xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len)
{
    assert(len >= 2);
    if (tx[0] == 0xff) {
        assert(len == 3 && !rx);
        page = (uint32_t)tx[1] << 15 | (uint32_t)tx[2] << 7;
        return 0;
    }
    const uint32_t at = page | (tx[0] & 0x7f);
    if (!(tx[0] & 0x80)) {
        assert(rx);
        for (size_t i = 2; i < len; ++i) {
            rx[i] = mem[at + i - 2];
        }
        if (at == 0x3f7f1 && polls < 3 && ++polls == 3) {
            mem[at] = 0;
        }
        return 0;
    }
    if (at == 0x3f004) {
        return 0;   // the identity is read only
    }
    memcpy(mem + at, tx + 1, len - 1);
    if (at == 0x3f0fe && tx[1] == 0x69) {
        ++resets;
        memcpy(mem + 0x3f004, "\x20\xff\xff\x23\x65\x03", 6);
        mem[0x2fd60] = 0;
        mem[0x3f7f1] = 1;
        polls = 0;
    }
    if (at == 0x3f7d0) {
        magic = word4(at);
    }
    if (at == 0x3f10d && tx[1] == 1) {
        ++starts;
        const uint32_t ia = word3(0x3f128), il = word3(0x3f118), da = word3(0x3f12c), dl = word3(0x3f130);
        // The real chip computes these itself: measured on the tablet, they are the header's words at 0x18 and 0x1c.
        uint32_t at[8];
        memcpy(at, image, sizeof(at));
        const int good = il == at[2] && dl == at[5] && !memcmp(mem + ia, image + at[0], il) && !memcmp(mem + da, image + at[3], dl) &&
                         word4(0x3f100) == at[6] && word4(0x3f104) == at[7] && mem[0x2fd50] == 0xae;
        mem[0x2fd60] = good && !breakLoad ? 0xa0 : 0x00;
    }
    return 0;
}
static void delay(void *ctx, unsigned ms) {}

int main(int argc, char **argv)
{
    static uint8_t tx[NVT_TRANSFER_LEN + 8], rx[NVT_READ_MAX + 2];
    FILE *f = fopen(argv[1], "rb");
    const size_t size = f ? fread(image, 1, sizeof(image), f) : 0;
    struct nvt_fw fw;
    assert(size && !chip_firmware(&fw, image, size));
    printf("%u parts:", fw.count);
    for (unsigned i = 0; i < fw.count; ++i) {
        printf(" %s %x->%x+%x", fw.part[i].name, fw.part[i].bin_addr, fw.part[i].sram_addr, fw.part[i].size);
    }
    puts("");
    struct nvt_bus bus = {0, xfer, delay};
    struct nvt_chip c = {.bus = &bus, .scratch = tx, .rxbuf = rx};
    assert(!chip_identify(&c) && resets == 1);
    assert(!chip_download(&c, &fw) && c.dl_attempt == 1 && starts == 1 && magic == 0x00aa3235);
    breakLoad = 1;
    assert(chip_download(&c, &fw) == NVT_ERR_TIMEOUT && starts == 4 && c.dl_stage == 8);

    uint8_t r[CHIP_REPORT_BYTES] = {0};
    struct chip_finger p[CHIP_FINGERS];
    unsigned n;
    const uint8_t two[12] = {1 << 3 | 1, 0x1f, 0x40, 0x32, 0x00, 40, 2 << 3 | 2, 0x3e, 0x80, 0x64, 0x00, 9};
    memcpy(r, two, 12);
    uint8_t sum = 0;
    for (unsigned i = 0; i < 64; ++i) sum += r[i];
    r[64] = (uint8_t)-sum;
    assert(chip_decode(r, p, &n) == CHIP_REPORT && n == 2 && p[0].id == 1 && p[0].x == 8000 && p[0].y == 12800 && p[0].pressure == 40);
    assert(p[1].id == 2 && p[1].x == 16000 && p[1].y == 25600);
    memcpy(mem + CHIP_EVENTS, r, sizeof(r));
    uint8_t got[CHIP_REPORT_BYTES];
    assert(!chip_read(&c, got) && !memcmp(got, r, sizeof(r)));
    r[3] ^= 1;
    assert(chip_decode(r, p, &n) == CHIP_BAD && !n);
    memset(r, 0, sizeof(r));
    assert(chip_decode(r, p, &n) == CHIP_REPORT && !n);
    memset(r, 0xff, sizeof(r));
    (void)chip_decode(r, p, &n);
    assert(!n);
    memset(r, 0xfe, sizeof(r));
    assert(chip_decode(r, p, &n) == CHIP_WATCHDOG);
    mem[0x3f004 + 3] = 0;
    puts("touch chip: identity, download, refused download, reports, damage and watchdog as expected");
    return 0;
}
