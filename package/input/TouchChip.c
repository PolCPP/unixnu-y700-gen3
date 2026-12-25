// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "TouchChip.h"

static const struct nvt_map kMap = {
    .name = "NT36523N", .event_buf = CHIP_EVENTS, .boot_rdy = 0x3f10d, .tx_auto_copy_en = 0x3f7e8, .spi_dma_tx_info = 0x3f7f1,
    .ilm_des = 0x3f128, .ilm_length = 0x3f118, .dlm_des = 0x3f12c, .dlm_length = 0x3f130,
    .g_ilm_checksum = 0x3f100, .g_dlm_checksum = 0x3f104, .r_ilm_checksum = 0x3f120, .r_dlm_checksum = 0x3f124,
    .bld_ilm_dlm_crc = 0x3f133, .enb_casc = {0x3f02c, 0x01}};
static const uint8_t kCopyMagic[4] = {0x35, 0x32, 0xaa, 0x00};

static void wait_ms(struct nvt_chip *c, unsigned ms)
{
    if (c->bus->delay_ms) {
        c->bus->delay_ms(c->bus->ctx, ms);
    }
}

static int loader_reset(struct nvt_chip *c)
{
    int r = nvt_write_byte(c, c->swrst_sif, 0x69);
    wait_ms(c, 5);
    return r;
}

int chip_identify(struct nvt_chip *c)
{
    c->chip_ver_trim = CHIP_TRIM;
    c->swrst_sif = CHIP_RESET;
    c->map = 0;
    int r = nvt_write_byte(c, CHIP_ENGINE_RESET, 0x5a);
    if (r) {
        return r;
    }
    wait_ms(c, 11);
    for (unsigned attempt = 0; attempt < 5; ++attempt) {
        static const uint8_t zeros[6];
        if ((r = loader_reset(c)) || (r = nvt_write(c, CHIP_TRIM, zeros, sizeof(zeros))) ||
            (r = nvt_read(c, CHIP_TRIM, c->id, sizeof(c->id)))) {
            return r;
        }
        if (c->id[3] == 0x23 && c->id[4] == 0x65 && c->id[5] == 0x03) {
            c->map = &kMap;
            return 0;
        }
        wait_ms(c, 10);
    }
    return NVT_ERR_CHIP;
}

static int put(struct nvt_chip *c, uint32_t at, uint32_t value, unsigned bytes)
{
    uint8_t b[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return nvt_write(c, at, b, bytes);
}

static int write_parts(struct nvt_chip *c, const struct nvt_fw *fw)
{
    for (unsigned i = 0; i < fw->count; ++i) {
        const struct nvt_fw_partition *p = &fw->part[i];
        // The tablet's driver writes one byte more than each part holds; here never one beyond the image.
        uint32_t left = p->size ? p->size + 1 : 0, from = p->bin_addr, to = p->sram_addr;
        if ((uint64_t)from + left > fw->size) {
            left = p->size;
        }
        while (left) {
            const uint32_t n = left < NVT_TRANSFER_LEN ? left : NVT_TRANSFER_LEN;
            const int r = nvt_write(c, to, fw->data + from, n);
            if (r) {
                return r;
            }
            left -= n;
            from += n;
            to += n;
        }
    }
    return 0;
}

// The two checksums the boot loader compares its own with are in the image's header. nvt_fw_parse computes others, which this chip's
// boot loader does not: it would refuse to start the firmware it received whole.
int chip_firmware(struct nvt_fw *fw, const uint8_t *data, size_t size)
{
    const int r = nvt_fw_parse(fw, data, size);
    if (r) {
        return r;
    }
    if (size < 0x20 || fw->count < 2) {
        return NVT_ERR_FW;
    }
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t *at = data + 0x18 + 4 * i;
        fw->part[i].crc = (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
    }
    return 0;
}

static int wait_value(struct nvt_chip *c, uint32_t at, unsigned low, unsigned high, unsigned tries, unsigned ms, uint8_t *last)
{
    for (unsigned i = 0; i < tries; ++i) {
        const int r = nvt_read(c, at, last, 1);
        if (r) {
            return r;
        }
        c->dl_polls = i + 1;
        if (*last >= low && *last <= high) {
            return 0;
        }
        wait_ms(c, ms);
    }
    return NVT_ERR_TIMEOUT;
}

int chip_download(struct nvt_chip *c, const struct nvt_fw *fw)
{
    static const uint8_t zeros[32];
    const struct nvt_map *m = c->map;
    int r = NVT_ERR_PARAM;
    if (!m || fw->count < 2 || !fw->part[0].size || !fw->part[1].size || fw->size < 0x30) {
        return r;
    }
    const struct nvt_fw_partition *ilm = &fw->part[0], *dlm = &fw->part[1];
    const int copies = fw->cascade_2nd_header, announced = copies && (fw->data[0x29] & 1);
#define STEP(n, call)            \
    do {                         \
        c->dl_stage = (n);       \
        if ((r = (call))) {      \
            c->dl_rc = r;        \
            goto next;           \
        }                        \
    } while (0)
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        c->dl_attempt = attempt + 1;
        STEP(1, loader_reset(c));
        STEP(2, put(c, m->ilm_des, ilm->sram_addr, 3));
        STEP(2, put(c, m->ilm_length, ilm->size, 3));
        STEP(2, put(c, m->g_ilm_checksum, ilm->crc, 4));
        STEP(2, put(c, m->dlm_des, dlm->sram_addr, 3));
        STEP(2, put(c, m->dlm_length, dlm->size, 3));
        STEP(2, put(c, m->g_dlm_checksum, dlm->crc, 4));
        if (announced) {
            STEP(3, nvt_write(c, dlm->sram_addr, zeros, sizeof(zeros)));
            STEP(3, nvt_write(c, CHIP_COPY_INFO, kCopyMagic, sizeof(kCopyMagic)));
        }
        if (copies) {
            STEP(3, nvt_write_byte(c, m->tx_auto_copy_en, 0x69));
        }
        STEP(4, write_parts(c, fw));
        if (copies) {
            STEP(5, wait_value(c, m->spi_dma_tx_info, 0, 0, 200, 1, &c->dl_wait_value));
        }
        STEP(6, nvt_write(c, m->event_buf + 0x60, zeros, 6));
        STEP(6, put(c, m->event_buf + 0x50, 0xae, 2));
        STEP(7, nvt_write_byte(c, m->boot_rdy, 1));
        wait_ms(c, 5);
        STEP(8, wait_value(c, m->event_buf + 0x60, 0xa0, 0xaf, 11, 10, &c->dl_reset_state[0]));
        c->dl_stage = 0;
        return 0;
    next:;
    }
#undef STEP
    return r;
}

int chip_read(struct nvt_chip *c, uint8_t report[CHIP_REPORT_BYTES])
{
    return nvt_read(c, CHIP_EVENTS, report, CHIP_REPORT_BYTES);
}

enum chip_report chip_decode(const uint8_t *b, struct chip_finger *fingers, unsigned *count)
{
    *count = 0;
    unsigned dead = 0;
    while (dead < 6 && (b[dead] == 0xfd || b[dead] == 0xfe)) {
        ++dead;
    }
    if (dead == 6) {
        return CHIP_WATCHDOG;
    }
    uint8_t sum = 0;
    for (unsigned i = 0; i < 64; ++i) {
        sum = (uint8_t)(sum + b[i]);
    }
    if ((uint8_t)(0u - sum) != b[64]) {
        return CHIP_BAD;
    }
    for (unsigned i = 0; i < CHIP_FINGERS; ++i) {
        const uint8_t *f = b + 6 * i;
        const int id = f[0] >> 3, state = f[0] & 7, x = f[1] << 8 | f[2], y = f[3] << 8 | f[4];
        if (id < 1 || id > CHIP_FINGERS || (state != 1 && state != 2) || x > CHIP_X_MAX || y > CHIP_Y_MAX) {
            continue;
        }
        fingers[*count] = (struct chip_finger){id, x, y, f[5]};
        ++*count;
    }
    return CHIP_REPORT;
}
