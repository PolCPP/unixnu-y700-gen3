/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* The tablet's signed SM8650 video firmware from the Data volume, and the driver's sysctls. From Tb710fuIrisVfsFirmware.c of
 * UniXNU-tb710fu, without its fixed size and hash: those are of another tablet's file. The secure world checks the signature; the
 * checks here only keep a wrong or cut file from being copied outside the carveout. */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/proc.h>
#include <sys/vnode.h>
#include <sys/uio.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/sysctl.h>
#include <IOKit/IOLib.h>
#include <libkern/crypto/sha2.h>
#include "Tb321fuVideoFile.h"

#define MIN_BYTES 0x1000u
#define MAX_BYTES TB321FU_VIDEO_REGION_BYTES

struct reader { const uint8_t *bytes; uint64_t size; };

static int read_image(void *context, uint64_t offset, void *to, size_t length)
{
    const struct reader *r = context;
    if (offset > r->size || length > r->size - offset) return EINVAL;
    memcpy(to, r->bytes + offset, length);
    return 0;
}

static int read_file(struct Tb321fuVideoFirmware *fw, const char **why)
{
    vnode_t root = vfs_rootvnode();
    if (!root) { *why = "no root volume yet"; return EAGAIN; }
    vnode_put(root);
    vnode_t vnode = NULLVP;
    vfs_context_t ctx = vfs_context_kernel();
    int error = vnode_open(TB321FU_VIDEO_FILE, FREAD, 0, 0, &vnode, ctx);
    if (error == ENOENT) error = vnode_open(TB321FU_VIDEO_ADDON_FILE, FREAD, 0, 0, &vnode, ctx);
    if (error) { *why = "firmware file not there"; return error; }
    struct vnode_attr attr;
    VATTR_INIT(&attr);
    VATTR_WANTED(&attr, va_data_size);
    error = vnode_getattr(vnode, &attr, ctx);
    if (!error && (vnode_vtype(vnode) != VREG || !VATTR_IS_SUPPORTED(&attr, va_data_size) || attr.va_data_size < MIN_BYTES ||
                   attr.va_data_size > MAX_BYTES)) { *why = "firmware file size"; error = EFTYPE; }
    if (!error) {
        fw->file_bytes = attr.va_data_size;
        fw->file = IOMallocData(fw->file_bytes);
        if (!fw->file) { *why = "memory"; error = ENOMEM; }
    }
    if (!error) {
        int resid = (int)fw->file_bytes;
        error = vn_rdwr(UIO_READ, vnode, (caddr_t)fw->file, (int)fw->file_bytes, 0, UIO_SYSSPACE, IO_NOAUTH,
                        vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
        if (!error && resid) error = EIO;
        if (error) *why = "firmware file read";
    }
    vnode_close(vnode, FREAD, ctx);
    return error;
}

int tb321fu_video_firmware_read(struct Tb321fuVideoFirmware *fw, const char **why)
{
    *why = "";
    const int error = read_file(fw, why);
    if (error) return error;
    SHA256_CTX hash;
    SHA256_Init(&hash);
    SHA256_Update(&hash, fw->file, (size_t)fw->file_bytes);
    SHA256_Final(fw->sha256, &hash);
    struct reader r = {fw->file, fw->file_bytes};
    if (qcom_mdt_parse(&fw->image, fw->file_bytes, read_image, &r)) { *why = "not a signed Qualcomm image"; return EFTYPE; }
    if (!fw->image.relocatable) { *why = "image not relocatable"; return EFTYPE; }
    if (qcom_mdt_span(&fw->image) > TB321FU_VIDEO_REGION_BYTES) { *why = "image larger than its memory"; return EFTYPE; }
    for (unsigned i = 0; i < fw->image.count; ++i) {
        const QcomMdtSegment *seg = &fw->image.segment[i];
        if (!seg->load) continue;
        if (seg->file_size > seg->memory_size || seg->file_offset > fw->file_bytes ||
            seg->file_size > fw->file_bytes - seg->file_offset ||
            qcom_mdt_place(&fw->image, i, TB321FU_VIDEO_REGION_BASE, TB321FU_VIDEO_REGION_BYTES, &fw->offsets[i]) ||
            fw->offsets[i] > TB321FU_VIDEO_REGION_BYTES || seg->memory_size > TB321FU_VIDEO_REGION_BYTES - fw->offsets[i]) {
            *why = "image segment outside its memory";
            return EFTYPE;
        }
        ++fw->loads;
    }
    fw->metadata_bytes = qcom_mdt_metadata_size(&fw->image);
    if (!fw->loads || !fw->metadata_bytes || fw->metadata_bytes > fw->file_bytes) {
        fw->metadata_bytes = 0;
        *why = "image without segments or hashes";
        return EFTYPE;
    }
    fw->metadata = IOMallocData(fw->metadata_bytes);
    if (!fw->metadata) { *why = "memory"; return ENOMEM; }
    if (qcom_mdt_metadata(&fw->image, read_image, &r, fw->metadata, fw->metadata_bytes)) { *why = "image hashes"; return EFTYPE; }
    return 0;
}

void tb321fu_video_firmware_release(struct Tb321fuVideoFirmware *fw)
{
    if (fw->metadata) IOFreeData(fw->metadata, fw->metadata_bytes);
    if (fw->file) IOFreeData(fw->file, fw->file_bytes);
    bzero(fw, sizeof *fw);
}

/* kern.tb321fu_video: the level reached; writing 1 to 6 runs the levels up to it in a thread and returns at once.
 * kern.tb321fu_video_codecs: the codecs offered to programs started from now on (1 H.264, 2 HEVC, 4 VP9, 8 AV1), 0 none.
 * kern.tb321fu_video_verbose: 1 puts the firmware's own messages and each program's sessions into the kernel's log.
 * hw.tb321fu_video: one text with every level's result and the counters. */
extern unsigned tb321fu_video_report(char *text, size_t size);
extern int tb321fu_video_level(void);
extern int tb321fu_video_request(int level);
extern int tb321fu_video_codecs, tb321fu_video_verbose;

static int video_level_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(arg1, arg2)
    int value = tb321fu_video_level();
    const int error = sysctl_handle_int(oidp, &value, 0, req);
    if (error || !req->newptr) return error;
    return tb321fu_video_request(value);
}
static int video_codecs_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(arg1, arg2)
    int value = tb321fu_video_codecs;
    const int error = sysctl_handle_int(oidp, &value, 0, req);
    if (error || !req->newptr) return error;
    if (value < 0 || value > 15) return EINVAL;
    tb321fu_video_codecs = value;
    return 0;
}
static int video_report_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
    const size_t size = 8192;
    char *text = IOMallocData(size);
    if (!text) return ENOMEM;
    const unsigned used = tb321fu_video_report(text, size);
    text[used < size ? used : size - 1] = 0;
    const int error = SYSCTL_OUT(req, text, strlen(text) + 1);
    IOFreeData(text, size);
    return error;
}
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_video, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, video_level_sysctl, "I",
            "Video decoder: level reached, write 1 to 6 to go up to it");
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_video_codecs, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, video_codecs_sysctl, "I",
            "Video decoder: codecs offered (1 H.264, 2 HEVC, 4 VP9, 8 AV1)");
SYSCTL_INT(_kern, OID_AUTO, tb321fu_video_verbose, CTLFLAG_RW | CTLFLAG_LOCKED, &tb321fu_video_verbose, 0,
           "Video decoder: more in the log");
SYSCTL_PROC(_hw, OID_AUTO, tb321fu_video, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED, NULL, 0, video_report_sysctl, "A",
            "Video decoder: status");
