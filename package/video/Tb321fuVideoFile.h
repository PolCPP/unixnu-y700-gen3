/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* What the driver takes from the BSD side: the tablet's own signed video firmware, read from the Data volume. */
#pragma once
#include "QcomMdt.h"
#ifdef __cplusplus
extern "C" {
#endif
/* The video carveout (reserved-memory video_region in the tablet's device tree). */
#define TB321FU_VIDEO_REGION_BASE 0x9bb00000u
#define TB321FU_VIDEO_REGION_BYTES 0x00800000u
/* Either place: put there by hand, or unpacked from the add-on (EFI/UniXNU/firmware/Video/vpu33_4v.mbn). The first one wins. */
#define TB321FU_VIDEO_FILE "/private/var/firmware/qcom/tb321fu/vpu33_4v.mbn"
#define TB321FU_VIDEO_ADDON_FILE "/private/var/ngpu/EFI/UniXNU/firmware/Video/vpu33_4v.mbn"
struct Tb321fuVideoFirmware {
    QcomMdtImage image;
    uint64_t offsets[QCOM_MDT_MAX_SEGMENTS];
    uint8_t *file, *metadata;
    uint64_t file_bytes, metadata_bytes;
    unsigned loads;
    uint8_t sha256[32];
};
/* 0 or a BSD errno; `why` names the check that refused. Always followed by the release. */
int tb321fu_video_firmware_read(struct Tb321fuVideoFirmware *, const char **why);
void tb321fu_video_firmware_release(struct Tb321fuVideoFirmware *);
#ifdef __cplusplus
}
#endif
