// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include <stdint.h>

enum Tb710fuAdspImageKind {
    TB710FU_ADSP_OTHER = 0,
    TB710FU_ADSP_MAIN,
    TB710FU_ADSP_DTB,
};

/* Both known TB321FU modem images remain subject to the normal MDT/PAS
 * validation. The size pin must allow the matching stock firmware variant. */
static inline int
tb710fu_adsp_image_size_valid(enum Tb710fuAdspImageKind kind, uint64_t bytes)
{
    switch (kind) {
    case TB710FU_ADSP_MAIN:
        return bytes == 24557912ull || bytes == 24856872ull;
    case TB710FU_ADSP_DTB:
        return bytes == 61240ull;
    case TB710FU_ADSP_OTHER:
        return 1; /* shared addon reader: consumer checks its own image */
    default:
        return 0;
    }
}
