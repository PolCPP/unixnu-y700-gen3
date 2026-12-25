/* SPDX-License-Identifier: GPL-2.0-only */
/* Full-stack ASan+UBSan host test linking real IrisBuffers + IrisHfi + IrisSession + IrisMedia + VtHost
 * against a simulated SM8550 Iris HFI Gen2 VPU firmware and simulated IOSurfaceRootUserClient.
 * Exercises:
 *   - AV1 decode (8-bit NV12 & 10-bit P010, av1C configOBUs dedup, OPSC props, NOSHOW recycle, decode order)
 *   - VP9 decode (8-bit NV12 & 10-bit P010, vpcC, 32-align, NOSHOW recycle)
 *   - H.264 decode (avcC Annex-B conversion, NV12, drain/resume)
 *   - HEVC decode (8-bit & 10-bit hvcC, HFI_PROP_TIER preserved, P010/NV12)
 *   - IrisMedia iris-encoder direct tests (H.264 portrait stride alignment, HEVC, controls, EncCmdStop/Start, STOP pause)
 *   - VtHost H.264 encode roundtrip (encs, +enc, esup, ecop, eset, esta, Epba, efrm, ForceKeyFrame, multi-chunk Eemt, avcC, efin, LRU SurfaceRelease, einv, -enc)
 *   - VtHost HEVC encode roundtrip (+enc, esta, efrm with Annex-B EPB SPS, hvcC general_level_idc check, ecfr, einv, -enc) */
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOKitKeys.h>
#include <libkern/c++/OSString.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>

#include <atomic>
#include <map>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "QcomIrisDevice.h"
#include "IrisMedia.h"
#include "VtWire.h"
#include "Tb321fuVideo.h"
#include <functional>
extern "C" {
#include "QcomIrisCore.h"
#include "QcomIrisHfi.h"
#include "QcomIrisSession.h"
#include "QcomIrisBuffers.h"
}

using namespace vtwire;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "vthost_host: FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); fflush(stderr); abort(); } } while (0)

extern "C" {
void *vt_host_client_open(void *transport, bool (*send)(void *, const uint8_t *, uint32_t), task_t task, int pid);
bool vt_host_available(void);
void vt_host_client_close(void *host);
int vt_host_message(void *host, const uint8_t *m, uint32_t n, const uint32_t *surfaces, unsigned surfaceCount);
extern volatile uint32_t vt_host_sessions, vt_host_frames_in, vt_host_frames_out, vt_host_errors;
extern volatile uint32_t iris_media_stats[14];
}

/* ---- XNU / IOKit kernel stubs ---- */
task_t kernel_task = reinterpret_cast<task_t>(0x1);
task_t current_task(void) { return reinterpret_cast<task_t>(0x2); }
int tb321fu_video_codecs = 15, tb321fu_video_passed = 15, tb321fu_video_verbose = 1;
extern "C" kern_return_t iris_start_copy_thread(thread_continue_t entry, void *argument, thread_t *thread) { return kernel_thread_start(entry, argument, thread); }
extern "C" int proc_selfpid(void) { return 4242; }
extern "C" ipc_space_t get_task_ipcspace(task_t) { return reinterpret_cast<ipc_space_t>(0x3); }
extern "C" kern_return_t mach_port_deallocate(ipc_space_t, mach_port_name_t) { return 0; }

bool PE_parse_boot_argn(const char *arg, void *ptr, int max_len) {
    if (!strcmp(arg, "vt-direct") && max_len >= 4) {
        /* Copy mode exercises cache flushes + NV12/P010 pixel copies explicitly. */
        int v = 0;
        memcpy(ptr, &v, 4);
        return true;
    }
    return false;
}

/* ---- Simulated IOSurfaceRoot & IOSurfaceRootUserClient ---- */
struct FakeSurface {
    uint32_t id;
    uint32_t format;
    uint32_t width, height;
    uint32_t stride;
    uint32_t plane0Off, plane1Off;
    uint8_t *mem;
    size_t size;
    bool requirePort;
    int refCount;
};

static std::mutex gSurfMu;
static std::map<uint32_t, FakeSurface> gSurfaces;
static std::atomic<uint32_t> gSurfaceReleases{0};

static FakeSurface *createSurface(uint32_t id, uint32_t format, uint32_t w, uint32_t h, bool requirePort = false) {
    const uint32_t bpp = (format == cc("x420") || format == cc("xf20")) ? 2 : 1;
    const uint32_t stride = ((w * bpp) + 255u) & ~255u;
    const uint32_t hAlign = (h + 31u) & ~31u;
    const uint32_t p0 = 4096;
    const uint32_t p1 = p0 + stride * hAlign;
    const size_t total = ((p1 + stride * (hAlign / 2)) + 4095u) & ~size_t(4095);
    void *mem = nullptr;
    CHECK(posix_memalign(&mem, 4096, total) == 0);
    memset(mem, 0, total);
    FakeSurface s{id, format, w, h, stride, p0, p1, static_cast<uint8_t *>(mem), total, requirePort, 0};
    std::lock_guard<std::mutex> lk(gSurfMu);
    gSurfaces[id] = s;
    return &gSurfaces[id];
}

static void destroyAllSurfaces() {
    std::lock_guard<std::mutex> lk(gSurfMu);
    for (auto &kv : gSurfaces) free(kv.second.mem);
    gSurfaces.clear();
}

static void fillLockResult(const FakeSurface &s, void *out) {
    uint8_t *r = static_cast<uint8_t *>(out);
    memset(r, 0, 0xc68);
    auto put64 = [&](uint32_t off, uint64_t v) { memcpy(r + off, &v, 8); };
    auto put32 = [&](uint32_t off, uint32_t v) { memcpy(r + off, &v, 4); };
    put64(0x00, uint64_t(uintptr_t(s.mem)));
    put32(0x18, s.id);
    put64(0x20, s.size);
    put32(0x48, s.format);
    put32(0x58, 2);
    put64(0x88 + 0x00, s.width);
    put64(0x88 + 0x08, s.height);
    put64(0x88 + 0x18, s.plane0Off);
    put64(0x88 + 0x20, s.stride);
    put64(0x88 + 0x98 + 0x00, s.width / 2);
    put64(0x88 + 0x98 + 0x08, s.height / 2);
    put64(0x88 + 0x98 + 0x18, s.plane1Off);
    put64(0x88 + 0x98 + 0x20, s.stride);
}

class FakeSurfaceClient : public IOUserClient2022 {
public:
    bool isHolder = false;
    OSString creator;
    FakeSurfaceClient(bool holder = false) : isHolder(holder) { creator.str = "pid 4242, test"; }
    const OSMetaClass *getMetaClass() const override {
        static const OSMetaClass m{"IOSurfaceRootUserClient"};
        return &m;
    }
    OSObject *getProperty(const char *k) const override {
        if (isHolder && !strcmp(k, kIOUserClientCreatorKey)) return const_cast<OSString *>(&creator);
        return nullptr;
    }
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArgumentsOpaque *opaque) override {
        auto *a = reinterpret_cast<IOExternalMethodArguments *>(opaque);
        std::lock_guard<std::mutex> lk(gSurfMu);
        if (selector == 1) { /* SurfaceRelease */
            uint32_t id = uint32_t(a->scalarInput[0]);
            auto it = gSurfaces.find(id);
            if (it != gSurfaces.end()) {
                it->second.refCount--;
                gSurfaceReleases.fetch_add(1);
                return kIOReturnSuccess;
            }
            return kIOReturnBadArgument;
        }
        if (selector == 4) { /* SurfaceLookup */
            uint32_t id = uint32_t(a->scalarInput[0]);
            auto it = gSurfaces.find(id);
            if (it == gSurfaces.end()) return kIOReturnBadArgument;
            if (it->second.requirePort) return kIOReturnNotPermitted;
            it->second.refCount++;
            fillLockResult(it->second, a->structureOutput);
            return kIOReturnSuccess;
        }
        if (selector == 0x23) { /* SurfaceCreatePort */
            uint32_t id = uint32_t(a->scalarInput[0]);
            if (gSurfaces.find(id) == gSurfaces.end()) return kIOReturnBadArgument;
            a->scalarOutput[0] = 0x10000u + id;
            return kIOReturnSuccess;
        }
        if (selector == 0x22) { /* SurfaceLookupFromPort */
            uint32_t port = uint32_t(a->scalarInput[0]);
            uint32_t id = port >= 0x10000u ? port - 0x10000u : 0;
            auto it = gSurfaces.find(id);
            if (it == gSurfaces.end()) return kIOReturnBadArgument;
            it->second.refCount++;
            fillLockResult(it->second, a->structureOutput);
            return kIOReturnSuccess;
        }
        return kIOReturnBadArgument;
    }
};

class FakeClientIterator : public OSIterator {
public:
    FakeSurfaceClient *holder;
    bool done = false;
    explicit FakeClientIterator(FakeSurfaceClient *h) : holder(h) {}
    OSObject *getNextObject() override {
        if (done) return nullptr;
        done = true;
        return holder;
    }
};

class FakeSurfaceRoot : public IOService {
public:
    FakeSurfaceClient holder{true};
    IOReturn newUserClient(task_t, task_t, uint32_t, OSDictionary *, IOUserClient **out) override {
        *out = new FakeSurfaceClient(false);
        return kIOReturnSuccess;
    }
    OSIterator *getClientIterator() override { return new FakeClientIterator(&holder); }
};

static FakeSurfaceRoot *gSurfaceRoot;
OSDictionary *IOService::serviceMatching(const char *) { return new OSDictionary(); }
IOService *IOService::waitForMatchingService(OSDictionary *, uint64_t) {
    if (!gSurfaceRoot) gSurfaceRoot = new FakeSurfaceRoot();
    gSurfaceRoot->retain();
    return gSurfaceRoot;
}

/* ---- Simulated SM8550 Iris HFI Gen2 VPU3 firmware + QcomIrisDevice ---- */
struct MappedBuf {
    uint32_t iova;
    uint8_t *cpu;
    uint32_t bytes;
    IOMemoryDescriptor *desc;
};

struct FwBuf {
    uint32_t index;
    uint64_t addr;
    uint32_t size;
    uint32_t data_size;
    uint64_t timestamp;
};

struct FwSession {
    uint32_t id = 0;
    uint32_t codec = 0;
    bool encoder = false;
    bool inputStarted = false, outputStarted = false;
    bool sentSettingsChange = false;
    bool decodeOrder = false;
    bool sawPartialBuf = false, sawNonComvBuf = false, sawUbwcProp = false;
    bool sawFilmGrainOpsc = false, sawSuperBlockOpsc = false;
    uint32_t sawTierVal = 99;
    uint32_t sawBitrate = 0, sawGop = 0, sawFrameRate = 0, sawProfile = 99;
    uint32_t sawMaxBFrames = 99;
    uint32_t sawSignalColorInfo = 0, signalColorInfoCount = 0;
    uint32_t sawStrideScanline = 0;
    uint32_t syncFrameRequests = 0;
    uint32_t width = 0, height = 0;
    uint32_t bitDepth = (8u << 16) | 8u;
    bool emitNoshowNext = false;
    bool largeNextBitstream = false;
    bool nextFrameKey = true;
    uint32_t encodedFrames = 0;
    uint32_t decodedFrames = 0;
    std::vector<uint8_t> lastInputData;
    uint32_t lastInputBytes = 0;
    std::vector<FwBuf> pendingInputs;
    std::vector<FwBuf> freeOutputs;
};

static IOLock gDeviceLock;
static struct qcom_iris_core gCore;
static std::map<uint32_t, MappedBuf> gIovaMap;
static uint32_t gNextIova = 0x20000000u;
static std::map<uint32_t, FwSession> gFwSessions;

/* Configure test expectations for the next opened session */
static uint32_t gNextDecBitDepth = (8u << 16) | 8u;
static bool gNextEmitNoshowOnce = false;
static bool gNextLargeEnc = false;

static uint8_t *iovaToCpu(uint64_t addr, uint32_t *outSize = nullptr) {
    auto it = gIovaMap.find(uint32_t(addr));
    if (it == gIovaMap.end()) return nullptr;
    if (outSize) *outSize = it->second.bytes;
    return it->second.cpu;
}

static struct qcom_iris_session *findCoreSession(uint32_t sid) {
    for (unsigned i = 0; i < QcomIrisMaxSessions; ++i)
        if (gCore.sessions[i] && gCore.sessions[i]->session_id == sid) return gCore.sessions[i];
    return nullptr;
}

static void fwDeliver(struct qcom_iris_session *s, const void *msg, uint32_t size) {
    CHECK(qcom_iris_hfi_valid(msg, size));
    qcom_iris_session_handle(s, msg);
}

static void fwDeliverBufferDone(struct qcom_iris_session *s, uint32_t hfiType, uint32_t port,
                                uint32_t index, uint64_t addr, uint32_t dataSize, uint32_t flags,
                                uint64_t ts, uint32_t pictureType) {
    uint8_t msg[512];
    struct qcom_iris_hfi_writer w;
    qcom_iris_hfi_begin(&w, msg, sizeof msg, s->session_id, 1);
    if (pictureType) qcom_iris_hfi_add(&w, HFI_PROP_PICTURE_TYPE, 0, HFI_PAYLOAD_U32, port, 0, &pictureType, 4);
    struct qcom_iris_hfi_buffer b = {};
    b.type = hfiType; b.index = index; b.base_address = addr;
    b.data_size = dataSize; b.flags = flags; b.timestamp = ts;
    qcom_iris_hfi_add(&w, HFI_CMD_BUFFER, HFI_FW_FLAGS_SUCCESS, HFI_PAYLOAD_STRUCTURE, port, 0, &b, sizeof b);
    fwDeliver(s, msg, qcom_iris_hfi_size(&w));
}

/* Real Annex-B H.264 SPS (High 100, 1920x1080, level 4.0) + PPS + IDR / P slice */
static const uint8_t kH264Sps[] = {0x67, 0x64, 0x00, 0x28, 0xac, 0xd9, 0x40, 0x78, 0x02, 0x27, 0xe5, 0xc0, 0x44};
static const uint8_t kH264Pps[] = {0x68, 0xeb, 0xec, 0xb2, 0x2c};
static const uint8_t kH264Idr[] = {0x65, 0x88, 0x84, 0x00, 0x33, 0xff, 0xaa, 0xbb};
static const uint8_t kH264NonIdr[] = {0x41, 0x9a, 0x22, 0x11, 0x55, 0x66};

/* Real Annex-B HEVC VPS + SPS (WITH 00 00 03 emulation prevention bytes in general_constraint_indicator_flags!) + PPS + IDR/Trail.
 * SPS NAL:
 *   [0..1]   = 0x42, 0x01 (NAL type 33, nuh_temporal_id_plus1 = 1)
 *   [2]      = 0x01 (vps_id=0, max_sub_layers_minus1=0, nesting=1)
 *   [3]      = 0x01 (general_profile_space=0, tier=0, profile_idc=1 Main)
 *   [4..7]   = 0x60, 0x00, 0x00, 0x00 (compat flags) -> with EPB: 0x60, 0x00, 0x00, 0x03, 0x00!
 *   [8..13]  = 0x80, 0x00, 0x00, 0x00, 0x00, 0x00 (constraint flags) -> with EPB: 0x80, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00!
 *   [14]     = 0x78 (general_level_idc = 120 = Level 4.0!)
 */
static const uint8_t kHevcVps[] = {0x40, 0x01, 0x0c, 0x01, 0xff, 0xff, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0x80, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x78, 0xac, 0x09};
static const uint8_t kHevcSpsEpb[] = {
    0x42, 0x01, 0x01,
    0x01,                                                 /* profile_space/tier/idc = 1 */
    0x60, 0x00, 0x00, 0x03, 0x00,                         /* compat flags (EPB!) */
    0x80, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00,       /* constraint flags (2 EPBs!) */
    0x78,                                                 /* general_level_idc = 0x78 (120 = L4.0) */
    0xa0, 0x02, 0x80, 0x80, 0x2d, 0x16, 0x59, 0x59, 0xa4
};
static const uint8_t kHevcPps[] = {0x44, 0x01, 0xc1, 0x72, 0xb4, 0x62, 0x40};
static const uint8_t kHevcIdr[] = {0x26, 0x01, 0xaf, 0x08, 0x42, 0x10, 0xde, 0xad}; /* NAL type 19 = IDR_W_RADL */
static const uint8_t kHevcTrail[] = {0x02, 0x01, 0xd0, 0x11, 0x22, 0x33};          /* NAL type 1 = TRAIL_R */

static void appendStart(std::vector<uint8_t> &v, const uint8_t *nal, size_t n) {
    v.push_back(0); v.push_back(0); v.push_back(0); v.push_back(1);
    v.insert(v.end(), nal, nal + n);
}

static void fwProcessPending(struct qcom_iris_session *s, FwSession &fw) {
    if (!fw.encoder) {
        if (!fw.sentSettingsChange && !fw.pendingInputs.empty()) {
            fw.sentSettingsChange = true;
            uint8_t msg[512];
            struct qcom_iris_hfi_writer w;
            qcom_iris_hfi_begin(&w, msg, sizeof msg, s->session_id, 1);
            const uint32_t res = (fw.width << 16) | fw.height;
            const uint32_t crop[2] = {0, 0};
            const uint32_t frames = HFI_BITMASK_FRAME_MBS_ONLY_FLAG;
            const uint32_t minOut = 4;
            const uint32_t fg = 1, sb = 1;
            qcom_iris_hfi_add(&w, HFI_PROP_BITSTREAM_RESOLUTION, 0, HFI_PAYLOAD_U32, HFI_PORT_BITSTREAM, 0, &res, 4);
            qcom_iris_hfi_add(&w, HFI_PROP_CROP_OFFSETS, 0, HFI_PAYLOAD_64_PACKED, HFI_PORT_BITSTREAM, 0, crop, 8);
            qcom_iris_hfi_add(&w, HFI_PROP_LUMA_CHROMA_BIT_DEPTH, 0, HFI_PAYLOAD_U32, HFI_PORT_BITSTREAM, 0, &fw.bitDepth, 4);
            qcom_iris_hfi_add(&w, HFI_PROP_CODED_FRAMES, 0, HFI_PAYLOAD_U32, HFI_PORT_BITSTREAM, 0, &frames, 4);
            qcom_iris_hfi_add(&w, HFI_PROP_BUFFER_FW_MIN_OUTPUT_COUNT, 0, HFI_PAYLOAD_U32, HFI_PORT_BITSTREAM, 0, &minOut, 4);
            if (fw.codec == HFI_CODEC_DECODE_AV1) {
                qcom_iris_hfi_add(&w, HFI_PROP_AV1_FILM_GRAIN_PRESENT, 0, HFI_PAYLOAD_U32, HFI_PORT_BITSTREAM, 0, &fg, 4);
                qcom_iris_hfi_add(&w, HFI_PROP_AV1_SUPER_BLOCK_ENABLED, 0, HFI_PAYLOAD_U32, HFI_PORT_BITSTREAM, 0, &sb, 4);
            }
            qcom_iris_hfi_add(&w, HFI_CMD_SETTINGS_CHANGE, HFI_FW_FLAGS_SUCCESS, HFI_PAYLOAD_NONE, HFI_PORT_BITSTREAM, 0, NULL, 0);
            fwDeliver(s, msg, qcom_iris_hfi_size(&w));
            return;
        }
        while (fw.outputStarted && !fw.pendingInputs.empty() && !fw.freeOutputs.empty()) {
            if (fw.emitNoshowNext) {
                fw.emitNoshowNext = false;
                FwBuf ob = fw.freeOutputs.front();
                fw.freeOutputs.erase(fw.freeOutputs.begin());
                /* Return hidden alt-ref frame with HFI_GEN2_PICTURE_NOSHOW (non-zero size, must be recycled without error!). */
                fwDeliverBufferDone(s, HFI_BUFFER_RAW, HFI_PORT_RAW, ob.index, ob.addr, ob.size, 0,
                                    fw.pendingInputs.front().timestamp, HFI_GEN2_PICTURE_NOSHOW | HFI_GEN2_PICTURE_I);
                continue;
            }
            FwBuf ib = fw.pendingInputs.front();
            fw.pendingInputs.erase(fw.pendingInputs.begin());
            FwBuf ob = fw.freeOutputs.front();
            fw.freeOutputs.erase(fw.freeOutputs.begin());
            uint8_t *dst = iovaToCpu(ob.addr);
            if (dst && ob.size >= 64) {
                if ((fw.bitDepth & 0xffff) == 10) {
                    /* P010: top 10 bits carry pattern 0x5A00 */
                    uint16_t *w16 = reinterpret_cast<uint16_t *>(dst);
                    for (uint32_t k = 0; k < 32; ++k) w16[k] = 0x5A00u;
                } else {
                    memset(dst, 0x5A, 64);
                }
            }
            fw.decodedFrames++;
            fwDeliverBufferDone(s, HFI_BUFFER_BITSTREAM, HFI_PORT_BITSTREAM, ib.index, ib.addr, 0, 0, ib.timestamp, 0);
            fwDeliverBufferDone(s, HFI_BUFFER_RAW, HFI_PORT_RAW, ob.index, ob.addr, ob.size, 0, ib.timestamp, HFI_GEN2_PICTURE_IDR);
        }
    } else {
        while (fw.inputStarted && fw.outputStarted && !fw.pendingInputs.empty() && !fw.freeOutputs.empty()) {
            FwBuf ib = fw.pendingInputs.front();
            fw.pendingInputs.erase(fw.pendingInputs.begin());
            FwBuf ob = fw.freeOutputs.front();
            fw.freeOutputs.erase(fw.freeOutputs.begin());
            const bool isHevc = fw.codec == HFI_CODEC_ENCODE_HEVC;
            const bool key = fw.encodedFrames == 0 || fw.nextFrameKey;
            fw.nextFrameKey = false;
            std::vector<uint8_t> bs;
            if (fw.encodedFrames == 0) {
                if (isHevc) {
                    appendStart(bs, kHevcVps, sizeof kHevcVps);
                    appendStart(bs, kHevcSpsEpb, sizeof kHevcSpsEpb);
                    appendStart(bs, kHevcPps, sizeof kHevcPps);
                } else {
                    appendStart(bs, kH264Sps, sizeof kH264Sps);
                    appendStart(bs, kH264Pps, sizeof kH264Pps);
                }
            }
            if (isHevc) {
                appendStart(bs, key ? kHevcIdr : kHevcTrail, key ? sizeof kHevcIdr : sizeof kHevcTrail);
            } else {
                std::vector<uint8_t> slice(key ? kH264Idr : kH264NonIdr,
                                           (key ? kH264Idr : kH264NonIdr) + (key ? sizeof kH264Idr : sizeof kH264NonIdr));
                if (fw.largeNextBitstream) {
                    fw.largeNextBitstream = false;
                    slice.resize(24000, 0x42);
                }
                appendStart(bs, slice.data(), slice.size());
            }
            uint8_t *dst = iovaToCpu(ob.addr);
            CHECK(dst && bs.size() <= ob.size);
            memcpy(dst, bs.data(), bs.size());
            fw.encodedFrames++;
            fwDeliverBufferDone(s, HFI_BUFFER_RAW, HFI_PORT_RAW, ib.index, ib.addr, 0, 0, ib.timestamp, 0);
            fwDeliverBufferDone(s, HFI_BUFFER_BITSTREAM, HFI_PORT_BITSTREAM, ob.index, ob.addr, uint32_t(bs.size()), 0,
                                ib.timestamp, key ? HFI_GEN2_PICTURE_IDR : HFI_GEN2_PICTURE_P);
        }
    }
}

bool QcomIrisDeviceReady(void) { return true; }
IOLock *QcomIrisDeviceLock(void) { return &gDeviceLock; }
struct qcom_iris_core *QcomIrisDeviceCore(void) { return &gCore; }

int QcomIrisDeviceMap(IOMemoryDescriptor *memory, uint64_t offset, uint64_t length, QcomIrisBuffer *b) {
    memset(b, 0, sizeof *b);
    b->memory = memory;
    b->offset = offset;
    b->bytes = length;
    b->iova = gNextIova;
    gNextIova += uint32_t(((length + 0x10000u) & ~0xfffu));
    gIovaMap[b->iova] = {b->iova, memory->backing + offset, uint32_t(length), memory};
    return 0;
}
void QcomIrisDeviceRelease(QcomIrisBuffer *b) {
    gIovaMap.erase(b->iova);
    memset(b, 0, sizeof *b);
}
int QcomIrisDeviceAllocateInternal(uint32_t bytes, uint64_t *device_addr, void **handle) {
    uint32_t *h = static_cast<uint32_t *>(malloc(sizeof(uint32_t)));
    *h = gNextIova;
    *device_addr = gNextIova;
    gNextIova += (bytes + 0x10000u) & ~0xfffu;
    *handle = h;
    return 0;
}
void QcomIrisDeviceReleaseInternal(void *handle) { free(handle); }
static std::mutex gFwCmdMu;
static std::condition_variable gFwCmdCv;
static std::vector<std::vector<uint8_t>> gFwCmdQueue;
static bool gFwThreadStarted = false;
static bool gFwThreadStop = false;
static pthread_t gFwThread;

static void fwHandleCmd(const void *message, uint32_t size);

static void *fwThreadMain(void *) {
    for (;;) {
        std::vector<uint8_t> cmd;
        {
            std::unique_lock<std::mutex> lk(gFwCmdMu);
            gFwCmdCv.wait(lk, [&] { return gFwThreadStop || !gFwCmdQueue.empty(); });
            if (gFwThreadStop && gFwCmdQueue.empty()) break;
            cmd = std::move(gFwCmdQueue.front());
            gFwCmdQueue.erase(gFwCmdQueue.begin());
        }
        IOLockLock(&gDeviceLock);
        fwHandleCmd(cmd.data(), uint32_t(cmd.size()));
        IOLockUnlock(&gDeviceLock);
    }
    return nullptr;
}

static void startFwThread() {
    if (!gFwThreadStarted) {
        gFwThreadStarted = true;
        CHECK(pthread_create(&gFwThread, nullptr, fwThreadMain, nullptr) == 0);
    }
}

static void stopFwThread() {
    if (gFwThreadStarted) {
        {
            std::lock_guard<std::mutex> lk(gFwCmdMu);
            gFwThreadStop = true;
        }
        gFwCmdCv.notify_all();
        pthread_join(gFwThread, nullptr);
        gFwThreadStarted = false;
    }
}

bool QcomIrisDeviceWait(struct qcom_iris_session *s, unsigned ms) {
    uint64_t deadline = 0;
    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    while (!s->responded) {
        if (IOLockSleepDeadline(&gDeviceLock, s, deadline, THREAD_UNINT) == THREAD_TIMED_OUT) break;
    }
    return s->responded;
}
void QcomIrisDeviceSignal(struct qcom_iris_session *s) {
    IOLockWakeup(&gDeviceLock, s, false);
}

int QcomIrisDeviceSend(const void *message, uint32_t size) {
    CHECK(qcom_iris_hfi_valid(message, size));
    startFwThread();
    {
        std::lock_guard<std::mutex> lk(gFwCmdMu);
        const uint8_t *p = static_cast<const uint8_t *>(message);
        gFwCmdQueue.emplace_back(p, p + size);
    }
    gFwCmdCv.notify_all();
    return 0;
}

static void fwHandleCmd(const void *message, uint32_t size) {
    (void)size;
    const auto *hdr = static_cast<const struct qcom_iris_hfi_header *>(message);
    for (const struct qcom_iris_hfi_packet *p = qcom_iris_hfi_next(message, NULL); p; p = qcom_iris_hfi_next(message, p)) {
        if (p->type == HFI_CMD_OPEN) {
            const uint32_t sid = p->payload[0];
            FwSession fw;
            fw.id = sid;
            fw.bitDepth = gNextDecBitDepth;
            fw.emitNoshowNext = gNextEmitNoshowOnce;
            fw.largeNextBitstream = gNextLargeEnc;
            gFwSessions[sid] = fw;
            continue;
        }
        auto it = gFwSessions.find(hdr->session_id);
        if (it == gFwSessions.end()) continue;
        FwSession &fw = it->second;
        struct qcom_iris_session *s = findCoreSession(hdr->session_id);
        if (!s) continue;
        switch (p->type) {
        case HFI_PROP_CODEC:
            fw.codec = p->payload[0];
            fw.encoder = (fw.codec == HFI_CODEC_ENCODE_AVC || fw.codec == HFI_CODEC_ENCODE_HEVC);
            break;
        case HFI_PROP_BITSTREAM_RESOLUTION:
            fw.width = p->payload[0] >> 16;
            fw.height = p->payload[0] & 0xffff;
            break;
        case HFI_PROP_LINEAR_STRIDE_SCANLINE:
            fw.sawStrideScanline = p->payload[0];
            break;
        case 0x0300015b: /* HFI_PROP_DECODE_ORDER_OUTPUT */
            fw.decodeOrder = p->payload[0] != 0;
            break;
        case HFI_PROP_UBWC_STRIDE_SCANLINE:
            fw.sawUbwcProp = true;
            break;
        case HFI_PROP_AV1_FILM_GRAIN_PRESENT:
            if (p->port == HFI_PORT_RAW) fw.sawFilmGrainOpsc = p->payload[0] != 0;
            break;
        case HFI_PROP_AV1_SUPER_BLOCK_ENABLED:
            if (p->port == HFI_PORT_RAW) fw.sawSuperBlockOpsc = p->payload[0] != 0;
            break;
        case HFI_PROP_TIER:
            fw.sawTierVal = p->payload[0];
            break;
        case HFI_PROP_TOTAL_BITRATE:
            fw.sawBitrate = p->payload[0];
            break;
        case HFI_PROP_MAX_GOP_FRAMES:
            fw.sawGop = p->payload[0];
            break;
        case HFI_PROP_FRAME_RATE:
            fw.sawFrameRate = p->payload[0];
            break;
        case HFI_PROP_PROFILE:
            fw.sawProfile = p->payload[0];
            break;
        case HFI_PROP_MAX_B_FRAMES:
            fw.sawMaxBFrames = p->payload[0];
            break;
        case HFI_PROP_SIGNAL_COLOR_INFO:
            if (fw.encoder) {
                CHECK(p->port == HFI_PORT_RAW);
                CHECK(p->payload_info == HFI_PAYLOAD_32_PACKED);
                CHECK(!fw.inputStarted);
            }
            fw.sawSignalColorInfo = p->payload[0];
            fw.signalColorInfoCount++;
            break;
        case HFI_PROP_REQUEST_SYNC_FRAME:
            fw.syncFrameRequests++;
            fw.nextFrameKey = true;
            break;
        case HFI_CMD_START:
            if ((!fw.encoder && p->port == HFI_PORT_BITSTREAM) || (fw.encoder && p->port == HFI_PORT_RAW))
                fw.inputStarted = true;
            else
                fw.outputStarted = true;
            fwProcessPending(s, fw);
            break;
        case HFI_CMD_RESUME:
            fwProcessPending(s, fw);
            break;
        case HFI_CMD_STOP: {
            if ((!fw.encoder && p->port == HFI_PORT_BITSTREAM) || (fw.encoder && p->port == HFI_PORT_RAW))
                fw.inputStarted = false;
            else if ((!fw.encoder && p->port == HFI_PORT_RAW) || (fw.encoder && p->port == HFI_PORT_BITSTREAM))
                fw.outputStarted = false;
            uint8_t msg[128];
            struct qcom_iris_hfi_writer w;
            qcom_iris_hfi_begin(&w, msg, sizeof msg, s->session_id, 1);
            qcom_iris_hfi_add(&w, HFI_CMD_STOP, HFI_FW_FLAGS_SUCCESS, HFI_PAYLOAD_NONE, p->port, 0, NULL, 0);
            fwDeliver(s, msg, qcom_iris_hfi_size(&w));
            break;
        }
        case HFI_CMD_CLOSE: {
            uint8_t msg[128];
            struct qcom_iris_hfi_writer w;
            qcom_iris_hfi_begin(&w, msg, sizeof msg, s->session_id, 1);
            qcom_iris_hfi_add(&w, HFI_CMD_CLOSE, HFI_FW_FLAGS_SUCCESS, HFI_PAYLOAD_NONE, HFI_PORT_NONE, 0, NULL, 0);
            fwDeliver(s, msg, qcom_iris_hfi_size(&w));
            gFwSessions.erase(it);
            break;
        }
        case HFI_CMD_DRAIN: {
            uint8_t msg[256];
            struct qcom_iris_hfi_writer w;
            qcom_iris_hfi_begin(&w, msg, sizeof msg, s->session_id, 1);
            qcom_iris_hfi_add(&w, HFI_CMD_DRAIN, HFI_FW_FLAGS_SUCCESS, HFI_PAYLOAD_NONE, p->port, 0, NULL, 0);
            fwDeliver(s, msg, qcom_iris_hfi_size(&w));
            fwProcessPending(s, fw);
            if (!fw.freeOutputs.empty()) {
                FwBuf ob = fw.freeOutputs.front();
                fw.freeOutputs.erase(fw.freeOutputs.begin());
                const uint32_t outPort = fw.encoder ? HFI_PORT_BITSTREAM : HFI_PORT_RAW;
                const uint32_t outType = fw.encoder ? HFI_BUFFER_BITSTREAM : HFI_BUFFER_RAW;
                fwDeliverBufferDone(s, outType, outPort, ob.index, ob.addr, 0, HFI_BUF_FW_FLAG_LAST, 0, 0);
            }
            break;
        }
        case HFI_CMD_BUFFER: {
            struct qcom_iris_hfi_buffer b;
            memcpy(&b, p->payload, sizeof b);
            if (b.type == HFI_BUFFER_PARTIAL_DATA) fw.sawPartialBuf = true;
            if (b.type == HFI_BUFFER_NON_COMV) fw.sawNonComvBuf = true;
            if (b.flags & HFI_BUF_HOST_FLAG_RELEASE) {
                fwDeliverBufferDone(s, b.type, p->port, b.index, b.base_address, 0, HFI_BUF_FW_FLAG_RELEASE_DONE, 0, 0);
                break;
            }
            const bool isClientIn = fw.encoder ? (b.type == HFI_BUFFER_RAW) : (b.type == HFI_BUFFER_BITSTREAM);
            const bool isClientOut = fw.encoder ? (b.type == HFI_BUFFER_BITSTREAM) : (b.type == HFI_BUFFER_RAW);
            if (isClientIn) {
                if (uint8_t *src = iovaToCpu(b.base_address)) {
                    fw.lastInputBytes = b.data_size;
                    fw.lastInputData.assign(src, src + b.data_size);
                }
                fw.pendingInputs.push_back({b.index, b.base_address, b.buffer_size, b.data_size, b.timestamp});
                fwProcessPending(s, fw);
            } else if (isClientOut) {
                fw.freeOutputs.push_back({b.index, b.base_address, b.buffer_size, 0, 0});
                fwProcessPending(s, fw);
            }
            break;
        }
        default: break;
        }
    }
}

/* Core stubs (real session table on gCore) */
extern "C" {
int qcom_iris_core_get(struct qcom_iris_core *) { return 0; }
void qcom_iris_core_put(struct qcom_iris_core *) {}
int qcom_iris_core_init(struct qcom_iris_core *c) { c->state = QcomIrisCoreInit; c->num_vpp_pipe = 4; return 0; }
uint32_t qcom_iris_core_session_id(struct qcom_iris_core *c) { return ++c->next_session_id; }
int qcom_iris_core_add_session(struct qcom_iris_core *c, struct qcom_iris_session *s) {
    for (unsigned i = 0; i < QcomIrisMaxSessions; ++i)
        if (!c->sessions[i]) { c->sessions[i] = s; return 0; }
    return -16;
}
void qcom_iris_core_remove_session(struct qcom_iris_core *c, struct qcom_iris_session *s) {
    for (unsigned i = 0; i < QcomIrisMaxSessions; ++i)
        if (c->sessions[i] == s) c->sessions[i] = nullptr;
}
}

/* ---- Simulated guest VideoToolbox transport ---- */
struct GuestMsg {
    Header h;
    std::vector<uint8_t> raw;
};

struct GuestHarness {
    void *host = nullptr;
    std::mutex mu;
    std::condition_variable cv;
    std::vector<GuestMsg> received;
    uint64_t nextReq = 1;
    uint32_t nextPoolSurfaceId = 100;
    uint32_t poolFormat = 875704438; /* '420v' */
    uint32_t poolWidth = 1920, poolHeight = 1080;
    uint32_t dbufCount = 0, demtCount = 0, demtDropCount = 0, efdsCount = 0, eemtCount = 0, epbaCount = 0;
    std::vector<uint8_t> lastEpbaRaw;
    std::vector<uint8_t> lastEfdsRecord;
    std::vector<uint8_t> assembledEemtSbuf;
    std::vector<uint8_t> lastEemtSbuf;
    int32_t lastEemtErr = 0;
    uint32_t eemtChunks = 0;

    void resetStats() {
        std::lock_guard<std::mutex> lk(mu);
        received.clear();
        dbufCount = demtCount = demtDropCount = efdsCount = eemtCount = epbaCount = eemtChunks = 0;
        lastEpbaRaw.clear();
        lastEfdsRecord.clear();
        assembledEemtSbuf.clear();
        lastEemtSbuf.clear();
        lastEemtErr = 0;
    }

    static bool onHostSend(void *ctx, const uint8_t *bytes, uint32_t size) {
        auto *self = static_cast<GuestHarness *>(ctx);
        Header h;
        CHECK(header(bytes, size, h));
        GuestMsg gm;
        gm.h = h;
        gm.raw.assign(bytes, bytes + size);

        bool needReply = false;
        std::vector<uint8_t> replyBuf;
        uint32_t replySurface = 0;

        {
            std::lock_guard<std::mutex> lk(self->mu);
            if (h.type == cc("Epba")) {
                self->epbaCount++;
                self->lastEpbaRaw.assign(bytes, bytes + size);
            }
            if (h.type == cc("Dbuf") && (h.flags & FlagHostRequest)) {
                self->dbufCount++;
                uint32_t sid = self->nextPoolSurfaceId++;
                createSurface(sid, self->poolFormat, self->poolWidth, self->poolHeight, false);
                replySurface = sid;
                replyBuf.resize(160);
                Writer w(replyBuf.data(), uint32_t(replyBuf.size()));
                w.header(cc("Dbuf"), FlagGuestReply, h.uuid, h.request);
                w.s32(cc(",err"), 0);
                uint8_t pbUuid[16] = {};
                put32(pbUuid, sid);
                w.uuid(cc(",uui"), pbUuid);
                replyBuf.resize(w.size());
                needReply = true;
            } else if (h.type == cc("Demt")) {
                int32_t err = 0;
                int32_t inf = 0;
                paramS32(bytes, size, cc(",err"), err);
                paramS32(bytes, size, cc(",inf"), inf);
                if (inf & 2) self->demtDropCount++;
                else self->demtCount++;
                if (h.flags & FlagHostRequest) {
                    replyBuf.resize(96);
                    Writer w(replyBuf.data(), uint32_t(replyBuf.size()));
                    w.header(cc("Demt"), FlagGuestReply, h.uuid, h.request);
                    w.s32(cc(",err"), 0);
                    replyBuf.resize(w.size());
                    needReply = true;
                }
            } else if (h.type == cc("Efds") && (h.flags & FlagHostRequest)) {
                self->efdsCount++;
                Param ext;
                if (param(bytes, size, cc(",ext"), ext))
                    self->lastEfdsRecord.assign(ext.value, ext.value + ext.size);
                replyBuf.resize(96);
                Writer w(replyBuf.data(), uint32_t(replyBuf.size()));
                w.header(cc("Efds"), FlagGuestReply, h.uuid, h.request);
                w.s32(cc(",err"), 0);
                replyBuf.resize(w.size());
                needReply = true;
            } else if (h.type == cc("Eemt")) {
                self->eemtChunks++;
                Param sbf;
                if (param(bytes, size, cc(",sbf"), sbf))
                    self->assembledEemtSbuf.insert(self->assembledEemtSbuf.end(), sbf.value, sbf.value + sbf.size);
                if (h.flags & FlagHostRequest) {
                    self->eemtCount++;
                    int32_t err = 0;
                    paramS32(bytes, size, cc(",err"), err);
                    self->lastEemtErr = err;
                    self->lastEemtSbuf = self->assembledEemtSbuf;
                    self->assembledEemtSbuf.clear();
                    replyBuf.resize(96);
                    Writer w(replyBuf.data(), uint32_t(replyBuf.size()));
                    w.header(cc("Eemt"), FlagGuestReply, h.uuid, h.request);
                    w.s32(cc(",err"), 0);
                    replyBuf.resize(w.size());
                    needReply = true;
                }
            }
            self->received.push_back(std::move(gm));
        }
        self->cv.notify_all();
        if (needReply) {
            /* Deliver guest reply from a helper call (vt_host_message handles FlagGuestReply without c->lock). */
            vt_host_message(self->host, replyBuf.data(), uint32_t(replyBuf.size()),
                            replySurface ? &replySurface : nullptr, replySurface ? 1u : 0u);
        }
        return true;
    }

    GuestMsg waitReply(uint32_t type, uint64_t req) {
        std::unique_lock<std::mutex> lk(mu);
        const bool ok = cv.wait_for(lk, std::chrono::seconds(5), [&] {
            for (const auto &m : received)
                if (m.h.type == type && (m.h.flags & FlagReply) && m.h.request == req) return true;
            return false;
        });
        CHECK(ok);
        for (const auto &m : received)
            if (m.h.type == type && (m.h.flags & FlagReply) && m.h.request == req) return m;
        abort();
    }

    void waitCondition(std::function<bool()> pred) {
        std::unique_lock<std::mutex> lk(mu);
        const bool ok = cv.wait_for(lk, std::chrono::seconds(5), pred);
        CHECK(ok);
    }

    uint64_t sendSimple(uint32_t type, const uint8_t *uuid) {
        uint8_t buf[128];
        const uint64_t req = nextReq++;
        Writer w(buf, sizeof buf);
        w.header(type, FlagRequest, uuid, req);
        CHECK(vt_host_message(host, buf, w.size(), nullptr, 0) == 0);
        return req;
    }
};

/* Helper: build a minimal ImageDescription (=fds) with one extension atom */
static std::vector<uint8_t> makeImageDesc(uint32_t codec, uint16_t w, uint16_t h, uint32_t extType, const uint8_t *ext, uint32_t extLen) {
    const uint32_t total = 86 + 8 + extLen;
    std::vector<uint8_t> d(total, 0);
    put32(d.data(), total);
    put32(d.data() + 4, codec);
    d[32] = uint8_t(w >> 8); d[33] = uint8_t(w);
    d[34] = uint8_t(h >> 8); d[35] = uint8_t(h);
    put32(d.data() + 86, 8 + extLen);
    put32(d.data() + 90, extType);
    if (extLen) memcpy(d.data() + 94, ext, extLen);
    return d;
}

static std::vector<uint8_t> makeSampleBuf(const uint8_t *sdat, uint32_t sdatLen) {
    const uint32_t total = 8 + 8 + sdatLen;
    std::vector<uint8_t> out(total, 0);
    put32(out.data(), total);
    put32(out.data() + 4, cc("sbuf"));
    put32(out.data() + 8, 8 + sdatLen);
    put32(out.data() + 12, cc("sdat"));
    memcpy(out.data() + 16, sdat, sdatLen);
    return out;
}

static void appendRawPara(std::vector<uint8_t> &msg, uint32_t key, uint32_t type, const uint8_t *val, uint32_t len) {
    const size_t at = msg.size();
    msg.resize(at + 16 + len);
    put32(msg.data() + at, 16 + len);
    put32(msg.data() + at + 4, cc("para"));
    put32(msg.data() + at + 8, key);
    put32(msg.data() + at + 12, type);
    if (len) memcpy(msg.data() + at + 16, val, len);
}

static bool containsBytes(const std::vector<uint8_t> &hay, const uint8_t *needle, size_t n) {
    if (!n || hay.size() < n) return false;
    for (size_t i = 0; i + n <= hay.size(); ++i)
        if (!memcmp(hay.data() + i, needle, n)) return true;
    return false;
}

/* ---- Direct iris-encoder device test (through real IrisMedia + IrisSession + IrisBuffers) ---- */
/* ---- Full VtHost decode test helper (AV1, VP9, H.264, HEVC; 8-bit & 10-bit) ---- */
static void testVtDecode(GuestHarness &g, uint32_t codec, uint16_t w, uint16_t h, bool tenBit,
                         uint32_t extType, const std::vector<uint8_t> &ext,
                         const std::vector<uint8_t> &frame1, const std::vector<uint8_t> &frame2,
                         bool testNoshow, bool expectDupSeqSuppressed = false) {
    g.resetStats();
    g.poolFormat = tenBit ? cc("x420") : 875704438;
    g.poolWidth = w;
    g.poolHeight = h;
    gNextDecBitDepth = tenBit ? ((10u << 16) | 10u) : ((8u << 16) | 8u);
    gNextEmitNoshowOnce = testNoshow;

    uint8_t uuid[16] = {};
    put32(uuid, codec);
    put32(uuid + 4, tenBit ? 10 : 8);

    /* +dec */
    {
        uint8_t buf[128];
        const uint64_t req = g.nextReq++;
        Writer wr(buf, sizeof buf);
        wr.header(cc("+dec"), FlagRequest, uuid, req);
        wr.s32(cc(",cod"), int32_t(codec));
        CHECK(vt_host_message(g.host, buf, wr.size(), nullptr, 0) == 0);
        GuestMsg rep = g.waitReply(cc("+dec"), req);
        int32_t err = -1; CHECK(paramS32(rep.raw.data(), uint32_t(rep.raw.size()), cc(",err"), err) && err == 0);
    }
    /* dsup & dcop */
    {
        const uint64_t req = g.sendSimple(cc("dsup"), uuid);
        GuestMsg rep = g.waitReply(cc("dsup"), req);
        int32_t err = -1; CHECK(paramS32(rep.raw.data(), uint32_t(rep.raw.size()), cc(",err"), err) && err == 0);

        Plist p;
        const int key = p.string("UsingHardwareAcceleratedVideoDecoder");
        uint8_t buf[256];
        const uint64_t req2 = g.nextReq++;
        Writer wr(buf, sizeof buf);
        wr.header(cc("dcop"), FlagRequest, uuid, req2);
        wr.plist(cc(",key"), p, key);
        CHECK(vt_host_message(g.host, buf, wr.size(), nullptr, 0) == 0);
        GuestMsg rep2 = g.waitReply(cc("dcop"), req2);
        int32_t err2 = -1; CHECK(paramS32(rep2.raw.data(), uint32_t(rep2.raw.size()), cc(",err"), err2) && err2 == 0);
    }
    /* dsta */
    {
        auto fds = makeImageDesc(codec, w, h, extType, ext.data(), uint32_t(ext.size()));
        std::vector<uint8_t> msg(48, 0);
        const uint64_t req = g.nextReq++;
        put32(msg.data(), 48); put32(msg.data() + 4, cc("vtpv"));
        put32(msg.data() + 8, cc("dsta")); put32(msg.data() + 12, FlagRequest);
        memcpy(msg.data() + 16, uuid, 16); put64(msg.data() + 32, req);
        appendRawPara(msg, cc(",fds"), cc("=fds"), fds.data(), uint32_t(fds.size()));
        CHECK(vt_host_message(g.host, msg.data(), uint32_t(msg.size()), nullptr, 0) == 0);
        GuestMsg rep = g.waitReply(cc("dsta"), req);
        int32_t err = -1; CHECK(paramS32(rep.raw.data(), uint32_t(rep.raw.size()), cc(",err"), err) && err == 0);
    }
    /* dfrm frame 1 & frame 2 (async) */
    auto sendDfrm = [&](int64_t fid, const std::vector<uint8_t> &sdat) {
        auto sbuf = makeSampleBuf(sdat.data(), uint32_t(sdat.size()));
        std::vector<uint8_t> msg(48, 0);
        const uint64_t req = g.nextReq++;
        put32(msg.data(), 48); put32(msg.data() + 4, cc("vtpv"));
        put32(msg.data() + 8, cc("dfrm")); put32(msg.data() + 12, FlagRequest);
        memcpy(msg.data() + 16, uuid, 16); put64(msg.data() + 32, req);
        uint8_t fb[8]; put64(fb, uint64_t(fid));
        uint8_t fl[4]; put32(fl, 1); /* async */
        appendRawPara(msg, cc(",frm"), cc("=s64"), fb, 8);
        appendRawPara(msg, cc(",dfl"), cc("=s32"), fl, 4);
        appendRawPara(msg, cc(",sbf"), cc("=sbf"), sbuf.data(), uint32_t(sbuf.size()));
        CHECK(vt_host_message(g.host, msg.data(), uint32_t(msg.size()), nullptr, 0) == 0);
        GuestMsg rep = g.waitReply(cc("dfrm"), req);
        int32_t err = -1; CHECK(paramS32(rep.raw.data(), uint32_t(rep.raw.size()), cc(",err"), err) && err == 0);
    };
    sendDfrm(1, frame1);
    g.waitCondition([&] { return g.demtCount >= 1; });
    CHECK(g.demtDropCount == 0);

    /* Inspect firmware session invariants while open */
    {
        IOLockLock(&gDeviceLock);
        CHECK(gFwSessions.size() == 1);
        const FwSession &fw = gFwSessions.begin()->second;
        CHECK(fw.decodeOrder);
        if (codec == cc("av01")) {
            CHECK(fw.sawPartialBuf && !fw.sawNonComvBuf);
            CHECK(!fw.sawUbwcProp);   /* linear pictures: the source leaves it out */
            CHECK(fw.sawFilmGrainOpsc && fw.sawSuperBlockOpsc);
            if (expectDupSeqSuppressed) CHECK(fw.lastInputBytes == frame1.size());
        } else if (codec == cc("hvc1")) {
            CHECK(fw.sawTierVal == 1);
        }
        IOLockUnlock(&gDeviceLock);
    }

    sendDfrm(2, frame2);
    g.waitCondition([&] { return g.demtCount >= 2; });
    CHECK(g.demtDropCount == 0);

    /* Verify decoded pixel data landed in the last pool surface */
    {
        std::lock_guard<std::mutex> lk(gSurfMu);
        const FakeSurface &last = gSurfaces.rbegin()->second;
        if (tenBit) {
            uint16_t px = 0; memcpy(&px, last.mem + last.plane0Off, 2);
            CHECK(px == 0x5A00u);
        } else {
            CHECK(last.mem[last.plane0Off] == 0x5Au);
        }
    }

    /* dfin, dinv, -dec */
    {
        const uint64_t rFin = g.sendSimple(cc("dfin"), uuid);
        GuestMsg repFin = g.waitReply(cc("dfin"), rFin);
        int32_t err = -1; CHECK(paramS32(repFin.raw.data(), uint32_t(repFin.raw.size()), cc(",err"), err) && err == 0);
        const uint64_t rInv = g.sendSimple(cc("dinv"), uuid);
        GuestMsg repInv = g.waitReply(cc("dinv"), rInv);
        CHECK(paramS32(repInv.raw.data(), uint32_t(repInv.raw.size()), cc(",err"), err) && err == 0);
        g.sendSimple(cc("-dec"), uuid);
    }
    destroyAllSurfaces();
}

/* ---- Full VtHost encode test (H.264 and HEVC) ---- */
int main(void) {
    /* 2. Full VtHost + IrisMedia + IrisSession + IrisBuffers + HFI Gen2 roundtrip */
    CHECK(vt_host_available());
    GuestHarness g;
    g.host = vt_host_client_open(&g, GuestHarness::onHostSend, current_task(), proc_selfpid());
    CHECK(g.host != nullptr);

    /* Verify decs advertises all 4 codecs (avc1, hvc1, vp09, av01) */
    {
        uint8_t zero[16] = {};
        const uint64_t req = g.sendSimple(cc("decs"), zero);
        GuestMsg rep = g.waitReply(cc("decs"), req);
        Param dec;
        CHECK(param(rep.raw.data(), uint32_t(rep.raw.size()), cc(",dec"), dec));
        std::vector<uint8_t> raw(dec.value, dec.value + dec.size);
        CHECK(containsBytes(raw, reinterpret_cast<const uint8_t *>("com.unixnu.videodecoder.iris.avc"), 32));
        CHECK(containsBytes(raw, reinterpret_cast<const uint8_t *>("com.unixnu.videodecoder.iris.hevc"), 33));
        CHECK(containsBytes(raw, reinterpret_cast<const uint8_t *>("com.unixnu.videodecoder.iris.vp9"), 32));
        CHECK(containsBytes(raw, reinterpret_cast<const uint8_t *>("com.unixnu.videodecoder.iris.av1"), 32));
    }

    /* 2a. AV1 Decode: 8-bit NV12 (with av1C configOBUs + NOSHOW recycle) + 10-bit P010 (with dup OBU_SEQ_HDR dedup) */
    {
        /* av1C: marker=1/ver=1 (0x81), seq_profile=0/level=8 (0x08), tier=0/high_bd=0/12b=0/mono=0/subx=1/suby=1 (0x0c), rsv=0 + OBU_SEQUENCE_HEADER */
        const std::vector<uint8_t> av1c8 = {0x81, 0x08, 0x0c, 0x00, 0x0a, 0x04, 0x00, 0x00, 0x00, 0x00};
        const std::vector<uint8_t> av1FrameNoSeq = {0x32, 0x04, 0x11, 0x22, 0x33, 0x44}; /* OBU_FRAME */
        testVtDecode(g, cc("av01"), 1920, 1080, false, cc("av1C"), av1c8, av1FrameNoSeq, av1FrameNoSeq, true, false);

        /* 10-bit av1C: high_bitdepth=1 -> byte[2] = 0x4c */
        const std::vector<uint8_t> av1c10 = {0x81, 0x08, 0x4c, 0x00, 0x0a, 0x04, 0x00, 0x00, 0x00, 0x00};
        const std::vector<uint8_t> av1FrameWithSeq = {0x0a, 0x02, 0x00, 0x00, 0x32, 0x02, 0xaa, 0xbb};
        testVtDecode(g, cc("av01"), 1920, 1080, true, cc("av1C"), av1c10, av1FrameWithSeq, av1FrameNoSeq, true, true);
        printf("vthost: AV1 decode (8-bit NV12 + 10-bit P010, av1C configOBUs dedup, OPSC, NOSHOW recycle): ok\n");
    }

    /* 2b. VP9 Decode: 8-bit NV12 & 10-bit P010 + NOSHOW recycle */
    {
        /* vpcC: version=1, flags=0 (4 bytes), profile=0 (8-bit) or 2 (10-bit), level=41, bitDepth<<4 */
        const std::vector<uint8_t> vpcc8 = {1, 0, 0, 0, 0, 41, 0x80, 1, 1, 1, 0, 0};
        const std::vector<uint8_t> vpcc10 = {1, 0, 0, 0, 2, 41, 0xa0, 1, 1, 1, 0, 0};
        const std::vector<uint8_t> vp9Key = {0x82, 0x49, 0x83, 0x42, 0x00, 0x01, 0x02, 0x03};
        const std::vector<uint8_t> vp9Inter = {0x86, 0x01, 0x02, 0x03, 0x04};
        testVtDecode(g, cc("vp09"), 1280, 720, false, cc("vpcC"), vpcc8, vp9Key, vp9Inter, true);
        testVtDecode(g, cc("vp09"), 1280, 720, true, cc("vpcC"), vpcc10, vp9Key, vp9Inter, true);
        printf("vthost: VP9 decode (8-bit NV12 + 10-bit P010, vpcC, NOSHOW recycle): ok\n");
    }

    /* 2c. H.264 Decode (avc1 / avcC) */
    {
        std::vector<uint8_t> avcc = {1, 0x64, 0x00, 0x28, 0xff, 0xe1, 0, uint8_t(sizeof kH264Sps)};
        avcc.insert(avcc.end(), kH264Sps, kH264Sps + sizeof kH264Sps);
        avcc.push_back(1); avcc.push_back(0); avcc.push_back(uint8_t(sizeof kH264Pps));
        avcc.insert(avcc.end(), kH264Pps, kH264Pps + sizeof kH264Pps);
        std::vector<uint8_t> idr(4 + sizeof kH264Idr);
        put32(idr.data(), sizeof kH264Idr); memcpy(idr.data() + 4, kH264Idr, sizeof kH264Idr);
        std::vector<uint8_t> nonIdr(4 + sizeof kH264NonIdr);
        put32(nonIdr.data(), sizeof kH264NonIdr); memcpy(nonIdr.data() + 4, kH264NonIdr, sizeof kH264NonIdr);
        testVtDecode(g, cc("avc1"), 1920, 1080, false, cc("avcC"), avcc, idr, nonIdr, false);
        printf("vthost: H.264 decode (avc1/avcC, NV12, drain/resume): ok\n");
    }

    /* 2d. HEVC Decode (hvc1 / hvcC, 8-bit NV12 & 10-bit P010) */
    {
        auto makeHvcc = [](bool tenBit) {
            std::vector<uint8_t> h(23, 0);
            h[0] = 1; h[1] = tenBit ? 2 : 1; h[12] = 120;
            h[16] = 0xfd; /* chroma=1 (4:2:0) */
            h[17] = tenBit ? 0xfa : 0xf8; /* lumaDepthMinus8 = 2 or 0 */
            h[18] = tenBit ? 0xfa : 0xf8;
            h[21] = 0x0f; /* 4-byte NAL length */
            h[22] = 3;
            auto addArr = [&](uint8_t type, const uint8_t *nal, size_t n) {
                h.push_back(uint8_t(0x80 | type)); h.push_back(0); h.push_back(1);
                h.push_back(uint8_t(n >> 8)); h.push_back(uint8_t(n));
                h.insert(h.end(), nal, nal + n);
            };
            addArr(32, kHevcVps, sizeof kHevcVps);
            addArr(33, kHevcSpsEpb, sizeof kHevcSpsEpb);
            addArr(34, kHevcPps, sizeof kHevcPps);
            return h;
        };
        std::vector<uint8_t> idr(4 + sizeof kHevcIdr);
        put32(idr.data(), sizeof kHevcIdr); memcpy(idr.data() + 4, kHevcIdr, sizeof kHevcIdr);
        std::vector<uint8_t> trail(4 + sizeof kHevcTrail);
        put32(trail.data(), sizeof kHevcTrail); memcpy(trail.data() + 4, kHevcTrail, sizeof kHevcTrail);
        testVtDecode(g, cc("hvc1"), 1920, 1080, false, cc("hvcC"), makeHvcc(false), idr, trail, false);
        testVtDecode(g, cc("hvc1"), 1920, 1080, true, cc("hvcC"), makeHvcc(true), idr, trail, false);
        printf("vthost: HEVC decode (8-bit NV12 + 10-bit P010, hvcC, HFI_PROP_TIER preserved): ok\n");
    }

    /* 3. tb321fu: nothing is listed or started for a codec that is switched off or whose clips were wrong */
    {
        uint8_t zero[16] = {};
        for (int c = 0; c < 4; ++c) for (int way = 0; way < 2; ++way) {
            static const char *const ids[4] = {"com.unixnu.videodecoder.iris.avc", "com.unixnu.videodecoder.iris.hevc",
                                               "com.unixnu.videodecoder.iris.vp9", "com.unixnu.videodecoder.iris.av1"};
            tb321fu_video_codecs = way ? 15 : 1 << c;
            tb321fu_video_passed = way ? 1 << c : 15;
            GuestMsg rep = g.waitReply(cc("decs"), g.sendSimple(cc("decs"), zero));
            for (int i = 0; i < 4; ++i)
                CHECK(containsBytes(rep.raw, reinterpret_cast<const uint8_t *>(ids[i]), strlen(ids[i])) == (i == c));
        }
        tb321fu_video_codecs = 3; tb321fu_video_passed = 15;
        const std::vector<uint8_t> vpcc = {1, 0, 0, 0, 0, 41, 0x80, 1, 1, 1, 0, 0};
        uint8_t uuid[16] = {0x77};
        uint8_t buf[128];
        uint64_t req = g.nextReq++;
        Writer wr(buf, sizeof buf);
        wr.header(cc("+dec"), FlagRequest, uuid, req);
        wr.s32(cc(",cod"), int32_t(cc("vp09")));
        CHECK(vt_host_message(g.host, buf, wr.size(), nullptr, 0) == 0);
        GuestMsg opened = g.waitReply(cc("+dec"), req);
        int32_t err = 0;
        CHECK(paramS32(opened.raw.data(), uint32_t(opened.raw.size()), cc(",err"), err));
        if (!err) {
            auto fds = makeImageDesc(cc("vp09"), 640, 480, cc("vpcC"), vpcc.data(), uint32_t(vpcc.size()));
            std::vector<uint8_t> msg(48, 0);
            req = g.nextReq++;
            put32(msg.data(), 48); put32(msg.data() + 4, cc("vtpv"));
            put32(msg.data() + 8, cc("dsta")); put32(msg.data() + 12, FlagRequest);
            memcpy(msg.data() + 16, uuid, 16); put64(msg.data() + 32, req);
            appendRawPara(msg, cc(",fds"), cc("=fds"), fds.data(), uint32_t(fds.size()));
            CHECK(vt_host_message(g.host, msg.data(), uint32_t(msg.size()), nullptr, 0) == 0);
            GuestMsg rep = g.waitReply(cc("dsta"), req);
            CHECK(paramS32(rep.raw.data(), uint32_t(rep.raw.size()), cc(",err"), err));
        }
        CHECK(err == -12906);
        CHECK(gIovaMap.empty());
        printf("vthost: codecs switched off or not right are neither listed nor started: ok\n");
    }

    vt_host_client_close(g.host);
    stopFwThread();
    CHECK(vt_host_errors == 0);
    printf("vthost_host: H.264, HEVC, VP9, AV1 messages to pictures through a made-up firmware: ok (errors=%u)\n", vt_host_errors);
    return 0;
}
