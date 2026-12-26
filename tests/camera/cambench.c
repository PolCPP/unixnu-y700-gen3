// SPDX-License-Identifier: BSD-2-Clause-Patent
// cambench - runs lists of camera steps (package/camera/Tb321fuCamera.h) that come in as lines, one step a line, a list ends at "go".
// r ADDR | w ADDR VALUE | u ADDR MASK VALUE | p ADDR MASK VALUE MS | d US | s NAME OFFSET VALUE | m BYTES | f | e INDEX | l NAME LEVEL
// Answers "ok N" or "bad N ERROR" and then every step's result; "get FILE OFFSET BYTES" writes picture memory to a file.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include "../../package/camera/Tb321fuCamera.h"
static struct tb321fu_camera_step steps[TB321FU_CAMERA_STEPS];
int main(void)
{
    const int fd = open("/dev/tb321fu-camera", O_RDONLY);
    if (fd < 0) { printf("no bench: %s\n", strerror(errno)); return 1; }
    char line[256], name[16], file[200];
    unsigned n = 0;
    unsigned long long a; unsigned b, c, d;
    puts("ready"); fflush(stdout);
    while (fgets(line, sizeof line, stdin)) {
        struct tb321fu_camera_step s = {0};
        if (!strncmp(line, "go", 2)) {
            struct tb321fu_camera_run run = {(uint64_t)(uintptr_t)steps, n, 0, 0, 0};
            if (ioctl(fd, TB321FU_CAMERA_RUN, &run)) printf("bad 0 %d\n", errno);
            else printf(run.error ? "bad %u %d" : "ok %u", run.done, run.error);
            for (unsigned i = 0; i < n; ++i) printf(" %x", steps[i].result);
            puts(""); fflush(stdout); n = 0;
            continue;
        }
        if (sscanf(line, "get %199s %llx %x", file, &a, &b) == 3) {
            const int out = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            static char part[1 << 20];
            unsigned done = 0;
            while (out >= 0 && done < b) {
                const ssize_t got = pread(fd, part, b - done < sizeof part ? b - done : sizeof part, (off_t)(a + done));
                if (got <= 0 || write(out, part, (size_t)got) != got) break;
                done += (unsigned)got;
            }
            if (out >= 0) close(out);
            printf("got %u\n", done); fflush(stdout);
            continue;
        }
        if (sscanf(line, "r %llx", &a) == 1) s = (struct tb321fu_camera_step){.code = Tb321fuCameraRead, .address = a};
        else if (sscanf(line, "w %llx %x", &a, &b) == 2) s = (struct tb321fu_camera_step){.code = Tb321fuCameraWrite, .address = a, .value = b};
        else if (sscanf(line, "u %llx %x %x", &a, &b, &c) == 3) s = (struct tb321fu_camera_step){.code = Tb321fuCameraUpdate, .address = a, .mask = b, .value = c};
        else if (sscanf(line, "p %llx %x %x %u", &a, &b, &c, &d) == 4) s = (struct tb321fu_camera_step){.code = Tb321fuCameraPoll, .address = a, .mask = b, .value = c, .result = d};
        else if (sscanf(line, "d %u", &b) == 1) s = (struct tb321fu_camera_step){.code = Tb321fuCameraWait, .value = b};
        else if (sscanf(line, "s %15s %u %x", name, &b, &c) == 3) { s = (struct tb321fu_camera_step){.code = Tb321fuCameraSupply, .mask = b, .value = c}; memcpy(s.name, name, 8); }
        else if (sscanf(line, "l %15s %u", name, &b) == 2) { s = (struct tb321fu_camera_step){.code = Tb321fuCameraLevel, .value = b}; memcpy(s.name, name, 8); }
        else if (sscanf(line, "m %x", &b) == 1) s = (struct tb321fu_camera_step){.code = Tb321fuCameraMemory, .value = b};
        else if (sscanf(line, "e %llx", &a) == 1) s = (struct tb321fu_camera_step){.code = Tb321fuCameraFault, .address = a};
        else if (line[0] == 'f') s.code = Tb321fuCameraFlush;
        else { printf("what? %s", line); fflush(stdout); continue; }
        if (n < TB321FU_CAMERA_STEPS) steps[n++] = s;
    }
    return 0;
}
