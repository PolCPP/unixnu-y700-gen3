// SPDX-License-Identifier: BSD-2-Clause-Patent
// The TB321FU's video decoder (SM8650 Iris, VPU 3.3): register windows, rails, clocks, the apps SMMU domain, the signed firmware,
// interrupt and worker threads under QcomIris, and the levels it is brought up in (Tb321fuVideoLevel). From Tb710fuIrisVideo.cpp of
// UniXNU-tb710fu, whose tablet has the same chip; the sequences are its own, the locks, checks, levels and texts are this board's.
//
//   1 look      loads only: GCC's video branches, the RSC's identity, the command database, the SMMU's entries, the firmware file
//   2 power     rail votes, clocks and power domains on, two registers of the VPU read, everything off again
//   3 firmware  SMMU domain, queues, interrupt, the signed firmware started and asked for its version, one power collapse
//   4 decode    the built-in clips decoded and their pictures compared with a software decoder's (Tb321fuVideoTest.cpp)
//   5 service   VideoToolbox's paravirtualized decoder published: programs started from then on can use it
//   6 apple     the AppleAVD service on the GPU's node, for Safari's GPU process and ImageIO
//
// Nothing runs by itself: a level is asked for with kern.tb321fu_video, runs the ones before it first, and the first that fails
// ends the climb. A failure that leaves the hardware in doubt closes the driver until a restart.
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <kern/thread.h>
#include <kern/clock.h>
#include <sys/errno.h>
#ifdef ALIGN
#undef ALIGN
#endif
#include "Tb321fuVideoFile.h"
#include "Tb321fuVideo.h"
#include "PadIrisHfi.h"
#include "PadQualcommScm.h"
#include "QcomIrisDevice.h"

extern "C" {
#include "QcomRpmh.h"
#include "QcomScm.h"
#include "Sm8550AppsSmmu.h"
#include "PadIrisClock.h"
#include "ArmSmmu4KLive.h"
#include "QcomIrisMmu.h"

boolean_t pmap_valid_page(ppnum_t);
// Of the sound and Wi-Fi archives, which every kernel of this tablet has.
void native_tb321fu_rsc_lock(bool take);
uint32_t tb710fu_rpmh_irq_update(uintptr_t, uint32_t, uint32_t);
IOLock *tb710fu_apps_smmu_lock(void);
int armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *);
int armcpu_spi_mask(uint32_t, bool);

int vt_paravirt_attach(void);
int iris_avd_attach(int);
int iris_avd_report(char *, size_t);
extern volatile uint32_t iris_media_stats[15];
extern volatile uint32_t vt_paravirt_stage, vt_paravirt_opens, vt_paravirt_messages, vt_paravirt_dropped, vt_paravirt_refused;
extern volatile uint32_t vt_host_sessions, vt_host_frames_in, vt_host_frames_out, vt_host_frames_dropped, vt_host_errors,
    vt_host_error_stage;
extern volatile uint32_t vt_host_trace_count;
unsigned vt_host_trace_report(char *text, unsigned size, unsigned lines);
extern volatile int32_t vt_host_error_value;

int tb321fu_video_codecs = Tb321fuVideoH264 | Tb321fuVideoHevc | Tb321fuVideoVp9 | Tb321fuVideoAv1;   // each only once its clips passed
int tb321fu_video_verbose;
}

#define LOG(format, ...) IOLog("tb321fu video: " format "\n", ##__VA_ARGS__)

namespace {
// The device tree: qcom,vidc@aa00000 (interrupt SPI 174, streams 0x1940 for the firmware's own memory and 0x1947 for pixels),
// video_region 0x9bb00000, clock controller 0xaaf0000, apps_rsc 0x17a00000 (this driver's part at 0x17a20000), cmd-db 0x81c60000.
constexpr uint64_t kVpu = 0x0aa00000ULL, kVpuSize = 0xf0000ULL;
constexpr uint32_t kCommandIova = 0x25800000u, kProtectedBase = 0x01000000u, kProtectedBytes = 0x24800000u;
constexpr uint16_t kSids[2] = {0x1940, 0x1947};
// sm8650.dtsi: the context banks' interrupts of the apps SMMU (GIC INTIDs).
constexpr unsigned kBankIntids[] = {
 
    129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 
    145, 146, 147, 148, 149, 150, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 
    223, 224, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359, 360, 
    361, 362, 363, 364, 365, 366, 367, 368, 369, 370, 371, 372, 373, 374, 375, 376, 
    377, 427, 428, 429, 430, 431, 432, 433, 434, 435, 436, 437, 438, 439, 440, 441, 
    450, 451, 444, 453, 738, 455, 456, 457, 721, 722, 723, 724, 725, 726, 727, 728
};
constexpr uint64_t kRsc = 0x17a20000ULL;
constexpr uint32_t kRscId = 0x30200u, kRscConfig = 0x800c8104u;
constexpr uint64_t kCmdDb = 0x81c60000ULL;
constexpr uint64_t kCmdDbSize = 0x20000ULL;
constexpr uint32_t kIntid = 32u + QCOM_IRIS_SPI;
constexpr uint32_t kMvs0Hz = 1305000000u;   // a third of it, 435 MHz, at the decoder: SVS_L1 in Linux's table, below the nominal voted here
constexpr uint32_t kRscTcs = 0xd00u;
constexpr unsigned kOwnedTcs = 2u;
constexpr uint32_t kLevelNominal = 256u;
constexpr unsigned kPipes = 4u;
constexpr unsigned kPollBudget = 1000u;
constexpr uint32_t kSvcBoot = 0x01u, kBootSetRemoteState = 0x0au, kSvcMp = 0x0cu, kMpVideoVar = 0x08u;
constexpr uint32_t kGccVideoAhb = 0x32004u, kGccVideoAxi0 = 0x32018u, kGccVideoXo = 0x32030u;
constexpr uint32_t kMvs0cGdscr = 0x804cu, kMvs0Gdscr = 0x80a4u;

struct DevicePage { uint32_t iova; uint64_t physical; };
constexpr DevicePage kDevicePages[3] = {
    {PadIrisTimer, 0x17421000ULL},
    {PadIrisFence, 0x00508000ULL},
    {PadIrisAon,   0x0aae0000ULL},
};

struct Window { IOMemoryMap *map; volatile uint8_t *va; uint64_t size; };
bool mapWindow(Window &w, uint64_t base, uint64_t size, IOOptionBits cache = kIOMapInhibitCache)
{
    IODeviceMemory *memory = IODeviceMemory::withRange(base, size);
    w.map = memory ? memory->map(kIOMapAnywhere | cache) : nullptr;
    if (memory) memory->release();
    w.va = w.map ? reinterpret_cast<volatile uint8_t *>(w.map->getVirtualAddress()) : nullptr;
    w.size = size;
    return w.va != nullptr;
}
void unmap(Window &w) { if (w.map) w.map->release(); w = {}; }
void barrier() { __asm__ volatile("dsb sy" ::: "memory"); }
// Single plain loads and stores: the hypervisor emulates some of these pages and takes no other kind.
uint32_t rd(const Window &w, uint64_t at)
{
    uint32_t value;
    __asm__ volatile("ldr %w0, [%1]\n\tdsb ld" : "=r"(value) : "r"(w.va + at) : "memory");
    return value;
}
void wr(const Window &w, uint64_t at, uint32_t value)
{
    __asm__ volatile("str %w0, [%1]\n\tdsb sy" :: "r"(value), "r"(w.va + at) : "memory");
}
uint64_t nowMs() { uint64_t ns; absolutetime_to_nanoseconds(mach_absolute_time(), &ns); return ns / 1000000; }

void cleanToPoc(const volatile void *start, size_t length)
{
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    const uintptr_t line = static_cast<uintptr_t>(4) << ((ctr >> 16) & 15);
    for (uintptr_t a = reinterpret_cast<uintptr_t>(start) & ~(line - 1);
         a < reinterpret_cast<uintptr_t>(start) + length; a += line)
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    barrier();
}

struct TablePages {
    struct Page { uint64_t physical; volatile uint64_t *mapping; IOBufferMemoryDescriptor *memory; };
    Page *pages;
    size_t count, capacity;
    uint64_t limit;
    ArmSmmu4KTablePages provider;
    size_t lowerBound(uint64_t physical) const
    {
        size_t lo = 0, hi = count;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (pages[mid].physical < physical) lo = mid + 1;
            else hi = mid;
        }
        return lo;
    }
    static int allocate(void *cookie, uint64_t *physical, volatile uint64_t **mapping)
    {
        auto *self = static_cast<TablePages *>(cookie);
        if (self->count == self->capacity) {
            const size_t grown = self->capacity ? self->capacity * 2 : 16;
            Page *bigger = IONewData(Page, grown);
            if (!bigger) return -ENOMEM;
            if (self->count) memcpy(bigger, self->pages, sizeof(Page) * self->count);
            if (self->pages) IODeleteData(self->pages, Page, self->capacity);
            self->pages = bigger;
            self->capacity = grown;
        }
        IOBufferMemoryDescriptor *page = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, (IOOptionBits)kIODirectionInOut | (IOOptionBits)kIOMemoryPhysicallyContiguous,
            4096, (self->limit - 1) & ~UINT64_C(4095));
        if (!page || page->prepare() != kIOReturnSuccess) { if (page) page->release(); return -ENOMEM; }
        IOByteCount length = 0;
        const uint64_t at = page->getPhysicalSegment(0, &length, kIOMemoryMapperNone);
        void *virt = page->getBytesNoCopy();
        if (!at || (at & 4095) || length < 4096 || !virt) {
            page->complete(); page->release(); return -ENOMEM;
        }
        bzero(virt, 4096);
        cleanToPoc(virt, 4096);
        const size_t i = self->lowerBound(at);
        memmove(self->pages + i + 1, self->pages + i, sizeof(Page) * (self->count - i));
        self->pages[i] = {at, static_cast<volatile uint64_t *>(virt), page};
        ++self->count;
        *physical = at;
        *mapping = static_cast<volatile uint64_t *>(virt);
        return 0;
    }
    static volatile uint64_t *find(void *cookie, uint64_t physical)
    {
        auto *self = static_cast<TablePages *>(cookie);
        const size_t i = self->lowerBound(physical);
        return i < self->count && self->pages[i].physical == physical ? self->pages[i].mapping : nullptr;
    }
    static int overlaps(void *cookie, uint64_t physical, uint64_t bytes)
    {
        auto *self = static_cast<TablePages *>(cookie);
        if (!bytes || !self->count) return 0;
        const size_t i = self->lowerBound(physical > 4095 ? physical - 4095 : 0);
        return i < self->count && self->pages[i].physical < physical + bytes;
    }
};

int publishTable(void *, volatile uint64_t *page, size_t bytes) { cleanToPoc(page, bytes); return 0; }

struct Video {
    Window vpu, gcc, videocc, smmu, rsc;
    IOLock *lock;
    struct qcom_iris_core core;
    struct qcom_iris_vpu_io vpuIo;
    struct pad_iris_clock_io ccIo;
    struct pad_iris_clock_state cc;
    struct sm8550_apps_smmu_domain domain;
    struct qcom_iris_mmu mmu;
    TablePages tables;
    QcomIrisBuffer uc;
    uint32_t faultIntid;
    bool voted, ready, initSignalled, irqReady;
    IOSimpleLock *irqLock;
    unsigned irqDepth;
    volatile uint32_t irqPending;
    uint64_t suspendAt, recoveryAt;
    uint32_t workPending;
    // For the report.
    volatile uint32_t irqs, passes, collapses, resumes, buffers;
    int firmwareResult;
    int64_t scmTransport;
    uint64_t scmResult;
    volatile uint32_t faultStatus, faultSyndrome;
    volatile uint64_t faultAddress;
    char firmwareVersion[128], lastText[128];
} v;

uint32_t vpuRead(void *, uint32_t offset) { return rd(v.vpu, offset); }
void vpuWrite(void *, uint32_t offset, uint32_t value) { wr(v.vpu, offset, value); }
void delayUs(void *, unsigned us) { IODelay(us); }
uint32_t ccRead(void *, enum pad_iris_clock_window w, uint32_t offset)
{
    return rd(w == PadIrisVideoGcc ? v.gcc : v.videocc, offset);
}
void ccWrite(void *, enum pad_iris_clock_window w, uint32_t offset, uint32_t value)
{
    wr(w == PadIrisVideoGcc ? v.gcc : v.videocc, offset, value);
}
uint32_t smmuRead(void *, uint32_t offset) { return rd(v.smmu, offset); }
void smmuWrite(void *, uint32_t offset, uint32_t value) { wr(v.smmu, offset, value); }
int kitRead32(void *, size_t at, uint32_t *value) { if (at + 4 > v.smmu.size) return 1; *value = rd(v.smmu, at); return 0; }
int kitRead64(void *, size_t at, uint64_t *value)
{
    if (at + 8 > v.smmu.size || (at & 7)) return 1;
    const uint32_t lo = rd(v.smmu, at);
    const uint32_t hi = rd(v.smmu, at + 4);
    *value = static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
    return 0;
}
int kitWrite32(void *, size_t at, uint32_t value) { if (at + 4 > v.smmu.size) return 1; wr(v.smmu, at, value); return 0; }
int kitWrite64(void *, size_t at, uint64_t value)
{
    if (at + 8 > v.smmu.size || (at & 7)) return 1;
    wr(v.smmu, at, static_cast<uint32_t>(value));
    wr(v.smmu, at + 4, static_cast<uint32_t>(value >> 32));
    return 0;
}
int kitBarrier(void *) { barrier(); return 0; }

bool scmCall(uint32_t svc, uint32_t cmd, uint32_t args, uint64_t a0, uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0)
{
    const auto res = padScmCall(qcom_scm_fn(svc, cmd), args, a0, a1, a2, a3);
    if (!res.transport && !res.result) return true;
    v.scmTransport = res.transport;
    v.scmResult = res.result;
    LOG("secure call %x.%x refused: %lld, %#llx", svc, cmd, res.transport, res.result);
    return false;
}

// The three resources the VPU needs, out of the command database: MXC and MMCX at nominal (never below: the display is on MMCX),
// and the multimedia NoC. Null, or what is wrong.
struct Votes { QcomRpmhResource rail[3]; uint32_t values[3]; };
const char *findVotes(Votes &out)
{
    Window dbw = {};
    uint8_t *db = static_cast<uint8_t *>(IOMallocData(kCmdDbSize));
    const char *why = nullptr;
    if (!db || !mapWindow(dbw, kCmdDb, kCmdDbSize) || !(v.rsc.va || mapWindow(v.rsc, kRsc, 0x10000))) why = "memory";
    if (!why && (rd(v.rsc, 0) != kRscId || rd(v.rsc, 0xc) != kRscConfig)) why = "apps_rsc is not the expected one";
    if (!why) {
        for (uint32_t i = 0; i < kCmdDbSize; i += 4) {
            const uint32_t w = rd(dbw, i);
            memcpy(db + i, &w, 4);
        }
        static const char *const names[3] = {"mxc.lvl", "mmcx.lvl", "MM1"};
        static const char *const missing[3] = {"no mxc.lvl at 256", "no mmcx.lvl at 256", "no MM1"};
        for (unsigned i = 0; i < 3 && !why; ++i) {
            const bool found = !qcom_cmd_db_find(db, kCmdDbSize, names[i], &out.rail[i]);
            const uint32_t slave = (out.rail[i].address >> 16) & 7;
            if (!found || slave != (i < 2 ? 3u : 5u) ||
                (i < 2 && qcom_rpmh_level_index(&out.rail[i], kLevelNominal, &out.values[i]))) why = missing[i];
        }
        out.values[2] = (1u << 30) | (1u << 29) | 1u;
    }
    unmap(dbw);
    if (db) IOFreeData(db, kCmdDbSize);
    return why;
}

// Through active TCS 2, polled, under the lock every user of the RSC takes; its interrupt line is masked while the lock is free.
bool vote()
{
    if (v.voted) return true;
    Votes *votes = IONewZero(Votes, 1);
    if (!votes) return false;
    const char *why = findVotes(*votes);
    if (!why) {
        const auto layout = qcom_rsc_layout(rd(v.rsc, 0));
        const uint32_t bit = 1u << kOwnedTcs;
        const uint64_t tcs = kRscTcs;
        const uint64_t own = tcs + kOwnedTcs * layout.tcs_stride;
        native_tb321fu_rsc_lock(true);
        const uint32_t waitMask = rd(v.rsc, own + layout.wait_for_cmpl);
        if (waitMask == UINT32_MAX || (rd(v.rsc, tcs + layout.irq_status) & bit) || rd(v.rsc, own + layout.status) != 1 ||
            rd(v.rsc, own + layout.control) || rd(v.rsc, own + layout.cmd_enable)) why = "TCS 2 is busy";
        else {
            const uint32_t addresses[3] = {votes->rail[0].address, votes->rail[1].address, votes->rail[2].address};
            QcomRpmhWrite ops[24];
            unsigned n = qcom_rpmh_active_request(&layout, kOwnedTcs, addresses, votes->values, 3, ops, 24);
            const uint32_t irqBefore = n ? tb710fu_rpmh_irq_update(reinterpret_cast<uintptr_t>(v.rsc.va + tcs), bit, bit) : UINT32_MAX;
            if (!n || irqBefore == UINT32_MAX) why = "no request for the RSC";
            else {
                for (unsigned i = 0; i < n; ++i) wr(v.rsc, tcs + ops[i].offset, ops[i].value);
                why = "the votes were not answered";
                for (unsigned i = 0; i < 2000; ++i) {
                    if ((rd(v.rsc, tcs + layout.irq_status) & bit) && rd(v.rsc, own + layout.status) == 1) { why = nullptr; break; }
                    IODelay(10);
                }
                constexpr uint32_t done = (1u << 16) | (1u << 8);
                for (unsigned i = 0; i < 3 && !why; ++i)
                    if ((rd(v.rsc, own + 0x40 + i * layout.cmd_stride) & done) != done) why = "a vote was not taken";
                wr(v.rsc, own + layout.control, 1u << 16);
                n = qcom_rpmh_finish(&layout, kOwnedTcs, ops, 24);
                for (unsigned i = 0; i < n; ++i) wr(v.rsc, tcs + ops[i].offset, ops[i].value);
                wr(v.rsc, own + layout.wait_for_cmpl, waitMask);
                (void)tb710fu_rpmh_irq_update(reinterpret_cast<uintptr_t>(v.rsc.va + tcs), bit, irqBefore);
            }
        }
        native_tb321fu_rsc_lock(false);
    }
    IODelete(votes, Votes, 1);
    if (why) LOG("rails: %s", why);
    v.voted = !why;
    return v.voted;
}

int powerOnController(void *)
{
    if (!vote()) return -EIO;
    // The clock controller answers only with its bus clock on; the configuration below turns that branch on first.
    if (pad_iris_clock_configure(&v.ccIo, &v.cc, kMvs0Hz) && pad_iris_clock_controller_on(&v.ccIo, &v.cc)) return 0;
    LOG("clocks: step %u failed, %08x", v.cc.failed_step, v.cc.failed_value);
    if (v.cc.configured) {   // what did come on goes off again
        v.cc.controller_on = true;
        pad_iris_clock_controller_off(&v.ccIo, &v.cc);
    }
    return -EIO;
}
int powerOnHardware(void *)
{
    if (pad_iris_clock_hardware_on(&v.ccIo, &v.cc)) return 0;
    LOG("core power: step %u failed, %08x", v.cc.failed_step, v.cc.failed_value);
    v.cc.hardware_on = true;
    pad_iris_clock_hardware_off(&v.ccIo, &v.cc);
    return -EIO;
}
int setHwmode(void *) { return pad_iris_clock_hardware_mode(&v.ccIo, &v.cc, true) ? 0 : -EIO; }
void powerOffHardware(void *)
{
    (void)pad_iris_clock_hardware_mode(&v.ccIo, &v.cc, false);
    pad_iris_clock_hardware_off(&v.ccIo, &v.cc);
}
void powerOffController(void *)
{
    constexpr uint32_t kAonMvpNocSwReset = 0xe0018u;
    constexpr uint32_t kAonMvpNocClkCtrl = 0xe0020u;
    constexpr uint32_t kAonSpare = 0xe0028u;
    pad_iris_clock_controller_reset(&v.ccIo);
    wr(v.vpu, kAonMvpNocClkCtrl, rd(v.vpu, kAonMvpNocClkCtrl) | 1u);
    wr(v.vpu, kAonMvpNocSwReset, rd(v.vpu, kAonMvpNocSwReset) | 1u);
    bool spareReady = false;
    for (unsigned waited = 0; waited <= 50000u; waited += 1000u) {
        if ((rd(v.vpu, kAonSpare) & 1u) == 0u) { spareReady = true; break; }
        IODelay(1000);
    }
    if (spareReady) {
        wr(v.vpu, kAonSpare, rd(v.vpu, kAonSpare) | 2u);
        pad_iris_clock_xo_reset(&v.ccIo, true);
        wr(v.vpu, kAonMvpNocSwReset, rd(v.vpu, kAonMvpNocSwReset) & ~1u);
        IODelay(90);
        pad_iris_clock_xo_reset(&v.ccIo, false);
        wr(v.vpu, kAonSpare, 0u);
        wr(v.vpu, kAonMvpNocClkCtrl, rd(v.vpu, kAonMvpNocClkCtrl) & ~1u);
    }
    pad_iris_clock_controller_off(&v.ccIo, &v.cc);
}

// The carveout must not be memory the kernel uses.
bool regionFree()
{
    for (uint64_t at = TB321FU_VIDEO_REGION_BASE; at < uint64_t(TB321FU_VIDEO_REGION_BASE) + TB321FU_VIDEO_REGION_BYTES; at += PAGE_SIZE)
        if (pmap_valid_page((ppnum_t)(at >> PAGE_SHIFT))) return false;
    return true;
}

int loadFirmwareImage()
{
    if (!regionFree()) return -EBUSY;
    Tb321fuVideoFirmware *fw = IONewZero(Tb321fuVideoFirmware, 1);
    if (!fw) return -ENOMEM;
    const char *why = "";
    int rc = tb321fu_video_firmware_read(fw, &why);
    if (rc) {
        LOG("%s (%d)", why, rc);
        tb321fu_video_firmware_release(fw);
        IODelete(fw, Tb321fuVideoFirmware, 1);
        return -rc;
    }

    Window region = {};
    IOBufferMemoryDescriptor *meta = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        (IOOptionBits)kIODirectionInOut | (IOOptionBits)kIOMemoryPhysicallyContiguous,
        fw->metadata_bytes, UINT64_C(0xfffffffff000));
    bool initialized = false;
    if (!meta || meta->prepare() != kIOReturnSuccess) {
        if (meta) { meta->release(); meta = nullptr; }
        rc = -ENOMEM;
    }
    if (!rc) {
        IOByteCount contiguous = 0;
        const uint64_t phys = meta->getPhysicalSegment(0, &contiguous, kIOMemoryMapperNone);
        void *va = meta->getBytesNoCopy();
        if (!phys || (phys & 4095) || contiguous < fw->metadata_bytes || !va) {
            rc = -EINVAL;
        } else {
            memcpy(va, fw->metadata, fw->metadata_bytes);
            cleanToPoc(va, fw->metadata_bytes);
            if (!scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_INIT_IMAGE,
                         qcom_scm_args(2, 0, QCOM_SCM_RW, 0), QCOM_IRIS_PAS_ID, phys))
                rc = -EIO;
            else
                initialized = true;
        }
        meta->complete();
        meta->release();
    }
    if (!rc && !scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_MEM_SETUP, 3, QCOM_IRIS_PAS_ID,
                        TB321FU_VIDEO_REGION_BASE, qcom_mdt_span(&fw->image)))
        rc = -EIO;
    if (!rc && !mapWindow(region, TB321FU_VIDEO_REGION_BASE, TB321FU_VIDEO_REGION_BYTES, kIOMapWriteCombineCache))
        rc = -ENOMEM;
    if (!rc) {
        // IODeviceMemory(kIOMapWriteCombineCache) maps as Device-GRE on XNU arm64e:
        // bzero() issues `dc zva` which faults with ESR 0x96000061 (Alignment fault),
        // and memcpy() may issue unaligned vector stores. Use explicit volatile writes.
        auto mmioCopy = [](volatile uint8_t *dst, const uint8_t *src, size_t len) {
            size_t i = 0;
            while (i < len && (reinterpret_cast<uintptr_t>(dst + i) & 7u)) {
                dst[i] = src[i];
                ++i;
            }
            while (i + 8u <= len) {
                uint64_t word = 0;
                memcpy(&word, src + i, sizeof(word));
                *reinterpret_cast<volatile uint64_t *>(dst + i) = word;
                i += 8u;
            }
            while (i < len) {
                dst[i] = src[i];
                ++i;
            }
        };
        auto mmioZero = [](volatile uint8_t *dst, size_t len) {
            size_t i = 0;
            while (i < len && (reinterpret_cast<uintptr_t>(dst + i) & 7u)) {
                dst[i] = 0u;
                ++i;
            }
            while (i + 8u <= len) {
                *reinterpret_cast<volatile uint64_t *>(dst + i) = 0ull;
                i += 8u;
            }
            while (i < len) {
                dst[i] = 0u;
                ++i;
            }
        };
        for (unsigned i = 0; i < fw->image.count; ++i) {
            const auto &seg = fw->image.segment[i];
            if (!seg.load) continue;
            volatile uint8_t *dest = region.va + fw->offsets[i];
            if (seg.file_size) mmioCopy(dest, fw->file + seg.file_offset, seg.file_size);
            if (seg.memory_size > seg.file_size) mmioZero(dest + seg.file_size, seg.memory_size - seg.file_size);
        }
        barrier();
        unmap(region);
        if (!scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_AUTH_AND_RESET, 1, QCOM_IRIS_PAS_ID))
            rc = -EIO;
    }
    if (!rc && !scmCall(kSvcMp, kMpVideoVar, 4, 0, kCommandIova, kProtectedBase, kProtectedBytes))
        rc = -EIO;
    if (rc && initialized)
        scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_SHUTDOWN, 1, QCOM_IRIS_PAS_ID);

    tb321fu_video_firmware_release(fw);
    IODelete(fw, Tb321fuVideoFirmware, 1);
    return rc;
}

int loadFirmware(void *)
{
    v.firmwareResult = loadFirmwareImage();
    return v.firmwareResult;
}
void unloadFirmware(void *) { scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_SHUTDOWN, 1, QCOM_IRIS_PAS_ID); }
int setRemoteState(void *, bool resume)
{
    if (!scmCall(kSvcBoot, kBootSetRemoteState, 2, resume ? 1 : 0, 0)) return -EIO;
    if (resume) v.resumes = v.resumes + 1;
    return 0;
}

void irqDepth(int change)
{
    if (!v.irqReady) return;   // level 2 powers the core before its line is attached
    const IOInterruptState state = IOSimpleLockLockDisableInterrupt(v.irqLock);
    const unsigned before = v.irqDepth;
    v.irqDepth = change > 0 ? before + 1 : before ? before - 1 : 0;
    if (!before && v.irqDepth) armcpu_spi_mask(kIntid, true);
    else if (before && !v.irqDepth) armcpu_spi_mask(kIntid, false);
    IOSimpleLockUnlockEnableInterrupt(v.irqLock, state);
}
void enableIrq(void *) { irqDepth(-1); }
void disableIrq(void *) { irqDepth(1); }
void primary(void *)
{
    irqDepth(1);
    v.irqs = v.irqs + 1;
    __atomic_store_n(&v.irqPending, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&v.irqPending);
}
void smmuFaultIrq(void *)
{
    const unsigned offset = (v.domain.pages + v.domain.bank) * 4096u;
    const uint32_t fsr = rd(v.smmu, offset + 0x58u);
    v.faultAddress = rd(v.smmu, offset + 0x60u) | uint64_t(rd(v.smmu, offset + 0x64u)) << 32;
    v.faultSyndrome = rd(v.smmu, offset + 0x68u);
    __atomic_store_n(&v.faultStatus, fsr, __ATOMIC_RELEASE);
    if (v.faultIntid) armcpu_spi_mask(v.faultIntid, true);
}

bool waitInit(void *, unsigned ms)
{
    uint64_t deadline;
    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    while (!v.initSignalled && mach_absolute_time() < deadline)
        IOLockSleepDeadline(v.lock, &v.initSignalled, deadline, THREAD_UNINT);
    const bool signalled = v.initSignalled;
    v.initSignalled = false;
    return signalled;
}
void signalInit(void *) { v.initSignalled = true; IOLockWakeup(v.lock, &v.initSignalled, false); }
void scheduleWork(uint64_t *slot, unsigned ms)
{
    *slot = nowMs() + ms;
    if (!*slot) *slot = 1;
    __atomic_store_n(&v.workPending, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&v.workPending);
}
void scheduleRecovery(void *, unsigned ms) { scheduleWork(&v.recoveryAt, ms); }
void scheduleSuspend(void *, unsigned ms) { scheduleWork(&v.suspendAt, ms); }
uint64_t nowOp(void *) { return nowMs(); }
void logText(void *, const char *text)
{
    const bool version = !strncmp(text, "video-firmware", 14) || !strncmp(text, "vfw", 3);
    strlcpy(version ? v.firmwareVersion : v.lastText, text, version ? sizeof v.firmwareVersion : sizeof v.lastText);
    if (!version) LOG("%.200s", text);
}

const struct qcom_iris_core_ops kOps = {
    nullptr, powerOnController, powerOnHardware, setHwmode, powerOffHardware, powerOffController,
    loadFirmware, unloadFirmware, setRemoteState, enableIrq, disableIrq, waitInit, signalInit,
    scheduleRecovery, scheduleSuspend, nowOp, logText
};

void irqThread(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-video-irq");
    for (;;) {
        assert_wait((event_t)&v.irqPending, THREAD_UNINT);
        if (__atomic_exchange_n(&v.irqPending, 0u, __ATOMIC_ACQ_REL))
            clear_wait(current_thread(), THREAD_AWAKENED);
        else {
            thread_block(THREAD_CONTINUE_NULL);
            __atomic_store_n(&v.irqPending, 0u, __ATOMIC_RELEASE);
        }
        IOLockLock(v.lock);
        const bool enable = qcom_iris_core_thread(&v.core);
        v.passes = v.passes + 1;
        IOLockUnlock(v.lock);
        if (enable) irqDepth(-1);
    }
}

void workThread(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-video-work");
    for (;;) {
        IOLockLock(v.lock);
        const uint64_t now = nowMs();
        if (v.recoveryAt && now >= v.recoveryAt) {
            v.recoveryAt = 0;
            qcom_iris_core_recover(&v.core);
        }
        if (v.suspendAt && nowMs() >= v.suspendAt) {
            v.suspendAt = 0;
            const bool was = v.core.suspended;
            qcom_iris_core_autosuspend(&v.core);
            if (!was && v.core.suspended) v.collapses = v.collapses + 1;
        }
        uint64_t next = UINT64_MAX;
        if (v.recoveryAt && v.recoveryAt < next) next = v.recoveryAt;
        if (v.suspendAt && v.suspendAt < next) next = v.suspendAt;
        IOLockUnlock(v.lock);
        if (next == UINT64_MAX) assert_wait((event_t)&v.workPending, THREAD_UNINT);
        else {
            const uint64_t t = nowMs();
            uint64_t deadline;
            clock_interval_to_deadline(next > t ? (uint32_t)(next - t) : 0, kMillisecondScale, &deadline);
            assert_wait_deadline((event_t)&v.workPending, THREAD_UNINT, deadline);
        }
        if (__atomic_exchange_n(&v.workPending, 0u, __ATOMIC_ACQ_REL))
            clear_wait(current_thread(), THREAD_AWAKENED);
        else {
            thread_block(THREAD_CONTINUE_NULL);
            __atomic_store_n(&v.workPending, 0u, __ATOMIC_RELEASE);
        }
    }
}

void *hostAllocate(void *, size_t bytes) { return IOMallocData(bytes); }
void hostRelease(void *, void *memory, size_t bytes) { IOFreeData(memory, bytes); }

int mapPrepared(IOMemoryDescriptor *memory, uint64_t first, uint64_t end, uint32_t align, uint32_t *iova)
{
    size_t count = 0;
    for (uint64_t at = first; at < end;) {
        IOByteCount length = 0;
        const addr64_t pa = memory->getPhysicalSegment(at, &length, kIOMemoryMapperNone);
        if (!pa || (pa & 4095) || !length) return -EFAULT;
        if (pa + length > (UINT64_C(1) << v.mmu.arena.config.output_bits)) return -EFAULT;
        at += length > end - at ? end - at : length;
        ++count;
    }
    struct qcom_iris_segment *segments = IONewData(struct qcom_iris_segment, count);
    if (!segments) return -ENOMEM;
    size_t n = 0;
    for (uint64_t at = first; at < end; ++n) {
        IOByteCount length = 0;
        const addr64_t pa = memory->getPhysicalSegment(at, &length, kIOMemoryMapperNone);
        const uint64_t take = length > end - at ? end - at : length;
        segments[n] = {pa, (take + 4095) & ~UINT64_C(4095)};
        at += take;
    }
    const int rc = qcom_iris_mmu_map(&v.mmu, segments, count, align, iova);
    IODeleteData(segments, struct qcom_iris_segment, count);
    return rc;
}


// ---- the levels ----
enum Outcome { Passed, Refused, Broken };   // Refused: nothing was left changed, it may be asked for again

char gWhy[160];                    // what ended the last climb
__attribute__((format(printf, 1, 2))) void why(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(gWhy, sizeof gWhy, format, arguments);
    va_end(arguments);
}

bool windows()
{
    if (!(v.vpu.va || mapWindow(v.vpu, kVpu, kVpuSize)) || !(v.gcc.va || mapWindow(v.gcc, PAD_IRIS_GCC_BASE, PAD_IRIS_GCC_SIZE)) ||
        !(v.videocc.va || mapWindow(v.videocc, PAD_IRIS_CC_BASE, PAD_IRIS_CC_SIZE)) ||
        !(v.smmu.va || mapWindow(v.smmu, SM8550_APPS_SMMU_BASE, SM8550_APPS_SMMU_SIZE))) return false;
    v.vpuIo = {nullptr, vpuRead, vpuWrite, delayUs};
    v.ccIo = {nullptr, ccRead, ccWrite, delayUs};
    return true;
}

// The firmware file read and parsed, nothing done with it.
bool firmwareFile(bool tell)
{
    Tb321fuVideoFirmware *fw = IONewZero(Tb321fuVideoFirmware, 1);
    const char *text = "memory";
    const int rc = fw ? tb321fu_video_firmware_read(fw, &text) : ENOMEM;
    if (rc) why("%s (%d): %s", text, rc, TB321FU_VIDEO_FILE);
    else if (tell)
        LOG("firmware %llu bytes, %u segments, %#llx in memory, sha256 %02x%02x%02x%02x", fw->file_bytes, fw->loads,
            qcom_mdt_span(&fw->image), fw->sha256[0], fw->sha256[1], fw->sha256[2], fw->sha256[3]);
    if (fw) {
        tb321fu_video_firmware_release(fw);
        IODelete(fw, Tb321fuVideoFirmware, 1);
    }
    return !rc;
}

Outcome look()
{
    if (!windows()) { why("windows not mapped"); return Refused; }
    LOG("gcc: ahb %08x axi0 %08x xo %08x", rd(v.gcc, kGccVideoAhb), rd(v.gcc, kGccVideoAxi0), rd(v.gcc, kGccVideoXo));
    if (!regionFree()) { why("the kernel uses the video memory at %#x", TB321FU_VIDEO_REGION_BASE); return Refused; }
    Votes *votes = IONewZero(Votes, 1);
    const char *text = votes ? findVotes(*votes) : "memory";
    if (!text) LOG("rails: mxc %05x index %u, mmcx %05x index %u, mm1 %05x", votes->rail[0].address, votes->values[0],
                   votes->rail[1].address, votes->values[1], votes->rail[2].address);
    if (votes) IODelete(votes, Votes, 1);
    if (text) { why("rails: %s", text); return Refused; }
    // The SMMU's identity and the entries that would take the VPU's streams already (the domain itself is chosen at level 3).
    IOLock *smmuLock = tb710fu_apps_smmu_lock();
    if (!smmuLock) { why("no SMMU lock"); return Refused; }
    IOLockLock(smmuLock);
    const uint32_t id0 = rd(v.smmu, 0x20), id1 = rd(v.smmu, 0x24), id2 = rd(v.smmu, 0x28), slots = id0 & 255;
    unsigned free = 0, taken = 0;
    for (unsigned i = 0; i < slots && i < 128; ++i) {
        const uint32_t smr = rd(v.smmu, 0x800 + i * 4);
        if (!(smr >> 31)) { ++free; continue; }
        for (uint16_t sid : kSids)
            if (!((smr ^ sid) & 0x7fff & ~((smr >> 16) & 0x7fff))) {
                ++taken;
                LOG("smmu entry %u takes stream %#x: %08x %08x", i, sid, smr, rd(v.smmu, 0xc00 + i * 4));
            }
    }
    IOLockUnlock(smmuLock);
    LOG("smmu: ids %08x %08x %08x, %u of %u entries free", id0, id1, id2, free, slots);
    if (taken) { why("the video streams already have an SMMU entry"); return Refused; }
    if (free < 2) { why("no free SMMU entry"); return Refused; }
    return firmwareFile(true) ? Passed : Refused;
}

Outcome power()
{
    if (powerOnController(nullptr)) { why("controller power"); return v.voted ? Broken : Refused; }
    LOG("videocc: mvs0c %08x mvs0 %08x, dividers %u %u", rd(v.videocc, kMvs0cGdscr), rd(v.videocc, kMvs0Gdscr), v.cc.mvs0c_div,
        v.cc.mvs0_div);
    if (powerOnHardware(nullptr)) {
        qcom_iris_vpu_power_off_controller(&v.vpuIo);
        powerOffController(nullptr);
        why("core power");
        return Broken;
    }
    const uint32_t version = rd(v.vpu, 0xb0000), cores = rd(v.vpu, 0xb0080), control = rd(v.vpu, 0xa004c);
    LOG("vpu: version %08x, core power %08x, control %08x", version, cores, control);
    qcom_iris_vpu3_power_off_hardware(&v.vpuIo, kPipes);
    powerOffHardware(nullptr);
    qcom_iris_vpu_power_off_controller(&v.vpuIo);
    powerOffController(nullptr);
    LOG("off again: mvs0c %08x mvs0 %08x", rd(v.videocc, kMvs0cGdscr), rd(v.videocc, kMvs0Gdscr));
    if ((cores == UINT32_MAX && control == UINT32_MAX) || (!version && !cores && !control)) {
        why("the VPU does not answer (%08x, %08x, %08x)", version, cores, control);
        return Broken;
    }
    if (!(cores & 2)) LOG("the core did not say it is powered");
    return Passed;
}

// The SMMU domain of both streams. Nothing reaches the VPU's memory before the route at the end.
int domain()
{
    IOLock *smmuLock = tb710fu_apps_smmu_lock();
    if (!smmuLock) return -ENOMEM;
    IOLockLock(smmuLock);
    const struct sm8550_apps_smmu_io io = {nullptr, smmuRead, smmuWrite};
    int rc = sm8550_apps_smmu_pick(&io, kSids, 2, &v.domain);
    static const uint8_t oas[6] = {32, 36, 40, 42, 44, 48};
    const unsigned code = (v.domain.id2 >> 4) & 15, output = code < 6 ? oas[code] : 0;
    if (!rc && !output) rc = -ENOTSUP;
    if (!rc) {
        v.tables.limit = UINT64_C(1) << output;
        v.tables.provider = {&v.tables, TablePages::allocate, TablePages::find, TablePages::overlaps};
        const struct qcom_iris_mmu_memory memory = {nullptr, hostAllocate, hostRelease};
        const ArmSmmu4KLiveVisibility visibility = {nullptr, publishTable};
        rc = qcom_iris_mmu_prepare(&v.mmu, &memory, &v.tables.provider, &visibility, output);
    }
    if (!rc && v.domain.bank < sizeof kBankIntids / sizeof *kBankIntids) {
        const uint32_t line = kBankIntids[v.domain.bank];
        if (!armcpu_spi_attach(line, false, smmuFaultIrq, nullptr, nullptr, nullptr)) v.faultIntid = line;
    }
    const ArmSmmu4KIo kit = {nullptr, (size_t)SM8550_APPS_SMMU_SIZE, kitRead32, kitRead64, kitWrite32, kitWrite64, kitBarrier};
    if (!rc) rc = qcom_iris_mmu_program(&v.mmu, &kit, v.domain.bank, v.domain.asid, kPollBudget);
    for (unsigned i = 0; !rc && i < 3; ++i)
        rc = qcom_iris_mmu_map_fixed(&v.mmu, kDevicePages[i].iova, kDevicePages[i].physical, 4096, 0, 2);
    if (!rc) rc = sm8550_apps_smmu_route(&io, &v.domain);
    IOLockUnlock(smmuLock);
    LOG("smmu bank %u, asid %u, %u address bits: %d", v.domain.bank, v.domain.asid, output, rc);
    return rc;
}

int sharedMemory()
{
    const uint32_t region = qcom_iris_uc_region_size();
    IOBufferMemoryDescriptor *memory = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        (IOOptionBits)kIODirectionInOut, region,
        ((UINT64_C(1) << v.mmu.arena.config.output_bits) - 1) & ~UINT64_C(4095));
    if (!memory) return -ENOMEM;
    if (memory->prepare() != kIOReturnSuccess) { memory->release(); return -ENOMEM; }
    bzero(memory->getBytesNoCopy(), region);
    memory->performOperation(kIOMemoryIncoherentIOFlush, 0, region);
    uint32_t iova = 0;
    const int rc = mapPrepared(memory, 0, region, 1u << 20, &iova);
    if (rc) { memory->complete(); memory->release(); return rc; }
    v.uc = {memory, iova, 0, region, memory->getBytesNoCopy(), nullptr};
    return 0;
}

bool startThread(thread_continue_t function)
{
    thread_t thread = nullptr;
    if (kernel_thread_start(function, nullptr, &thread) != KERN_SUCCESS) return false;
    thread_deallocate(thread);
    return true;
}

Outcome firmware()
{
    if (!firmwareFile(false)) return Refused;
    v.lock = IOLockAlloc();
    v.irqLock = IOSimpleLockAlloc();
    if (!v.lock || !v.irqLock) { why("memory"); return Broken; }
    int rc = domain();
    if (rc) { why("SMMU domain (%d)", rc); return Broken; }
    rc = sharedMemory();
    if (rc) { why("shared memory (%d)", rc); return Broken; }
    uint8_t *base = static_cast<uint8_t *>(v.uc.cpu);
    const struct qcom_iris_queues queues = {base, v.uc.iova};
    qcom_iris_core_setup(&v.core, &kOps, &v.vpuIo, &queues, reinterpret_cast<volatile uint32_t *>(base + PadIrisSfrOffset),
                         v.uc.iova + (uint32_t)PadIrisSfrOffset, kPipes);
    if (tb321fu_video_verbose) v.core.debug_level = 1 | 2 | 8;
    v.irqDepth = 1;
    if (armcpu_spi_attach(kIntid, false, primary, nullptr, nullptr, nullptr)) { why("interrupt %u", kIntid); return Broken; }
    armcpu_spi_mask(kIntid, true);
    v.irqReady = true;
    if (!startThread(irqThread) || !startThread(workThread)) { why("threads"); return Broken; }

    IOLockLock(v.lock);
    rc = qcom_iris_core_get(&v.core);
    if (!rc) {
        rc = qcom_iris_core_init(&v.core);
        if (rc && v.core.state != QcomIrisCoreDeinit) qcom_iris_core_deinit(&v.core);   // no answer: firmware stopped, power off
        qcom_iris_core_put(&v.core);
    }
    IOLockUnlock(v.lock);
    if (rc) {
        why("firmware start %d (load %d, interrupts %u, fault %#x at %#llx)", rc, v.firmwareResult, v.irqs, v.faultStatus,
            v.faultAddress);
        return Broken;
    }
    LOG("firmware runs: %.100s", v.firmwareVersion[0] ? v.firmwareVersion : v.core.version);
    // Idle, the core is switched off after 1.5 s and the firmware kept; the next use must wake it.
    for (unsigned waited = 0; !v.collapses && waited < 60; ++waited) IOSleep(100);
    if (v.collapses) {
        IOLockLock(v.lock);
        rc = qcom_iris_core_get(&v.core);
        if (!rc) qcom_iris_core_put(&v.core);
        IOLockUnlock(v.lock);
        if (rc) { why("the core did not wake after a power collapse (%d)", rc); return Broken; }
        LOG("switched off when idle and woken again");
    } else {
        LOG("the core stays on when idle");
    }
    __atomic_store_n(&v.ready, true, __ATOMIC_RELEASE);
    return Passed;
}

Outcome decode()
{
    char text[128];
    const int failed = tb321fu_video_selftest(text, sizeof text);
    if (!failed) return Passed;
    why("%d of the test clips wrong: %s", failed, text);
    return Refused;
}

Outcome service()
{
    const int rc = vt_paravirt_attach();
    if (!rc) return Passed;
    why("VideoToolbox's service (%d)", rc);
    return Broken;
}

Outcome apple()
{
    const int rc = iris_avd_attach(1);
    if (rc == 1) return Passed;
    why("AppleAVD (%d)", rc);
    return Refused;
}

struct Level { const char *name; Outcome (*run)(); };
constexpr Level kLevels[] = {{"off", nullptr}, {"look", look}, {"power", power}, {"firmware", firmware}, {"decode", decode},
                             {"service", service}, {"apple", apple}};
constexpr int kLastLevel = int(sizeof kLevels / sizeof *kLevels) - 1;
int gReached, gWanted, gFailedAt;
bool gClosed;                       // hardware in doubt: nothing more until a restart
volatile uint32_t gRunning;

void climb(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-video");
    const int wanted = gWanted;
    gWhy[0] = 0;
    gFailedAt = 0;
    // The decode test may be run as often as one likes.
    for (int level = wanted == 4 && gReached >= 4 ? 4 : gReached + 1; level <= wanted; ++level) {
        const Outcome outcome = kLevels[level].run();
        if (outcome != Passed) {
            gFailedAt = level;
            gClosed = outcome == Broken;
            LOG("level %d (%s) failed: %s%s", level, kLevels[level].name, gWhy, gClosed ? "; closed until a restart" : "");
            break;
        }
        LOG("level %d (%s) passed", level, kLevels[level].name);
        if (level > gReached) __atomic_store_n(&gReached, level, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&gRunning, 0u, __ATOMIC_RELEASE);
    thread_terminate(current_thread());
}
}  // namespace

extern "C" int tb321fu_video_level(void) { return __atomic_load_n(&gReached, __ATOMIC_ACQUIRE); }

extern "C" int tb321fu_video_request(int level)
{
    if (level < 1 || level > kLastLevel) return EINVAL;
    if (__atomic_exchange_n(&gRunning, 1u, __ATOMIC_ACQ_REL)) return EBUSY;
    int error = gClosed ? EIO : 0;
    if (!error && (level > gReached || level == 4)) {
        gWanted = level;
        if (startThread(climb)) return 0;
        error = ENOMEM;
    }
    __atomic_store_n(&gRunning, 0u, __ATOMIC_RELEASE);
    return error;
}

bool QcomIrisDeviceReady(void) { return __atomic_load_n(&v.ready, __ATOMIC_ACQUIRE); }
IOLock *QcomIrisDeviceLock(void) { return v.lock; }
struct qcom_iris_core *QcomIrisDeviceCore(void) { return QcomIrisDeviceReady() ? &v.core : nullptr; }

int QcomIrisDeviceAllocate(uint64_t bytes, QcomIrisBuffer *b)
{
    *b = {};
    bytes = (bytes + 4095) & ~UINT64_C(4095);
    const uint64_t limit = UINT64_C(1) << v.mmu.arena.config.output_bits;
    IOBufferMemoryDescriptor *memory = limit >= (UINT64_C(1) << 36)
        ? IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, (IOOptionBits)kIODirectionInOut | (IOOptionBits)kIOMemoryPageable, bytes, 4096)
        : IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task, (IOOptionBits)kIODirectionInOut, bytes, (limit - 1) & ~UINT64_C(4095));
    if (!memory) return -ENOMEM;
    if (memory->prepare() != kIOReturnSuccess) { memory->release(); return -ENOMEM; }
    bzero(memory->getBytesNoCopy(), (size_t)bytes);
    memory->performOperation(kIOMemoryIncoherentIOFlush, 0, bytes);
    uint32_t iova = 0;
    const int rc = mapPrepared(memory, 0, bytes, 4096, &iova);
    if (rc) { memory->complete(); memory->release(); return rc; }
    *b = {memory, iova, 0, bytes, memory->getBytesNoCopy(), nullptr};
    v.buffers = v.buffers + 1;
    return 0;
}

int QcomIrisDeviceMap(IOMemoryDescriptor *memory, uint64_t offset, uint64_t length, QcomIrisBuffer *b)
{
    *b = {};
    if (!memory || !length || offset + length > memory->getLength() || offset + length < offset) return -EINVAL;
    const uint64_t first = offset & ~UINT64_C(4095), end = (offset + length + 4095) & ~UINT64_C(4095);
    if (memory->prepare(kIODirectionInOut) != kIOReturnSuccess) return -ENOMEM;
    memory->retain();
    uint32_t iova = 0;
    const int rc = mapPrepared(memory, first, end > memory->getLength() ? memory->getLength() : end, 4096, &iova);
    if (rc) { memory->complete(kIODirectionInOut); memory->release(); return rc; }
    *b = {memory, iova, first, end - first, nullptr, nullptr};
    v.buffers = v.buffers + 1;
    return 0;
}

void QcomIrisDeviceRelease(QcomIrisBuffer *b)
{
    if (!b->memory) return;
    if (qcom_iris_mmu_unmap(&v.mmu, b->iova, (b->bytes + 4095) & ~UINT64_C(4095))) { *b = {}; return; }
    b->memory->complete(kIODirectionInOut);
    b->memory->release();
    v.buffers = v.buffers - 1;
    *b = {};
}

int QcomIrisDeviceSend(const void *message, uint32_t size) { return qcom_iris_core_send(&v.core, message, size); }
bool QcomIrisDeviceWait(struct qcom_iris_session *s, unsigned ms)
{
    uint64_t deadline;
    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    while (!s->responded && s->state != QcomIrisError && mach_absolute_time() < deadline)
        IOLockSleepDeadline(v.lock, s, deadline, THREAD_UNINT);
    return s->responded;
}
void QcomIrisDeviceSignal(struct qcom_iris_session *s) { IOLockWakeup(v.lock, s, false); }
int QcomIrisDeviceAllocateInternal(uint32_t bytes, uint64_t *device_addr, void **handle)
{
    QcomIrisBuffer *b = IOMallocType(QcomIrisBuffer);
    const int rc = QcomIrisDeviceAllocate(bytes, b);
    if (rc) { IOFreeType(b, QcomIrisBuffer); return rc; }
    *device_addr = b->iova;
    *handle = b;
    return 0;
}
void QcomIrisDeviceReleaseInternal(void *handle)
{
    auto *b = static_cast<QcomIrisBuffer *>(handle);
    if (!b) return;
    QcomIrisDeviceRelease(b);
    IOFreeType(b, QcomIrisBuffer);
}

extern "C" unsigned tb321fu_video_report(char *text, size_t size)
{
    size_t used = 0;
    auto add = [&](const char *format, auto... values) {
        if (used >= size) return;
        const int n = snprintf(text + used, size - used, format, values...);
        if (n > 0) used += size_t(n) < size - used ? size_t(n) : size - used - 1;
    };
    const int reached = tb321fu_video_level();
    add("level %d (%s)%s%s\n", reached, kLevels[reached].name, __atomic_load_n(&gRunning, __ATOMIC_ACQUIRE) ? ", at work" : "",
        gClosed ? ", closed until a restart" : "");
    if (gFailedAt) add("level %d (%s) failed: %s\n", gFailedAt, kLevels[gFailedAt].name, gWhy);
    add("firmware: %.120s\n", v.firmwareVersion[0] ? v.firmwareVersion : v.core.version[0] ? v.core.version : "not started");
    add("core: state %u, error %#x, recoveries %u, interrupts %u, off %u, on %u, last \"%.100s\"\n", v.core.state, v.core.last_error,
        v.core.recoveries, v.irqs, v.collapses, v.resumes, v.lastText);
    add("smmu: bank %u, fault %#x at %#llx syndrome %#x, buffers %u, pages %u\n", v.domain.bank, v.faultStatus, v.faultAddress,
        v.faultSyndrome, v.buffers, unsigned(v.mmu.iova.allocated / 4096));
    char test[512];
    tb321fu_video_selftest_report(test, sizeof test);
    add("%s", test);
    add("sessions: opened %u, closed %u, failed %u (%#x), refused streams %u, pictures %u, with errors %u, last bad call %#x\n",
        iris_media_stats[0], iris_media_stats[1], iris_media_stats[4], iris_media_stats[5], iris_media_stats[3], iris_media_stats[11],
        iris_media_stats[12], iris_media_stats[13]);
    add("videotoolbox: stage %u, codecs %d, programs %u, messages %u, sessions %u, in %u, out %u, dropped %u, errors %u (stage %u, %d)\n",
        vt_paravirt_stage, tb321fu_video_codecs, vt_paravirt_opens, vt_paravirt_messages, vt_host_sessions, vt_host_frames_in,
        vt_host_frames_out, vt_host_frames_dropped, vt_host_errors, vt_host_error_stage, vt_host_error_value);
    if (vt_host_trace_count && size - used >= 512) used += vt_host_trace_report(text + used, unsigned(size - used), 40);
    if (reached >= 6 && size - used >= 512) {
        const int n = iris_avd_report(text + used, size - used);
        if (n > 0 && size_t(n) < size - used) used += size_t(n);
    }
    return unsigned(used);
}
