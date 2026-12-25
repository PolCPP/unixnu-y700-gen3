// SPDX-License-Identifier: BSD-2-Clause-Patent
// Level 4: the small clips of Tb321fuVideoClips.h through the decoder, from memory, as a V4L2 client would (IrisMedia.h), each
// picture's visible rows hashed and compared with the sum a software decoder gave on the Mac. No VideoToolbox, no program.
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <kern/clock.h>
#include <string.h>
extern "C" {
#include <libkern/crypto/sha2.h>
}
#include "IrisMedia.h"
#include "Tb321fuVideo.h"
#include "Tb321fuVideoClips.h"

namespace {
enum : uint32_t {
    GFmt = 4, SFmt = 5, Reqbufs = 8, Querybuf = 9, Streamon = 18, Streamoff = 19, GCtrl = 27, DecoderCmd = 96,
    Capture = 9, Output = 10, UserPtr = 2, MinBuffers = 0x00980927,
    KindError = 0, KindBuffer = 1, KindEvent = 2, SourceChange = 5, Eos = 2, FlagError = 0x40, FlagLast = 0x00100000,
};
struct V4l2Buffer {
    uint32_t index, type, bytesused, flags, field, pad0;
    int64_t sec, usec;
    uint8_t timecode[16];
    uint32_t sequence, memory;
    uint64_t m;
    uint32_t length, reserved2, request_fd, pad1;
    struct { uint32_t bytesused, length; uint64_t m; uint32_t data_offset, reserved[11]; } plane;
};
static_assert(sizeof(V4l2Buffer) == 88 + 64, "v4l2_buffer + v4l2_plane");
struct V4l2Format {
    uint32_t type, pad, width, height, pixelformat, field, colorspace;
    struct { uint32_t sizeimage, bytesperline; uint16_t reserved[6]; } planes[8];
    uint8_t num_planes, flags, rest[208 - 28 - 160 - 2];
};
static_assert(sizeof(V4l2Format) == 208, "v4l2_format");

constexpr unsigned Clips = sizeof kTb321fuVideoClips / sizeof *kTb321fuVideoClips, Inputs = 4, MaxCaptures = 32, Events = 128;
constexpr unsigned StepMs = 1500, ClipMs = 15000;   // longest wait for anything to happen, and for a whole clip

struct Event { uint32_t kind, type, index, bytes, flags; };
struct Plane { IOBufferMemoryDescriptor *memory; uint32_t length; bool queued; };
struct Result { uint32_t pictures, right, flagged, ms; int stage, error; bool ran; };

// One test at a time (the level's thread); the events of a session that is gone carry its number and are passed over.
IOLock *gLock;
uint32_t gSession;
Event gEvents[Events];
unsigned gHead, gTail;
bool gLost;
Result gResults[Clips];

void sink(void *, const uint8_t *event, uint32_t size)
{
    Event e = {};
    uint32_t session;
    if (size < 8) return;
    memcpy(&e.kind, event, 4);
    memcpy(&session, event + 4, 4);
    if (e.kind == KindBuffer) {
        V4l2Buffer b;
        if (size < 8 + sizeof b) return;
        memcpy(&b, event + 8, sizeof b);
        e.type = b.type; e.index = b.index; e.bytes = b.plane.bytesused; e.flags = b.flags;
    } else if (e.kind == KindEvent && size >= 12) memcpy(&e.type, event + 8, 4);
    IOLockLock(gLock);
    if (session == gSession) {
        if (gHead - gTail < Events) gEvents[gHead++ % Events] = e;
        else gLost = true;
        IOLockWakeup(gLock, &gEvents, true);
    }
    IOLockUnlock(gLock);
}

bool next(Event &e, unsigned ms)
{
    uint64_t deadline;
    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    IOLockLock(gLock);
    while (gHead == gTail && mach_absolute_time() < deadline) IOLockSleepDeadline(gLock, &gEvents, deadline, THREAD_UNINT);
    const bool any = gHead != gTail;
    if (any) e = gEvents[gTail++ % Events];
    IOLockUnlock(gLock);
    return any;
}

uint64_t nowMs()
{
    uint64_t ns;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000000;
}

struct Run {
    const Tb321fuVideoClip &clip;
    Result &result;
    uint32_t session = 0;
    Plane in[Inputs] = {}, out[MaxCaptures] = {};
    unsigned captures = 0;
    uint32_t stride = 0, rows = 0, unit = 0, offset = 0;
    bool capturing = false, stopped = false;

    bool fail(int stage, int error) { if (!result.stage) { result.stage = stage; result.error = error; } return false; }
    int call(uint32_t code, void *payload, uint32_t size) { return iris_media_ioctl(IrisMediaDecoder, session, code, payload, size, size); }

    bool allocate(uint32_t type, unsigned index, Plane &plane)
    {
        V4l2Buffer b = {};
        b.index = index; b.type = type; b.memory = UserPtr; b.length = 1;
        const int r = call(Querybuf, &b, sizeof b);
        if (r || !b.plane.length) return fail(5, r);
        plane.length = b.plane.length;
        plane.memory = IOBufferMemoryDescriptor::inTaskWithOptions(
            kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPageable), plane.length, 16384);
        if (!plane.memory) return fail(6, 0);
        if (plane.memory->prepare() != kIOReturnSuccess) { plane.memory->release(); plane.memory = nullptr; return fail(6, 1); }
        bzero(plane.memory->getBytesNoCopy(), plane.length);
        return true;
    }
    int queue(uint32_t type, unsigned index, Plane &plane, uint32_t bytes, int64_t stamp)
    {
        V4l2Buffer b = {};
        b.index = index; b.type = type; b.memory = UserPtr; b.length = 1; b.sec = stamp;
        b.plane.bytesused = bytes; b.plane.length = plane.length;
        const int r = iris_media_qbuf(IrisMediaDecoder, session, &b, plane.memory);
        plane.queued = !r;
        return r;
    }

    bool start()
    {
        V4l2Format f = {};
        f.type = Output; f.width = clip.width; f.height = clip.height; f.pixelformat = clip.fourcc; f.num_planes = 1;
        int r = call(SFmt, &f, sizeof f);
        if (r) return fail(2, r);
        uint32_t request[5] = {Inputs, Output, UserPtr, 0, 0};
        r = call(Reqbufs, request, sizeof request);
        if (r || request[0] != Inputs) return fail(3, r);
        for (unsigned i = 0; i < Inputs; ++i) if (!allocate(Output, i, in[i])) return false;
        uint32_t type = Output;
        r = call(Streamon, &type, 4);
        return r ? fail(4, r) : true;
    }
    // The stream's own size and depth are known: picture buffers for them.
    bool setUpCapture()
    {
        V4l2Format f = {};
        f.type = Capture;
        int r = call(GFmt, &f, sizeof f);
        if (r) return fail(7, r);
        stride = f.planes[0].bytesperline;
        rows = f.height;
        const bool ten = f.pixelformat == 0x30313050;   // 'P010'
        if (ten != (clip.tenBit != 0) || stride < clip.width * (ten ? 2 : 1) || rows < clip.height ||
            uint64_t(stride) * rows * 3 / 2 > f.planes[0].sizeimage) return fail(8, int(f.pixelformat));
        uint32_t control[2] = {MinBuffers, 0};
        captures = call(GCtrl, control, sizeof control) ? 8 : control[1] + 2;
        if (captures > MaxCaptures) captures = MaxCaptures;
        uint32_t request[5] = {captures, Capture, UserPtr, 0, 0};
        r = call(Reqbufs, request, sizeof request);
        if (r || !request[0] || request[0] > MaxCaptures) return fail(9, r);
        captures = request[0];
        for (unsigned i = 0; i < captures; ++i) {
            if (!allocate(Capture, i, out[i])) return false;
            if ((r = queue(Capture, i, out[i], 0, 0))) return fail(10, r);
        }
        uint32_t type = Capture;
        r = call(Streamon, &type, 4);
        if (r) return fail(11, r);
        capturing = true;
        return true;
    }
    bool feed()
    {
        for (unsigned i = 0; i < Inputs && unit < clip.units; ++i) {
            if (in[i].queued) continue;
            const uint32_t bytes = clip.sizes[unit];
            if (bytes > in[i].length) return fail(12, int(bytes));
            memcpy(in[i].memory->getBytesNoCopy(), clip.bytes + offset, bytes);
            const int r = queue(Output, i, in[i], bytes, int64_t(unit) + 1);
            if (r) return fail(13, r);
            offset += bytes;
            ++unit;
        }
        if (unit == clip.units && capturing && !stopped) {
            uint32_t stop[18] = {1};
            const int r = call(DecoderCmd, stop, sizeof stop);
            if (r) return fail(14, r);
            stopped = true;
        }
        return true;
    }
    void picture(const Plane &plane)
    {
        // The VPU wrote past the caches: the lines of an earlier look at this memory go first.
        plane.memory->performOperation(kIOMemoryIncoherentIOFlush, 0, plane.length);
        const uint8_t *bytes = static_cast<const uint8_t *>(plane.memory->getBytesNoCopy());
        const uint32_t row = clip.width * (clip.tenBit ? 2 : 1);
        SHA256_CTX hash;
        SHA256_Init(&hash);
        for (uint32_t y = 0; y < clip.height; ++y) SHA256_Update(&hash, bytes + uint64_t(y) * stride, row);
        for (uint32_t y = 0; y < clip.height / 2; ++y) SHA256_Update(&hash, bytes + uint64_t(stride) * (rows + y), row);
        uint8_t digest[32];
        SHA256_Final(digest, &hash);
        uint64_t sum = 0;
        for (unsigned i = 0; i < 8; ++i) sum = sum << 8 | digest[i];
        if (result.pictures < clip.pictures && sum == clip.sums[result.pictures]) ++result.right;
        ++result.pictures;
    }
    bool decode()
    {
        const uint64_t limit = nowMs() + ClipMs;
        for (;;) {
            if (!feed()) return false;
            Event e;
            if (gLost) return fail(15, 0);
            if (!next(e, StepMs) || nowMs() > limit) return fail(16, int(unit));
            if (e.kind == KindError) return fail(17, 0);
            if (e.kind == KindEvent) {
                if (e.type == SourceChange && !capturing && !setUpCapture()) return false;
                if (e.type == Eos) return true;
                continue;
            }
            if (e.type == Output) { if (e.index < Inputs) in[e.index].queued = false; continue; }
            if (e.index >= captures) continue;
            out[e.index].queued = false;
            if (e.flags & FlagError) ++result.flagged;
            else if (e.bytes) picture(out[e.index]);
            if (e.flags & FlagLast) return true;
            const int r = queue(Capture, e.index, out[e.index], 0, 0);
            if (r) return fail(18, r);
        }
    }
    void run()
    {
        const uint64_t begun = nowMs();
        int r = iris_media_open(IrisMediaDecoder, &session);
        if (r) { fail(1, r); return; }
        IOLockLock(gLock);
        gSession = session; gHead = gTail = 0; gLost = false;
        IOLockUnlock(gLock);
        iris_media_tap(IrisMediaDecoder, session, sink, nullptr);
        if (start()) decode();
        IOLockLock(gLock);
        gSession = 0;
        IOLockUnlock(gLock);
        uint32_t type = Output;
        call(Streamoff, &type, 4);
        type = Capture;
        call(Streamoff, &type, 4);
        iris_media_close(IrisMediaDecoder, session);   // the VPU's mappings go before the memory
        for (Plane &p : in) release(p);
        for (Plane &p : out) release(p);
        result.ms = uint32_t(nowMs() - begun);
    }
    static void release(Plane &p) { if (p.memory) { p.memory->complete(); p.memory->release(); p.memory = nullptr; } }
};
bool good(const Tb321fuVideoClip &clip, const Result &r)
{
    return r.ran && !r.stage && !r.flagged && r.pictures == clip.pictures && r.right == clip.pictures;
}
}  // namespace

int tb321fu_video_passed;   // the codecs all of whose clips came out right

int tb321fu_video_selftest(char *text, size_t size)
{
    text[0] = 0;
    if (!gLock && !(gLock = IOLockAlloc())) { strlcpy(text, "memory", size); return int(Clips); }
    int failed = 0, passed = Tb321fuVideoH264 | Tb321fuVideoHevc | Tb321fuVideoVp9 | Tb321fuVideoAv1;
    for (unsigned i = 0; i < Clips; ++i) {
        const Tb321fuVideoClip &clip = kTb321fuVideoClips[i];
        gResults[i] = {};
        Run *run = new Run{clip, gResults[i]};
        if (!run) { strlcpy(text, "memory", size); return int(Clips); }
        run->run();
        delete run;
        gResults[i].ran = true;
        const Result &r = gResults[i];
        IOLog("tb321fu video: clip %s: %u of %u pictures right, %u out, %u flagged, %u ms, stage %d (%d)\n", clip.name, r.right,
              clip.pictures, r.pictures, r.flagged, r.ms, r.stage, r.error);
        if (good(clip, r)) continue;
        passed &= ~int(clip.codec);
        if (clip.codec & (Tb321fuVideoVp9 | Tb321fuVideoAv1)) continue;   // an extra: it only stays switched off
        if (!failed++) snprintf(text, size, "%s %u/%u, stage %d (%d)", clip.name, r.right, clip.pictures, r.stage, r.error);
    }
    tb321fu_video_passed = passed;
    return failed;
}

void tb321fu_video_selftest_report(char *text, size_t size)
{
    size_t used = strlcpy(text, "clips:", size);
    for (unsigned i = 0; i < Clips && used < size; ++i) {
        const Result &r = gResults[i];
        const int n = r.ran ? snprintf(text + used, size - used, " %s %u/%u%s", kTb321fuVideoClips[i].name, r.right,
                                       kTb321fuVideoClips[i].pictures, good(kTb321fuVideoClips[i], r) ? "" : " WRONG")
                            : snprintf(text + used, size - used, " %s -", kTb321fuVideoClips[i].name);
        if (n > 0) used += size_t(n);
    }
    strlcat(text, "\n", size);
}
