// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// The Bluetooth firmware, from the add-on the payload carries (the tablet's own files, never published). The add-on is given back when
// launchd starts, so both images are copied out before that.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <IOKit/IOLib.h>

int tb710fu_fw_open_addon_path(const char *path, void **handle, uint64_t *size);
int tb710fu_fw_read(void *handle, uint64_t offset, void *to, size_t length);
void tb710fu_fw_close(void *handle);

// btqca asks for the second one by the board's number and then, as here, by this name.
static struct { const char *name, *path; uint8_t *data; size_t size; } files[] = {
    {"hmtbtfw20.tlv", "EFI/UniXNU/firmware/Bluetooth/hmtbtfw20.tlv", NULL, 0},
    {"hmtnv20.bin", "EFI/UniXNU/firmware/Bluetooth/hmtnv20.bin", NULL, 0},
};

int tb321fu_bt_fw_load(void);
int tb321fu_bt_fw_load(void)
{
    for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        void *handle = NULL;
        uint64_t size = 0;
        int error = tb710fu_fw_open_addon_path(files[i].path, &handle, &size);
        if (error) return error;
        uint8_t *data = size && size < (1u << 20) ? IOMallocData((size_t)size) : NULL;
        error = data ? tb710fu_fw_read(handle, 0, data, (size_t)size) : ENOMEM;
        tb710fu_fw_close(handle);
        if (error) {
            if (data) IOFreeData(data, (size_t)size);
            return error;
        }
        files[i].data = data;
        files[i].size = (size_t)size;
    }
    return 0;
}

int tb321fu_bt_fw_read(const char *name, const uint8_t **data, size_t *size);
void tb321fu_bt_fw_release(const uint8_t *data, size_t size);
int tb321fu_bt_fw_read(const char *name, const uint8_t **data, size_t *size)
{
    if (!strncmp(name, "qca/", 4)) name += 4;
    for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        if (strcmp(name, files[i].name) || !files[i].data) continue;
        *data = files[i].data;
        *size = files[i].size;
        return 0;
    }
    return -ENOENT;
}
void tb321fu_bt_fw_release(const uint8_t *data __unused, size_t size __unused) {}
