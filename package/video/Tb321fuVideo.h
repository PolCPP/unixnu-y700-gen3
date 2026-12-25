/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* What the parts of the tablet's video driver share. */
#pragma once
#include <stddef.h>
enum { Tb321fuVideoH264 = 1, Tb321fuVideoHevc = 2, Tb321fuVideoVp9 = 4, Tb321fuVideoAv1 = 8 };
#ifdef __cplusplus
extern "C" {
#endif
extern int tb321fu_video_codecs;     /* offered to programs: a mask of the above */
extern int tb321fu_video_verbose;    /* the firmware's debug messages and VtHost's life log in the kernel's log */
/* Every built-in clip through the decoder, each picture against its software sum: how many clips were wrong; `text` says how. */
extern int tb321fu_video_passed;     /* the codecs all of whose clips came out right at level 4 */
int tb321fu_video_selftest(char *text, size_t size);
void tb321fu_video_selftest_report(char *text, size_t size);
unsigned tb321fu_video_report(char *text, size_t size);
int tb321fu_video_level(void);
int tb321fu_video_request(int level);
#ifdef __cplusplus
}
#endif
