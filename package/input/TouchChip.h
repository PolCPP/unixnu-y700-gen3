// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// The NT36523N of the TB321FU's CSOT panel: it computes the finger positions itself. Register addresses, the order of the
// firmware download and the report layout were read from the tablet's own nvt_36xxx.ko; no code of it is used. No I/O of
// its own: everything goes through struct nvt_bus. Host-tested by scripts/input-cases/touch-chip-test.c.
#ifndef TB321FU_TOUCH_CHIP_H
#define TB321FU_TOUCH_CHIP_H
#include "novatek/NvtProtocol.h"

#define CHIP_ENGINE_RESET 0x7fff80u
#define CHIP_TRIM 0x3f004u
#define CHIP_RESET 0x3f0feu
#define CHIP_EVENTS 0x2fd00u
#define CHIP_COPY_INFO 0x3f7d0u        // takes kCopyMagic before a self-copying download
#define CHIP_REPORT_BYTES 108
#define CHIP_FINGERS 10
#define CHIP_X_MAX 16000               // a tenth of a pixel of the 1600 by 2560 panel
#define CHIP_Y_MAX 25600

struct chip_finger {
    int id, x, y, pressure;
};
enum chip_report {CHIP_BAD, CHIP_REPORT, CHIP_WATCHDOG};

// Reset the engine and the boot loader and read the six identity bytes into c->id: 0 when it is an NT36523.
int chip_identify(struct nvt_chip *c);
// Read the parts of a firmware image.
int chip_firmware(struct nvt_fw *fw, const uint8_t *data, size_t size);
// Load the firmware image into the chip's memory (nothing is kept without power) and wait until it runs.
int chip_download(struct nvt_chip *c, const struct nvt_fw *fw);
int chip_read(struct nvt_chip *c, uint8_t report[CHIP_REPORT_BYTES]);
// The fingers of a report, at most CHIP_FINGERS.
enum chip_report chip_decode(const uint8_t report[CHIP_REPORT_BYTES], struct chip_finger *fingers, unsigned *count);
#endif
