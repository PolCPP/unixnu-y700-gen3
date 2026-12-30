/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* The camera bench: the tablet's camera block driven from a program, so that its driver can be worked out without a new kernel each time.
 * /dev/tb321fu-camera appears once the computer asks for it over the USB cable (setting 28) and is gone with the next start. Its ioctl runs a
 * list of steps in order and stops at the first that fails; reading it gives the picture memory. Only the camera's own registers, clocks, pins
 * and supplies can be reached, and only values inside the limits below.
 * A sleep of the tablet takes the camera away (Tb321fuCameraOff.h): then every step is refused with ESTALE until the device file is opened again.
 * ENODEV: the camera's block has no power or bus clock now, so the register was not touched. */
#pragma once
#include <stdint.h>
enum {
    Tb321fuCameraRead = 1,     /* result = register at address */
    Tb321fuCameraWrite,        /* register = value */
    Tb321fuCameraUpdate,       /* register = register & ~mask | value */
    Tb321fuCameraPoll,         /* until (register & mask) == value, result ms at the most in; result = register */
    Tb321fuCameraWait,         /* value us */
    Tb321fuCameraSupply,       /* the resource `name` of the command database, its word at offset mask (0, 4 or 8) = value */
    Tb321fuCameraMemory,       /* value bytes of picture memory the camera can write; result = where the camera finds it */
    Tb321fuCameraFlush,        /* cached copies of value bytes (0: all) from address on are dropped, before they are read */
    Tb321fuCameraFault,        /* result = the memory translation's word: address 0 status, 1 and 2 where, 3 what */
    Tb321fuCameraLevel,        /* result = the number of level value in the resource `name` */
};
struct tb321fu_camera_step {
    uint32_t code, value, mask, result;
    uint64_t address;
    char name[8];
};
struct tb321fu_camera_run {
    uint64_t steps;            /* the program's address of the list */
    uint32_t count, done;      /* done: steps that went well */
    int32_t error, reserved;
};
#define TB321FU_CAMERA_STEPS 4096u
#define TB321FU_CAMERA_MM0 0x6232909fu     /* the paths MM0 and MM1 to the memory as the boot firmware asks for them; the display lives on them */
#define TB321FU_CAMERA_MM1 0x60000001u
#define TB321FU_CAMERA_BYTES (48u << 20)
#define TB321FU_CAMERA_RUN _IOWR('C', 1, struct tb321fu_camera_run)
#ifdef __cplusplus
extern "C" {
#endif
int tb321fu_camera_start(int on);                                       /* Tb321fuCameraNode.c */
int tb321fu_camera_steps(struct tb321fu_camera_step *, uint32_t count, uint32_t *done);
void *tb321fu_camera_memory(uint64_t *bytes);
void tb321fu_camera_opened(void);
#ifdef __cplusplus
}
#endif
