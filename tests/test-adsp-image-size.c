// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <assert.h>
#include <stdint.h>
#include "../package/audio/Tb710fuAdspSize.h"

int main(void)
{
    assert(tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 24557912ull));
    assert(tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 24856872ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 24557911ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 24557913ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 24856871ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 24856873ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, 0));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_MAIN, UINT64_MAX));
    assert(tb710fu_adsp_image_size_valid(TB710FU_ADSP_DTB, 61240ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_DTB, 61239ull));
    assert(!tb710fu_adsp_image_size_valid(TB710FU_ADSP_DTB, 61241ull));
    assert(tb710fu_adsp_image_size_valid(TB710FU_ADSP_OTHER, 4096ull));
    assert(!tb710fu_adsp_image_size_valid((enum Tb710fuAdspImageKind)99, 4096ull));
    return 0;
}
