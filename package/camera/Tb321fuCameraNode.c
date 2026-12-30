// SPDX-License-Identifier: BSD-2-Clause-Patent
// The device file of the camera bench (Tb321fuCamera.h).
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/conf.h>
#include <sys/ioccom.h>
#include <sys/uio.h>
#include <sys/stat.h>
#include <miscfs/devfs/devfs.h>
#include <IOKit/IOLib.h>
#include "Tb321fuCamera.h"

static int
camera_open(dev_t dev, int flags, int type, struct proc *p)
{
#pragma unused(dev, flags, type, p)
    tb321fu_camera_opened();
    return 0;
}

static int
camera_close(dev_t dev, int flags, int type, struct proc *p)
{
#pragma unused(dev, flags, type, p)
    return 0;
}

static int
camera_read(dev_t dev, struct uio *uio, int flags)
{
#pragma unused(dev, flags)
    uint64_t bytes = 0;
    char *memory = tb321fu_camera_memory(&bytes);
    const off_t at = uio_offset(uio);
    const user_ssize_t want = uio_resid(uio);
    if (!memory || at < 0 || want <= 0 || (uint64_t)at >= bytes) {
        return 0;
    }
    const uint64_t left = bytes - (uint64_t)at, most = 1u << 20;
    uint64_t take = (uint64_t)want < left ? (uint64_t)want : left;
    take = take < most ? take : most;
    return uiomove(memory + at, (int)take, uio);
}

static int
camera_ioctl(dev_t dev, u_long command, caddr_t data, int flags, struct proc *p)
{
#pragma unused(dev, flags, p)
    if (command != TB321FU_CAMERA_RUN) {
        return ENOTTY;
    }
    struct tb321fu_camera_run *run = (struct tb321fu_camera_run *)(void *)data;
    if (!run->count || run->count > TB321FU_CAMERA_STEPS) {
        return EINVAL;
    }
    const size_t bytes = run->count * sizeof(struct tb321fu_camera_step);
    struct tb321fu_camera_step *steps = IOMallocData(bytes);
    if (!steps) {
        return ENOMEM;
    }
    int error = copyin((user_addr_t)run->steps, steps, bytes);
    if (!error) {
        run->error = tb321fu_camera_steps(steps, run->count, &run->done);
        error = copyout(steps, (user_addr_t)run->steps, bytes);
    }
    IOFreeData(steps, bytes);
    return error;
}

static const struct cdevsw camera_calls = {
    .d_open = camera_open,
    .d_close = camera_close,
    .d_read = camera_read,
    .d_write = eno_rdwrt,
    .d_ioctl = camera_ioctl,
    .d_stop = eno_stop,
    .d_reset = eno_reset,
    .d_select = eno_select,
    .d_mmap = eno_mmap,
    .d_strategy = eno_strat,
    .d_reserved_1 = eno_getc,
    .d_reserved_2 = eno_putc,
};

int
tb321fu_camera_start(int on)
{
    static int major = -1;
    if (on != 1) {
        return EINVAL;
    }
    if (major >= 0) {
        return 0;
    }
    major = cdevsw_add(-1, &camera_calls);
    // For the tablet's own user (501) and nobody else.
    if (major < 0 || !devfs_make_node(makedev(major, 0), DEVFS_CHAR, 501, 20, 0600, "tb321fu-camera")) {
        return ENXIO;
    }
    return 0;
}
