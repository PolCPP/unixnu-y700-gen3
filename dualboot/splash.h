/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* The start screen: a logo and a bar in the second half of the display's reserved memory (0xd5100000, 0x2b00000 bytes; a picture is 0xfa0000).
 * The menu draws it and points the display's two pipes there; firmware and kernel go on writing their text into the first half, unseen. The kernel
 * fills the bar (package/Splash.h), and the first frame of the desktop takes the pipes over. Places are on the upright panel; the tablet is held
 * with the panel's top to the right, so the bar grows from high lines to low ones. */
#ifndef TB321FU_SPLASH_H
#define TB321FU_SPLASH_H
#define SPLASH_TEXT_BASE 0xD5100000u
#define SPLASH_BASE      0xD6100000u
#define SPLASH_WIDTH     1600u
#define SPLASH_HEIGHT    2560u
#define SPLASH_BAR_X     1010u
#define SPLASH_BAR_W     10u
#define SPLASH_BAR_TOP   1060u
#define SPLASH_BAR_END   1500u
#define SPLASH_TRACK     0x00333333u
#define SPLASH_FILL      0x00e8e8e8u
#define SPLASH_MENU_PART 6u                    /* per cent that the menu fills */
/* DPU: source address of the pipes VIG 0 and VIG 1, and CTL 0's flush register with the two pipes' bits */
#define SPLASH_PIPE0     0x0AE05014u
#define SPLASH_PIPE1     0x0AE07014u
#define SPLASH_FLUSH     0x0AE16018u
#endif
